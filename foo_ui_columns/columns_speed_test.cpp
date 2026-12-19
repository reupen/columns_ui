#include "pch.h"

#include "config.h"
#include "dark_mode_dialog.h"
#include "playlist_view_tfhooks.h"
#include "string.h"
#include "tf_splitter_hook.h"
#include "tf_text_format.h"
#include "ng_playlist/ng_playlist.h"
#include "ng_playlist/ng_playlist_style.h"

namespace cui::prefs {

namespace {

constexpr auto now = std::chrono::steady_clock::now;
constexpr auto track_count = 100uz;
constexpr auto script_iterations = 10uz;
constexpr auto timing_sample_count = track_count * script_iterations;

struct ColumnTitleformatObjects {
    service_ptr_t<titleformat_object> display_obj;
    service_ptr_t<titleformat_object> style_obj;
};

struct ScriptTiming {
    std::optional<std::chrono::nanoseconds> compilation;
    std::optional<std::chrono::nanoseconds> execution;
};

struct GroupTest {
    size_t index{};
    pfc::string8 script;
    service_ptr_t<titleformat_object> script_obj;
    ScriptTiming timing;
};

struct RelevantColumn {
    size_t index{};
    PlaylistViewColumn::ptr column;
};

std::string format_timing(const std::locale& locale, const std::optional<std::chrono::nanoseconds>& timing)
{
    if (!timing)
        return "-";

    return std::format(
        locale, "{:L}", std::chrono::round<std::chrono::microseconds>(*timing / timing_sample_count).count());
}

void append_section_heading(std::string& buffer, std::string_view heading)
{
    std::format_to(std::back_inserter(buffer), "{}\n{}\n", heading, std::string(heading.size(), '-'));
}

void append_timing_headings(std::string& buffer)
{
    std::format_to(std::back_inserter(buffer), "{:<30} {:>20} {:>20}\n", "", "Compilation (µs)", "Execution (µs)");
}

void append_timings_row(
    const std::locale& locale, std::string& buffer, std::string_view name, const ScriptTiming& timing)
{
    std::format_to(std::back_inserter(buffer), "{:<30} {:>20} {:>20}\n", name,
        format_timing(locale, timing.compilation), format_timing(locale, timing.execution));
}

std::vector<metadb_handle::ptr> get_library_tracks(size_t count)
{
    class EnumCallback : public library_manager::enum_callback {
    public:
        EnumCallback(std::vector<metadb_handle::ptr>& tracks, size_t count) : m_tracks(tracks), m_count(count) {}

        bool on_item(const metadb_handle_ptr& p_item) override
        {
            m_tracks.emplace_back(p_item);
            return m_tracks.size() < m_count;
        }

    private:
        std::vector<metadb_handle::ptr>& m_tracks;
        size_t m_count{};
    };

    std::vector<metadb_handle::ptr> tracks;
    EnumCallback callback(tracks, count);
    library_manager::get()->enum_items(callback);

    return tracks;
}

std::tuple<std::chrono::nanoseconds, titleformat_object::ptr> test_compilation(
    wil::zstring_view script, size_t iterations)
{
    titleformat_object::ptr compiled;
    std::chrono::nanoseconds time{};
    const auto api = titleformat_compiler::get();

    for (const auto _ : std::views::iota(0uz, iterations)) {
        compiled.reset();
        const auto start = now();
        api->compile_safe(compiled, script.c_str());
        time += now() - start;
    }
    return {time, compiled};
}

std::vector<GroupTest> make_group_tests()
{
    pfc::string8 playlist_name;
    playlist_manager::get()->activeplaylist_get_name(playlist_name);

    if (!panels::playlist_view::cfg_grouping)
        return {};

    const auto& groups = panels::playlist_view::g_groups.get_groups();
    return std::views::iota(0uz, panels::playlist_view::g_groups.get_groups().get_count())
        | std::views::filter([&](const auto index) {
              const auto& group = groups[index];
              return string::match_wildcard_pattern(playlist_name.c_str(), group.filter_type, group.filter_playlists);
          })
        | std::views::transform([&](const auto index) { return GroupTest{index + 1, groups[index].string}; })
        | std::ranges::to<std::vector>();
}

auto get_playlist_columns()
{
    pfc::string8 playlist_name;
    playlist_manager::get()->activeplaylist_get_name(playlist_name);

    const auto& columns = g_columns.entries();

    return std::views::iota(0uz, columns.size()) | std::views::filter([&](auto&& index) {
        return columns[index]->def.is_shown
            && string::match_wildcard_pattern(playlist_name.c_str(), columns[index]->def.playlist_filter_mode,
                columns[index]->def.playlist_filter_pattern.get());
    }) | std::views::transform([&](auto&& index) { return RelevantColumn{index, columns[index]}; })
        | std::ranges::to<std::vector>();
}

} // namespace

void speed_test(HWND wnd)
{
    const auto& columns = g_columns.entries();
    const auto use_track_values_script = cfg_use_track_values != 0;

    const auto playlist_api = playlist_manager::get();
    const auto font_api = fb2k::std_api_get<fonts::manager_v3>();
    const auto items_font_size
        = uih::direct_write::dip_to_pt(font_api->get_font(panels::playlist_view::items_font_id)->size());

    const auto activeplaylist_item_count = playlist_api->activeplaylist_get_item_count();

    const auto column_count = columns.get_count();

    if (column_count == 0) {
        dark::modeless_info_box(
            wnd, "Error – Speed test", "No columns defined. Create a column and try again.", uih::InfoBoxType::Neutral);
        return;
    }

    std::vector<metadb_handle::ptr> tracks;
    tracks.reserve(track_count);

    if (activeplaylist_item_count >= 1) {
        const auto num_tracks = std::min(track_count, activeplaylist_item_count);

        for (auto index : std::views::iota(0uz, num_tracks))
            tracks.emplace_back(
                playlist_api->activeplaylist_get_item_handle(index * (activeplaylist_item_count / num_tracks)));
    } else {
        tracks = get_library_tracks(track_count);
    }

    if (tracks.size() == 0) {
        dark::modeless_info_box(wnd, "Error – Speed test",
            "No tracks found in the active playlist or the media library. Switch to a playlist containing tracks and "
            "try again.",
            uih::InfoBoxType::Neutral);
        return;
    }

    ScriptTiming global_variables_timings;
    ScriptTiming style_timings;
    std::vector<ScriptTiming> column_display_timings;
    std::vector<ScriptTiming> column_style_timings;

    GlobalVariableList variables;
    service_ptr_t<titleformat_object> global_variables_obj;
    service_ptr_t<titleformat_object> track_style_obj;

    auto group_tests = make_group_tests();

    if (use_track_values_script && column_count)
        std::tie(global_variables_timings.compilation, global_variables_obj)
            = test_compilation(cfg_track_values_script, timing_sample_count);

    std::tie(style_timings.compilation, track_style_obj) = test_compilation(cfg_style_script, timing_sample_count);

    pfc::string8 playlist_name;
    playlist_api->activeplaylist_get_name(playlist_name);

    tf::FieldProviderTitleformatHook playlist_name_tf_hook({{"playlist_name", playlist_name}});
    tf::TextFormatTitleformatHook group_text_format_tf_hook(
        uih::direct_write::dip_to_pt(font_api->get_font(panels::playlist_view::group_font_id)->size()));
    tf::SplitterTitleformatHook group_tf_hooks(&playlist_name_tf_hook, &group_text_format_tf_hook);

    for (auto& group_script : group_tests) {
        std::tie(group_script.timing.compilation, group_script.script_obj)
            = test_compilation(group_script.script.get_ptr(), timing_sample_count);
    }

    const auto playlist_columns = get_playlist_columns();

    std::vector<ColumnTitleformatObjects> column_objs;
    column_objs.resize(playlist_columns.size());

    column_display_timings.resize(playlist_columns.size());
    column_style_timings.resize(playlist_columns.size());

    SYSTEMTIME st{};
    GetLocalTime(&st);
    auto indexed_tracks = std::views::enumerate(tracks);
    std::vector tracks_style_data(
        tracks.size(), std::make_optional(panels::playlist_view::CellStyleData::create_default()));

    for (const auto iteration : std::views::iota(0uz, track_count)) {
        const auto [track_index_value, track] = indexed_tracks[iteration % tracks.size()];
        const auto track_index = static_cast<size_t>(track_index_value);
        auto extra_fields_provider_tf_hook = panels::playlist_view::create_extra_fields_provider_tf_hook();
        tf::TextFormatTitleformatHook text_format_tf_hook(items_font_size);
        DateTitleformatHook date_tf_hook(&st);

        pfc::string8_fast_aggressive buffer;
        buffer.prealloc(512);

        for (auto& group_script : group_tests) {
            if (!group_script.timing.execution)
                group_script.timing.execution.emplace();

            for (const auto _ : std::views::iota(0uz, script_iterations)) {
                const auto start = now();
                track->format_title(&group_tf_hooks, buffer, group_script.script_obj, nullptr);
                *group_script.timing.execution += now() - start;
            }
        }

        for (const auto _ : std::views::iota(0uz, script_iterations)) {
            if (use_track_values_script) {
                if (!global_variables_timings.execution)
                    global_variables_timings.execution.emplace();

                variables.delete_all();
                const auto start = now();

                SetGlobalTitleformatHook<true, false> set_globals_tf_hook(variables);
                tf::SplitterTitleformatHook chained_tf_hooks(
                    &set_globals_tf_hook, &date_tf_hook, &extra_fields_provider_tf_hook, &text_format_tf_hook);
                playlist_api->activeplaylist_item_format_title(
                    track, &chained_tf_hooks, buffer, global_variables_obj, nullptr, play_control::display_level_all);

                *global_variables_timings.execution += now() - start;
            }

            if (!style_timings.execution)
                style_timings.execution.emplace();

            auto style_data = panels::playlist_view::CellStyleData::create_default();
            tracks_style_data[track_index].reset();

            const auto start = now();

            panels::playlist_view::StyleTitleformatHook style_tf_hook(style_data, track_index);
            SetGlobalTitleformatHook<false, true> set_global_tf_hook(variables);
            tf::MergingTextFormatTitleformatHook style_text_format_tf_hook(items_font_size, {});
            tf::SplitterTitleformatHook chained_tf_hooks(&style_tf_hook,
                use_track_values_script ? &set_global_tf_hook : nullptr, &date_tf_hook, &extra_fields_provider_tf_hook,
                &style_text_format_tf_hook);

            playlist_api->activeplaylist_item_format_title(
                track, &chained_tf_hooks, buffer, track_style_obj, nullptr, play_control::display_level_all);

            style_data.format_properties = style_text_format_tf_hook.consume_result();
            tracks_style_data[track_index] = style_data;

            *style_timings.execution += now() - start;
        }

        for (auto&& [column, scripts, display_results, style_results] :
            std::views::zip(playlist_columns, column_objs, column_display_timings, column_style_timings)) {
            if (!display_results.compilation)
                display_results.compilation.emplace();

            auto [pass_display_compilation, display_obj]
                = test_compilation(column.column->def.display_script.get(), script_iterations);

            *display_results.compilation += pass_display_compilation;
            scripts.display_obj = display_obj;

            if (!display_results.execution)
                display_results.execution.emplace();

            for (const auto _ : std::views::iota(0uz, script_iterations)) {
                const auto start = now();

                SetGlobalTitleformatHook<false, true> set_global_tf_hook(variables);
                tf::SplitterTitleformatHook chained_tf_hooks(use_track_values_script ? &set_global_tf_hook : nullptr,
                    &date_tf_hook, &extra_fields_provider_tf_hook, &text_format_tf_hook);

                playlist_api->activeplaylist_item_format_title(
                    track, &chained_tf_hooks, buffer, scripts.display_obj, nullptr, play_control::display_level_all);

                *display_results.execution += now() - start;
            }

            if (column.column->def.use_custom_style_script) {
                if (!style_results.compilation)
                    style_results.compilation.emplace();

                auto [pass_style_compilation, script_obj]
                    = test_compilation(column.column->def.style_script.get(), script_iterations);

                *style_results.compilation += pass_style_compilation;
                scripts.style_obj = script_obj;

                if (!style_results.execution)
                    style_results.execution.emplace();

                for (const auto _ : std::views::iota(0uz, script_iterations)) {
                    auto style_data = *tracks_style_data[track_index];
                    const auto start = now();

                    panels::playlist_view::StyleTitleformatHook style_tf_hook(style_data, track_index);
                    SetGlobalTitleformatHook<false, true> set_global_tf_hook(variables);
                    tf::MergingTextFormatTitleformatHook style_text_format_tf_hook(
                        items_font_size, style_data.format_properties);
                    tf::SplitterTitleformatHook chained_tf_hooks(&style_tf_hook,
                        use_track_values_script ? &set_global_tf_hook : nullptr, &date_tf_hook,
                        &extra_fields_provider_tf_hook, &style_text_format_tf_hook);

                    playlist_api->activeplaylist_item_format_title(
                        track, &chained_tf_hooks, buffer, scripts.style_obj, nullptr, play_control::display_level_all);

                    style_data.format_properties = style_text_format_tf_hook.consume_result();

                    *style_results.execution += now() - start;
                }
            }
        }
    }

    std::locale locale("");
    std::string buffer;
    buffer.reserve(4096);

    if (!group_tests.empty()) {
        append_section_heading(buffer, "Grouping scripts");
        append_timing_headings(buffer);
        for (const auto& group_script : group_tests) {
            const auto group_name = std::format("Group {}", group_script.index);
            append_timings_row(locale, buffer, group_name, group_script.timing);
        }
        buffer += "\n\n";
    }

    append_section_heading(buffer, "Track scripts");
    append_timing_headings(buffer);
    append_timings_row(locale, buffer, "Track values", global_variables_timings);
    append_timings_row(locale, buffer, "Style", style_timings);
    buffer += "\n\n";

    const auto append_column_timings = [&](const std::vector<ScriptTiming>& column_timings) {
        for (const auto& [column, timings] : std::views::zip(playlist_columns, column_timings)) {
            const auto column_name
                = std::format(locale, "{}: {}", column.index + 1, column.column->def.name.get().c_str());
            append_timings_row(locale, buffer, column_name, timings);
        }
    };

    append_section_heading(buffer, "Column display scripts");
    append_timing_headings(buffer);
    append_column_timings(column_display_timings);
    buffer += "\n\n";

    append_section_heading(buffer, "Column style scripts");
    append_timing_headings(buffer);
    append_column_timings(column_style_timings);

    std::format_to(std::back_inserter(buffer), locale,
        "\n\n"
        "{:L} µs = 1 second.\n\n"
        "Only groups evaluated and columns shown on the current playlist are listed.\n\n"
        "In normal use, scripts are executed for each track but only compiled once.",
        1s / 1us);

    popup_message::g_show(buffer.c_str(), "Speed test results");
}

} // namespace cui::prefs
