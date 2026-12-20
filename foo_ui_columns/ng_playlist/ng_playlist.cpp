#include "pch.h"

#include "ng_playlist.h"

#include "column_editor.h"
#include "column_width_editor.h"
#include "dark_mode_dialog.h"
#include "fb2k_callbacks.h"
#include "ng_playlist_groups.h"
#include "system_appearance_manager.h"
#include "tab_setup.h"
#include "tf_splitter_hook.h"
#include "tf_text_format.h"
#include "tf_utils.h"
#include "../button_items.h"
#include "../playlist_item_helpers.h"
#include "../playlist_view_tfhooks.h"
#include "../string.h"

namespace cui::artwork_panel {
// extern cfg_string cfg_front;
extern cfg_bool cfg_use_fb2k_artwork;
}; // namespace cui::artwork_panel

namespace cui::panels::playlist_view {

// {775E2746-6019-4b45-83B3-D7DF3A5BAE57}
const GUID g_groups_guid = {0x775e2746, 0x6019, 0x4b45, {0x83, 0xb3, 0xd7, 0xdf, 0x3a, 0x5b, 0xae, 0x57}};

// {85068AD6-A45D-4968-9898-A34F1F3C40EA}
const GUID g_show_artwork_guid = {0x85068ad6, 0xa45d, 0x4968, {0x98, 0x98, 0xa3, 0x4f, 0x1f, 0x3c, 0x40, 0xea}};

// {3003B49E-AD9C-464f-8B54-E9F864D52BBA}
const GUID g_artwork_width_guid = {0x3003b49e, 0xad9c, 0x464f, {0x8b, 0x54, 0xe9, 0xf8, 0x64, 0xd5, 0x2b, 0xba}};

// {C764D238-403F-4a8c-B310-30D23E4C42F6}
const GUID g_artwork_reflection = {0xc764d238, 0x403f, 0x4a8c, {0xb3, 0x10, 0x30, 0xd2, 0x3e, 0x4c, 0x42, 0xf6}};

// {A28CC736-2B8B-484c-B7A9-4CC312DBD357}
const GUID g_guid_grouping = {0xa28cc736, 0x2b8b, 0x484c, {0xb7, 0xa9, 0x4c, 0xc3, 0x12, 0xdb, 0xd3, 0x57}};

std::vector<PlaylistView*> PlaylistView::s_windows;

ConfigGroups g_groups(g_groups_guid);

cfg_bool cfg_artwork_reflection(g_artwork_reflection, false);

fbh::ConfigBool cfg_grouping(
    g_guid_grouping, true, [](auto, auto, auto) { button_items::ShowGroupsButton::s_on_change(); });
fbh::ConfigBool cfg_sticky_group_headers(
    {0x12f598c6, 0xb9ac, 0x4f7b, {0xbe, 0x29, 0x9a, 0x2b, 0x4f, 0x68, 0x23, 0xb4}}, false);
fbh::ConfigBool cfg_indent_groups({0x2e3d28c7, 0x7e99, 0x410f, {0xa5, 0x50, 0xd1, 0x5c, 0xc0, 0x6e, 0xa5, 0x51}}, true,
    [](auto, auto, auto) { PlaylistView::s_on_indent_groups_change(); });
fbh::ConfigBool cfg_use_custom_group_indentation_amount(
    {0x53cad633, 0xa735, 0x4880, {0x91, 0x45, 0xd9, 0x11, 0x98, 0x5e, 0x51, 0xe6}}, false,
    [](auto, auto, auto) { PlaylistView::s_on_group_indentation_amount_change(); });
fbh::ConfigInt32DpiAware cfg_custom_group_indentation_amount(
    {0x3d1b3bce, 0x25d2, 0x4dde, {0x8e, 0x99, 0x20, 0xfb, 0xc9, 0x6c, 0xbf, 0xec}}, 7);
fbh::ConfigInt32DpiAware cfg_root_group_indentation_amount(
    {0x29b0bf83, 0x9170, 0x4097, {0xb4, 0xcb, 0x43, 0xec, 0x23, 0x50, 0x44, 0x18}}, 0);
fbh::ConfigBool cfg_show_artwork(
    g_show_artwork_guid, false, [](auto, auto, auto) { button_items::ShowArtworkButton::s_on_change(); });
fbh::ConfigBool cfg_sticky_artwork(
    {0x4a496eb1, 0x9df7, 0x4008, {0xba, 0xc3, 0x29, 0xb7, 0x1e, 0x58, 0xe1, 0x76}}, false);
fbh::ConfigBool cfg_artwork_group_header_spacing_enabled(
    {0x033c8541, 0xa27b, 0x4265, {0xb7, 0x72, 0x2d, 0xa5, 0xd7, 0xcd, 0xf0, 0x10}}, true);
fbh::ConfigUint32DpiAware cfg_artwork_width(g_artwork_width_guid, 150);

fbh::ConfigBool cfg_use_search_bar(
    {0xf8320bb8, 0x3482, 0x436f, {0x95, 0x52, 0xf9, 0x31, 0x0d, 0xaa, 0x17, 0x77}}, true);

void ConfigGroups::swap(size_t index1, size_t index2)
{
    m_groups.swap_items(index1, index2);
    PlaylistView::g_on_groups_change();
}

void ConfigGroups::reorder(const size_t* order)
{
    m_groups.reorder(order);
    PlaylistView::g_on_groups_change();
}

void ConfigGroups::replace_group(size_t index, const Group& p_group)
{
    m_groups.replace_item(index, p_group);
    PlaylistView::g_on_groups_change();
}
size_t ConfigGroups::add_group(const Group& p_group, bool notify_playlist_views)
{
    size_t ret = m_groups.add_item(p_group);
    if (notify_playlist_views)
        PlaylistView::g_on_groups_change();
    return ret;
}

void ConfigGroups::set_groups(const pfc::list_base_const_t<Group>& p_groups, bool b_update_views)
{
    m_groups.remove_all();
    m_groups.add_items(p_groups);
    if (b_update_views)
        PlaylistView::g_on_groups_change();
}

void ConfigGroups::remove_group(size_t index)
{
    m_groups.remove_by_idx(index);
    PlaylistView::g_on_groups_change();
}

void set_font_size(float point_delta)
{
    const auto api = fb2k::std_api_get<fonts::manager_v3>();
    auto font = api->get_font(items_font_id);

    const auto dip_delta = uih::direct_write::pt_to_dip(point_delta);
    api->set_font_size(items_font_id, font->size() + dip_delta);
}

PlaylistView::PlaylistView()
    : ListViewPanelBase(std::make_unique<PlaylistViewRenderer>(this))
    , m_dragging_initial_playlist(pfc_infinite)
{
}

PlaylistView::~PlaylistView() = default;

void PlaylistView::on_first_show()
{
    const auto playlist_index = playlist_manager::get()->get_active_playlist();

    if (playlist_index == std::numeric_limits<size_t>::max())
        return;

    const auto position = m_playlist_cache.get_item(playlist_index).saved_scroll_position;

    if (position) {
        restore_scroll_position(*position);
    } else if (const size_t focus = get_focus_item(); focus != std::numeric_limits<size_t>::max()) {
        ensure_visible(focus);
    }
}

void PlaylistView::populate_list(const std::optional<uih::lv::SavedScrollPosition>& scroll_position)
{
    metadb_handle_list_t<pfc::alloc_fast_aggressive> data;
    m_playlist_api->activeplaylist_get_all_items(data);
    insert_tracks(0, data, scroll_position);
}

void PlaylistView::insert_tracks(size_t index, const pfc::list_base_const_t<metadb_handle_ptr>& tracks,
    const std::optional<uih::lv::SavedScrollPosition>& scroll_position)
{
    clear_sort_column();
    InsertItemsContainer items;
    get_insert_items(index, tracks.size(), items);
    insert_items(index, items.size(), items.get_ptr(), scroll_position);
    refresh_all_items_text();
}

void PlaylistView::refresh_groups(bool b_update_columns)
{
    const auto p_compiler = titleformat_compiler::get();
    service_ptr_t<titleformat_object> p_script;
    service_ptr_t<titleformat_object> p_script_group;
    m_scripts.remove_all();

    pfc::string8 filter;
    pfc::string8 playlist_name;
    m_playlist_api->activeplaylist_get_name(playlist_name);

    size_t count = cfg_grouping ? g_groups.get_groups().get_count() : 0;
    size_t used_count = 0;
    for (size_t i = 0; i < count; i++) {
        const auto& group = g_groups.get_groups()[i];
        const auto should_show
            = string::match_wildcard_pattern(playlist_name.c_str(), group.filter_type, group.filter_playlists);

        if (should_show) {
            p_compiler->compile_safe(p_script_group, group.string);
            m_scripts.add_item(p_script_group);
            used_count++;
        }
    }
    set_group_count(used_count, b_update_columns);
}

size_t PlaylistView::column_index_display_to_actual(size_t display_index)
{
    size_t count = m_column_mask.get_count();
    size_t counter = 0;
    for (size_t i = 0; i < count; i++) {
        if (m_column_mask[i])
            if (counter++ == display_index)
                return i;
    }
    throw pfc::exception_bug_check();
}

std::optional<size_t> PlaylistView::find_display_index_for_column(const PlaylistViewColumn::ptr& column)
{
    size_t display_index{};

    for (const auto [index, is_shown] : std::views::enumerate(m_column_mask)) {
        if (column == g_columns[index]) {
            if (!is_shown)
                break;

            return display_index;
        }

        if (is_shown)
            ++display_index;
    }

    return {};
}

std::optional<std::reference_wrapper<uih::text_style::FormatProperties>> PlaylistView::get_initial_format(
    size_t item_index, size_t column_index)
{
    const style_data_t& style_data = get_style_data(item_index);
    return style_data[column_index]->format_properties;
}

void PlaylistView::on_column_widths_change()
{
    const auto count = m_column_mask.get_count();
    std::vector<WidthAndWeight> new_values;

    for (auto index = 0uz; index < count; ++index) {
        if (!m_column_mask[index])
            continue;

        const auto& column = g_columns[index];
        new_values.emplace_back(column->def.width.get(), static_cast<int>(column->def.weight));
    }

    set_column_widths_and_weights(new_values);
}

void PlaylistView::refresh_columns()
{
    m_subscription_map.clear();
    m_column_list_callback_tokens.clear();

    const auto p_compiler = titleformat_compiler::get();
    service_ptr_t<titleformat_object> p_script;
    service_ptr_t<titleformat_object> p_script_group;
    m_track_values_script.release();
    m_style_script.release();

    m_column_data.remove_all();
    m_edit_fields.remove_all();
    std::vector<Column> columns;

    pfc::string8 filter;
    pfc::string8 playlist_name;
    m_playlist_api->activeplaylist_get_name(playlist_name);

    if (cfg_use_track_values)
        p_compiler->compile_safe(m_track_values_script, cfg_track_values_script);
    p_compiler->compile_safe(m_style_script, cfg_style_script);

    size_t count = g_columns.size();
    m_column_mask.set_size(count);
    for (size_t i = 0; i < count; i++) {
        PlaylistViewColumn* source = g_columns[i].get();

        const auto is_shown = source->def.is_shown
            && string::match_wildcard_pattern(
                playlist_name.c_str(), source->def.playlist_filter_mode, source->def.playlist_filter_pattern.get());

        if (is_shown) {
            ColumnData temp;
            columns.emplace_back(source->def.name.get(), source->def.width.get(), source->def.weight.get(),
                (uih::alignment)source->def.alignment.get());
            p_compiler->compile_safe(temp.m_display_script, source->def.display_script.get());
            if (source->def.use_custom_style_script)
                p_compiler->compile_safe(temp.m_style_script, source->def.style_script.get());
            if (source->def.use_custom_sorting_script)
                p_compiler->compile_safe(temp.m_sort_script, source->def.sorting_script.get());
            else
                temp.m_sort_script = temp.m_display_script;
            m_column_data.add_item(temp);
            m_edit_fields.add_item(source->def.edit_field.get());
        }
        m_column_mask[i] = is_shown;
    }
    set_columns(columns);

    subscribe_to_column_changes();
    subscribe_to_column_list_changes();
}

void PlaylistView::subscribe_to_column_changes()
{
    for (auto&& [index, column] : std::views::enumerate(g_columns.entries())) {
        m_subscription_map.emplace(column, utils::Subscriptions());

        auto& subscriptions = m_subscription_map.at(column);

        subscriptions.subscribe(column->def.name, this, [this, column](auto&& value) {
            if (const auto display_index = find_display_index_for_column(column))
                set_column_title(*display_index, value.c_str());
        });

        subscriptions.subscribe(column->def.alignment, this, [this, column](auto&& value) {
            if (const auto display_index = find_display_index_for_column(column))
                set_column_alignment(*display_index, static_cast<uih::alignment>(value));
        });

        subscriptions.subscribe(column->def.edit_field, this, [this, column](auto&& value) {
            if (const auto display_index = find_display_index_for_column(column))
                m_edit_fields[*display_index] = value;
        });

        auto handle_is_shown_or_playlist_filters_change = [&](auto&&) {
            const auto display_index = find_display_index_for_column(column);

            std::string playlist_name_;
            mmh::StringAdaptor adapted_name{playlist_name_};
            m_playlist_api->activeplaylist_get_name(adapted_name);
            const auto is_shown = column->def.is_shown
                && string::match_wildcard_pattern(
                    adapted_name, column->def.playlist_filter_mode.get(), column->def.playlist_filter_pattern.get());

            if (is_shown != static_cast<bool>(display_index))
                on_columns_change();
        };

        subscriptions.subscribe(column->def.is_shown, this, handle_is_shown_or_playlist_filters_change);
        subscriptions.subscribe(column->def.playlist_filter_mode, this, handle_is_shown_or_playlist_filters_change);
        subscriptions.subscribe(
            column->def.playlist_filter_pattern, this, std::move(handle_is_shown_or_playlist_filters_change));

        subscriptions.subscribe(column->def.width, this, [this](auto&&) { on_column_widths_change(); });
        subscriptions.subscribe(column->def.weight, this, [this](auto&&) { on_column_widths_change(); });

        subscriptions.subscribe(column->def.display_script, this, [this, column](auto&& value) {
            const auto display_index = find_display_index_for_column(column);

            if (!display_index)
                return;

            auto& column_data = m_column_data[*display_index];
            titleformat_compiler::get()->compile_safe(column_data.m_display_script, value);

            if (!column->def.use_custom_sorting_script) {
                column_data.m_sort_script = column_data.m_display_script;

                if (get_sort_column() == display_index)
                    clear_sort_column();
            }

            for (const auto item_index : std::views::iota(0uz, get_item_count())) {
                const auto item = get_item(item_index);

                if (item->m_subitems.size() == 0)
                    continue;

                auto& stale_subitems = item->m_stale_subitems;
                stale_subitems.resize(get_column_count());
                stale_subitems[*display_index] = true;
            }

            invalidate_column(*display_index);
        });

        subscriptions.subscribe(column->def.use_custom_style_script, this, [this, column](auto&& value) {
            const auto display_index = find_display_index_for_column(column);

            if (!display_index)
                return;

            if (value)
                titleformat_compiler::get()->compile_safe(
                    m_column_data[*display_index].m_style_script, column->def.style_script.get());
            else
                m_column_data[*display_index].m_style_script.reset();

            invalidate_column_styles(*display_index);
        });

        subscriptions.subscribe(column->def.style_script, this, [this, column](auto&& value) {
            if (!column->def.use_custom_style_script)
                return;

            const auto display_index = find_display_index_for_column(column);

            if (!display_index)
                return;

            titleformat_compiler::get()->compile_safe(m_column_data[*display_index].m_style_script, value);

            invalidate_column_styles(*display_index);
        });

        subscriptions.subscribe(column->def.use_custom_sorting_script, this, [this, column](auto&& value) {
            const auto display_index = find_display_index_for_column(column);

            if (!display_index)
                return;

            if (get_sort_column() == display_index)
                clear_sort_column();

            auto& column_data = m_column_data[*display_index];

            if (value)
                titleformat_compiler::get()->compile_safe(column_data.m_sort_script, column->def.sorting_script.get());
            else
                column_data.m_sort_script = column_data.m_display_script;
        });

        subscriptions.subscribe(column->def.sorting_script, this, [this, column](auto&& value) {
            if (!column->def.use_custom_sorting_script)
                return;

            const auto display_index = find_display_index_for_column(column);

            if (!display_index)
                return;

            if (get_sort_column() == display_index)
                clear_sort_column();

            titleformat_compiler::get()->compile_safe(m_column_data[*display_index].m_sort_script, value);
        });
    }
}

void PlaylistView::subscribe_to_column_list_changes()
{
    m_column_list_callback_tokens.emplace_back(
        g_columns.add_column_added_callback(this, [&](auto&& index, auto&& column) { on_columns_change(); }));

    m_column_list_callback_tokens.emplace_back(
        g_columns.add_columns_removed_callback(this, [&](auto&& mask, auto&& columns) { on_columns_change(); }));

    m_column_list_callback_tokens.emplace_back(
        g_columns.add_columns_reordered_callback(this, [&](auto* order) { on_columns_change(); }));

    m_column_list_callback_tokens.emplace_back(
        g_columns.add_all_columns_replaced_callback(this, [&] { on_columns_change(); }));
}

void PlaylistView::set_group_info_area_size()
{
    ListView::set_group_info_area_size(
        cfg_artwork_width, cfg_artwork_width + (cfg_artwork_reflection ? (cfg_artwork_width * 3) / 11 : 0));
}

void PlaylistView::g_on_groups_change()
{
    for (auto& window : s_windows)
        window->on_groups_change();
}

void PlaylistView::s_on_sticky_group_headers_change()
{
    for (auto& window : s_windows)
        window->set_are_group_headers_sticky(cfg_sticky_group_headers);
}

void PlaylistView::s_on_indent_groups_change()
{
    for (const auto& window : s_windows) {
        window->on_artwork_width_change();
        window->set_group_level_indentation_enabled(cfg_indent_groups);
    }
}

void PlaylistView::s_on_group_indentation_amount_change()
{
    for (const auto& window : s_windows) {
        window->set_group_level_indentation_amount(cfg_use_custom_group_indentation_amount
                ? std::make_optional<int>(cfg_custom_group_indentation_amount)
                : std::nullopt);
    }
}

void PlaylistView::s_on_root_group_indentation_amount_change()
{
    for (const auto& window : s_windows)
        window->set_root_group_indentation_amount(cfg_root_group_indentation_amount);
}

void PlaylistView::on_groups_change()
{
    if (get_wnd()) {
        clear_all_items();
        refresh_groups(true);
        populate_list();
    }
}

wil::shared_hbitmap PlaylistView::request_group_artwork(size_t index_item, HMONITOR monitor)
{
    const size_t group_count = m_scripts.get_count();
    if (group_count == 0)
        return nullptr;

    auto* item = static_cast<PlaylistViewItem*>(get_item(index_item));
    PlaylistViewGroup* group = item->get_group(group_count - 1);

    if (!group->m_artwork_load_attempted) {
        const auto cx = get_group_info_area_width();
        const auto cy = get_group_info_area_height();

        if (cx > 0 && cy > 0) {
            metadb_handle_ptr handle;
            m_playlist_api->activeplaylist_get_item_handle(handle, index_item);

            m_artwork_manager->request(group, handle, monitor, cx, cy, cfg_artwork_reflection,
                [this, self{ptr{this}}, group{PlaylistViewGroup::ptr{group}}](
                    const ArtworkReader* reader) { on_artwork_read_complete(group, reader); });
        }

        group->m_artwork_load_attempted = true;
        return nullptr;
    }

    if (group->m_artwork_load_succeeded && group->m_artwork_bitmap) {
        return group->m_artwork_bitmap;
    }

    return nullptr;
}

void PlaylistView::update_all_items()
{
    const auto p_compiler = titleformat_compiler::get();
    service_ptr_t<titleformat_object> p_script;
    service_ptr_t<titleformat_object> p_script_group;

    m_track_values_script.release();
    m_style_script.release();

    if (cfg_use_track_values)
        p_compiler->compile_safe(m_track_values_script, cfg_track_values_script);
    p_compiler->compile_safe(m_style_script, cfg_style_script);

    invalidate_styles(0, get_item_count());
    ListView::update_items(0, get_item_count(), false);
    invalidate_all();
}

void PlaylistView::refresh_all_items_text()
{
    update_items(0, get_item_count());
}

void PlaylistView::invalidate_styles(size_t index, size_t count, bool groups_only)
{
    if (groups_only && get_visible_group_count() == 0)
        return;

    auto previous_groups = index > 0 ? std::make_optional(std::ref(get_item(index - 1)->m_groups)) : std::nullopt;

    for (const auto item_index : ranges::views::iota(index, index + count)) {
        const auto item = get_item(item_index);
        const auto group_count = item->get_group_count();

        for (const auto group_index : ranges::views::iota(0uz, group_count)) {
            if (!previous_groups || previous_groups->get()[group_index] != item->get_group(group_index))
                item->get_group(group_index)->m_style_data.release();
        }

        item->m_style_data.set_count(0);
        previous_groups = std::ref(item->m_groups);
    }
}

void PlaylistView::invalidate_column_styles(size_t display_index)
{
    for (const auto item_index : ranges::views::iota(0uz, get_item_count())) {
        const auto item = get_item(item_index);

        if (display_index < item->m_style_data.size())
            item->m_style_data[display_index].release();
    }

    invalidate_column(display_index);
}

void PlaylistView::update_items(size_t index, size_t count)
{
    invalidate_styles(index, count);
    ListView::update_items(index, count);
}

void PlaylistView::g_on_autosize_change()
{
    for (auto& window : s_windows)
        window->set_autosize(cfg_nohscroll != 0);
}
void PlaylistView::g_on_show_artwork_change()
{
    for (auto& window : s_windows)
        window->set_show_group_info_area(cfg_show_artwork);
}

void PlaylistView::s_on_sticky_artwork_change()
{
    for (auto& window : s_windows)
        window->set_is_group_info_area_sticky(cfg_sticky_artwork);
}

void PlaylistView::s_on_artwork_group_header_spacing_change()
{
    for (auto& window : s_windows)
        window->set_is_group_info_area_header_spacing_enabled(cfg_artwork_group_header_spacing_enabled);
}

void PlaylistView::g_on_alternate_selection_change()
{
    for (auto& window : s_windows)
        window->set_alternate_selection_model(cfg_alternative_sel != 0);
}

void PlaylistView::g_on_artwork_width_change(const PlaylistView* p_skip)
{
    for (auto& window : s_windows) {
        if (window != p_skip) {
            window->on_artwork_width_change();
        }
    }
}

void PlaylistView::on_artwork_width_change()
{
    if (get_group_count() == 0)
        return;

    flush_artwork_images();
    set_group_info_area_size();
}

void PlaylistView::s_flush_artwork(bool b_redraw, const PlaylistView* p_skip)
{
    for (auto& window : s_windows) {
        if (window != p_skip) {
            window->flush_artwork_images();
            if (b_redraw)
                window->invalidate_all();
        }
    }
}

void PlaylistView::g_on_vertical_item_padding_change()
{
    for (auto& window : s_windows)
        window->set_vertical_item_padding(settings::playlist_view_item_padding);
}

void PlaylistView::s_on_font_change()
{
    for (auto& window : s_windows)
        window->on_font_change();
}

void PlaylistView::s_on_header_font_change()
{
    for (auto& window : s_windows)
        window->recreate_header_text_format();
}

void PlaylistView::s_on_group_font_change()
{
    for (auto& window : s_windows)
        window->on_group_font_change();
}

void PlaylistView::s_on_search_bar_font_change()
{
    for (auto& window : s_windows)
        window->recreate_search_bar_text_format();
}

void PlaylistView::s_update_all_items()
{
    for (auto& window : s_windows)
        window->update_all_items();
}

void PlaylistView::g_on_show_header_change()
{
    for (auto& window : s_windows)
        window->set_show_header(cfg_header != 0);
}
void PlaylistView::g_on_sorting_enabled_change()
{
    for (auto& window : s_windows)
        window->set_sorting_enabled(cfg_header_hottrack != 0);
}
void PlaylistView::g_on_show_sort_indicators_change()
{
    for (auto& window : s_windows)
        window->set_show_sort_indicators(cfg_show_sort_arrows != 0);
}
void PlaylistView::g_on_edge_style_change()
{
    for (auto& window : s_windows)
        window->set_edge_style(cfg_frame);
}
void PlaylistView::g_on_time_change()
{
    for (auto& window : s_windows)
        window->on_time_change();
}

void PlaylistView::s_show_search_bar()
{
    if (s_windows.empty())
        return;

    const auto first_window = s_windows.front();

    if (!first_window->get_host()->is_visible(first_window->get_wnd()))
        first_window->get_host()->set_window_visibility(first_window->get_wnd(), true);

    first_window->show_search_box("Search playlist");
}

void PlaylistView::on_font_change()
{
    recreate_items_text_format(item_text_layout_cache_size);

    if (!get_wnd())
        return;

    const auto track_values_script_using_default_font_size = m_track_values_script.is_valid()
        && tf::is_field_used(m_track_values_script, tf::TextFormatTitleformatHook::default_font_size_field_name);

    const auto column_script_using_default_font_size = [&] {
        return ranges::any_of(m_column_data, [](auto&& column) {
            return tf::is_field_used(
                column.m_display_script, tf::TextFormatTitleformatHook::default_font_size_field_name);
        });
    };

    if (track_values_script_using_default_font_size || column_script_using_default_font_size())
        refresh_all_items_text();
}

void PlaylistView::on_group_font_change()
{
    recreate_group_text_format(group_text_layout_cache_size);

    if (!get_wnd())
        return;

    if (ranges::any_of(m_scripts, [](auto&& script) {
            return tf::is_field_used(script, tf::TextFormatTitleformatHook::default_font_size_field_name);
        })) {
        invalidate_styles(0, get_item_count(), true);
        flush_items();
        return;
    }

    if (get_visible_group_count() > 0
        && tf::is_field_used(m_style_script, tf::TextFormatTitleformatHook::default_font_size_field_name)) {
        invalidate_styles(0, get_item_count(), true);
        invalidate_all();
    }
}

void PlaylistView::g_on_show_tooltips_change()
{
    for (auto& window : s_windows) {
        window->set_show_tooltips(cfg_tooltips_clipped != 0);
    }
}
void PlaylistView::g_on_playback_follows_cursor_change(bool b_val)
{
    for (auto& window : s_windows)
        window->set_always_show_focus(b_val);
}

void PlaylistView::s_on_dark_mode_status_change()
{
    const auto is_dark = colours::is_dark_mode_active();
    for (auto&& window : s_windows) {
        window->flush_artwork_images();
        window->set_use_dark_mode(is_dark);
    }
}

void PlaylistView::g_on_columns_change()
{
    for (auto& window : s_windows)
        window->on_columns_change();
}
void PlaylistView::on_columns_change()
{
    if (!get_wnd())
        return;

    const auto saved_scroll_position = save_scroll_position();
    clear_all_items();
    refresh_columns();
    populate_list(saved_scroll_position);
}

void PlaylistView::s_redraw_all()
{
    for (auto&& window : s_windows)
        RedrawWindow(window->get_wnd(), nullptr, nullptr, RDW_INVALIDATE);
}

const char* PlaylistView::PlaylistViewSearchContext::get_item_text(size_t index)
{
    constexpr size_t max_batch_size = 1000;

    if (!m_start_index) {
        m_playlist_manager->activeplaylist_get_all_items(m_tracks);
        m_items.resize(m_tracks.size());
        GetLocalTime(&m_systemtime);
        m_start_index = index;
    } else if (m_items[index]) {
        return m_items[index]->c_str();
    }

    const auto batch_end_index
        = std::min(index + max_batch_size, index < *m_start_index ? *m_start_index : m_tracks.size());

    const auto batch_size = batch_end_index - index;
    const auto batch_tracks = pfc::list_partial_ref_t(m_tracks, index, batch_size);

    const bool has_global_variables = m_track_values_script.is_valid();
    auto extra_fields_provider_tf_hook = create_extra_fields_provider_tf_hook();

    m_metadb->queryMulti_(batch_tracks,
        [this, index, has_global_variables, &extra_fields_provider_tf_hook](size_t offset, const metadb_v2_rec_t& rec) {
            metadb_handle_v2::ptr track;
            track &= m_tracks[index + offset];

            GlobalVariableList global_variables;
            DateTitleformatHook tf_hook_date(&m_systemtime);

            if (has_global_variables) {
                SetGlobalTitleformatHook<true, false> tf_hook_set_global(global_variables);
                tf::SplitterTitleformatHook tf_hook(&tf_hook_set_global, &tf_hook_date, &extra_fields_provider_tf_hook);
                pfc::string8 _;
                track->formatTitle_v2(rec, &tf_hook, _, m_track_values_script, nullptr);
            }

            std::string title;
            mmh::StringAdaptor adapted_title(title);

            SetGlobalTitleformatHook<false, true> tf_hook_get_global(global_variables);
            tf::NullTextFormatTitleformatHook null_text_format_tf_hook;

            tf::SplitterTitleformatHook tf_hook(has_global_variables ? &tf_hook_get_global : nullptr, &tf_hook_date,
                &extra_fields_provider_tf_hook, &null_text_format_tf_hook);

            track->formatTitle_v2(rec, &tf_hook, adapted_title, m_column_script, nullptr);
            m_items[index + offset] = std::move(title);
        });

    return m_items[index]->c_str();
}

bool PlaylistView::PlaylistViewSearchBarHost::on_context_menu(HWND wnd, POINT pt)
{
    uih::Menu menu;
    uih::MenuCommandCollector collector;
    menu.append_command(collector.add([] { cui::prefs::page_playlist_view.get_static_instance().show_tab("Search"); }),
        L"Search bar options");
    collector.execute(menu.run(wnd, pt));
    return true;
}

void PlaylistView::s_create_message_window()
{
    uie::container_window_v3_config config(L"{columns_ui_playlist_view_message_window_goJRO8xwg7s}", false);
    config.window_styles = 0;
    config.extended_window_styles = 0;

    s_message_window = std::make_unique<uie::container_window_v3>(
        config, [](auto&& wnd, auto&& msg, auto&& wp, auto&& lp) -> LRESULT {
            if (msg == WM_TIMECHANGE)
                g_on_time_change();
            return DefWindowProc(wnd, msg, wp, lp);
        });
    s_message_window->create(nullptr);
}

void PlaylistView::s_destroy_message_window()
{
    s_message_window->destroy();
    s_message_window.reset();
}

void PlaylistView::register_metadb_io_callback()
{
    m_metadb_io_change_token = fb2k_utils::add_metadb_io_callback(
        [this, self{service_ptr_t{this}}](metadb_handle_list_cref tracks, bool from_hook) {
            assert(m_artwork_manager);
            assert(get_wnd());

            if (from_hook || !cfg_show_artwork || get_group_count() == 0 || !m_artwork_manager)
                return;

            const pfc::bit_array_lambda relevant_tracks([this](auto index) {
                if (index >= get_item_count() || !get_is_new_group(index))
                    return false;

                const auto group = get_item(index)->get_leaf_group();

                return group->m_artwork_load_attempted;
            });

            bool any_modified{};

            m_playlist_api->activeplaylist_enum_items(
                [this, &tracks, &any_modified](size_t index, const metadb_handle_ptr& track, bool selected) {
                    size_t modified_index;
                    const auto is_modified
                        = tracks.bsearch_t(pfc::compare_t<metadb_handle_ptr, metadb_handle_ptr>, track, modified_index);

                    if (is_modified) {
                        const auto group = get_item(index)->get_leaf_group();
                        group->reset_artwork();
                        m_artwork_manager->cancel_for_group(group);
                        any_modified = true;
                    }

                    return true;
                },
                relevant_tracks);

            // Note: play_callback::on_items_modified should have already invalidated the entire client area
            if (any_modified)
                invalidate_all();
        });
}

int g_compare_wchar(const pfc::array_t<WCHAR>& a, const pfc::array_t<WCHAR>& b)
{
    return StrCmpLogicalW(a.get_ptr(), b.get_ptr());
}
void PlaylistView::notify_sort_column(size_t index, bool b_descending, bool b_selection_only)
{
    const auto active_playlist = m_playlist_api->get_active_playlist();

    if (active_playlist == std::numeric_limits<size_t>::max()
        || (m_playlist_api->playlist_lock_is_present(active_playlist)
            && (m_playlist_api->playlist_lock_get_filter_mask(active_playlist) & playlist_lock::filter_reorder)))
        return;

    if (!fb2k::isLowMemModeActive() && core_version_info_v2::get()->test_version(2, 26, 0, 0))
        sort_by_column_fb2k_v2_26(index, b_descending, b_selection_only);
    else if (static_api_test_t<metadb_v2>())
        sort_by_column_fb2k_v2(index, b_descending, b_selection_only);
    else
        sort_by_column_fb2k_v1(index, b_descending, b_selection_only);
}

void PlaylistView::sort_by_column_fb2k_v1(size_t column_index, bool b_descending, bool b_selection_only)
{
    const auto count = m_playlist_api->activeplaylist_get_item_count();

    std::vector<std::wstring> data{count};
    pfc::list_t<size_t, pfc::alloc_fast_aggressive> source_indices;
    source_indices.prealloc(count);

    pfc::string8_fast_aggressive temp;
    pfc::string8_fast_aggressive temp2;
    temp.prealloc(512);

    bool extra = m_track_values_script.is_valid() && cfg_use_track_values_for_sorting;

    bit_array_bittable mask(count);
    if (b_selection_only)
        m_playlist_api->activeplaylist_get_selection_mask(mask);

    tf::NullTextFormatTitleformatHook null_text_format_tf_hook;
    auto extra_fields_provider_tf_hook = create_extra_fields_provider_tf_hook();

    SYSTEMTIME st;
    GetLocalTime(&st);

    size_t counter = 0;

    for (size_t n{0}; n < count; n++) {
        if (!b_selection_only || mask[n]) {
            GlobalVariableList extra_items;

            {
                DateTitleformatHook tf_hook_date(&st);

                if (extra) {
                    SetGlobalTitleformatHook<true, false> tf_hook_set_global(extra_items);
                    tf::SplitterTitleformatHook tf_hook(
                        &tf_hook_set_global, &tf_hook_date, &extra_fields_provider_tf_hook, &null_text_format_tf_hook);
                    pfc::string8 output;
                    m_playlist_api->activeplaylist_item_format_title(
                        n, &tf_hook, output, m_track_values_script, nullptr, play_control::display_level_none);
                }

                SetGlobalTitleformatHook<false, true> tf_hook_get_global(extra_items);
                tf::SplitterTitleformatHook tf_hook(extra ? &tf_hook_get_global : nullptr, &tf_hook_date,
                    &extra_fields_provider_tf_hook, &null_text_format_tf_hook);
                m_playlist_api->activeplaylist_item_format_title(n, &tf_hook, temp,
                    m_column_data[column_index].m_sort_script, nullptr, play_control::display_level_none);
            }

            const char* ptr = temp.get_ptr();
            if (strchr(ptr, 3)) {
                titleformat_compiler::remove_color_marks(ptr, temp2);
                ptr = temp2;
            }

            data[counter].resize(pfc::stringcvt::estimate_utf8_to_wide_quick(ptr));
            pfc::stringcvt::convert_utf8_to_wide_unchecked(data[counter].data(), ptr);

            counter++;
            if (b_selection_only)
                source_indices.add_item(n);
        }
    }
    data.resize(counter);

    mmh::Permutation order(data.size());
    sort_get_permutation(
        data.data(), order, [](auto&& left, auto&& right) { return StrCmpLogicalW(left.c_str(), right.c_str()); }, true,
        b_descending, true);

    m_playlist_api->activeplaylist_undo_backup();
    if (b_selection_only) {
        mmh::Permutation order2(count);
        size_t count2 = data.size();
        for (size_t n{0}; n < count2; n++) {
            order2[source_indices[n]] = source_indices[order[n]];
        }
        m_playlist_api->activeplaylist_reorder_items(order2.data(), count);
    } else {
        auto _ = suspend_smooth_scrolling();
        m_playlist_api->activeplaylist_reorder_items(order.data(), count);
    }
}

void PlaylistView::sort_by_column_fb2k_v2(size_t column_index, bool b_descending, bool b_selection_only)
{
    const auto playlist_size = m_playlist_api->activeplaylist_get_item_count();

    bit_array_bittable mask(playlist_size);
    if (b_selection_only)
        m_playlist_api->activeplaylist_get_selection_mask(mask);

    SYSTEMTIME st{};
    GetLocalTime(&st);

    metadb_handle_list tracks;

    if (b_selection_only)
        m_playlist_api->activeplaylist_get_selected_items(tracks);
    else
        m_playlist_api->activeplaylist_get_all_items(tracks);

    const bool extra = m_track_values_script.is_valid() && cfg_use_track_values_for_sorting;
    tf::NullTextFormatTitleformatHook null_text_format_tf_hook;
    std::vector<std::wstring> data{tracks.size()};

    struct Context {
        tf::FieldProviderTitleformatHook extra_fields_provider_tf_hook{create_extra_fields_provider_tf_hook()};
    };

    metadb_v2::get()->queryMultiParallelEx_<Context>(tracks,
        [this, &tracks, &data, &null_text_format_tf_hook, &st, extra, column_index](
            size_t index, const metadb_v2::rec_t& rec, auto& context) {
            metadb_handle_v2::ptr track;
            track &= tracks[index];

            GlobalVariableList extra_items;
            DateTitleformatHook tf_hook_date(&st);

            if (extra) {
                SetGlobalTitleformatHook<true, false> tf_hook_set_global(extra_items);
                tf::SplitterTitleformatHook tf_hook(&tf_hook_set_global, &tf_hook_date,
                    &context.extra_fields_provider_tf_hook, &null_text_format_tf_hook);
                pfc::string8 output;
                track->formatTitle_v2(rec, &tf_hook, output, m_track_values_script, nullptr);
            }

            std::string title;
            mmh::StringAdaptor adapted_title(title);

            SetGlobalTitleformatHook<false, true> tf_hook_get_global(extra_items);
            tf::SplitterTitleformatHook tf_hook(extra ? &tf_hook_get_global : nullptr, &tf_hook_date,
                &context.extra_fields_provider_tf_hook, &null_text_format_tf_hook);
            track->formatTitle_v2(rec, &tf_hook, adapted_title, m_column_data[column_index].m_sort_script, nullptr);

            const char* ptr = title.c_str();
            std::string title_without_colour_codes;

            if (strchr(ptr, 3)) {
                title_without_colour_codes = uih::text_style::remove_colour_and_font_codes(ptr);
                ptr = title_without_colour_codes.c_str();
            }

            data[index].resize(pfc::stringcvt::estimate_utf8_to_wide_quick(ptr));
            pfc::stringcvt::convert_utf8_to_wide_unchecked(data[index].data(), ptr);
        });

    mmh::Permutation sorted_items_order(data.size());
    sort_get_permutation(
        data.data(), sorted_items_order,
        [](auto&& left, auto&& right) { return StrCmpLogicalW(left.c_str(), right.c_str()); }, true, b_descending,
        true);

    m_playlist_api->activeplaylist_undo_backup();

    if (!b_selection_only) {
        auto _ = suspend_smooth_scrolling();
        m_playlist_api->activeplaylist_reorder_items(sorted_items_order.data(), playlist_size);
    } else {
        std::vector<size_t> source_indices;
        source_indices.reserve(tracks.size());

        for (auto index : std::ranges::views::iota(0uz, playlist_size)) {
            if (mask[index])
                source_indices.emplace_back(index);
        }

        mmh::Permutation all_items_order(playlist_size);

        for (auto index : std::ranges::views::iota(0uz, tracks.size())) {
            all_items_order[source_indices[index]] = source_indices[sorted_items_order[index]];
        }
        m_playlist_api->activeplaylist_reorder_items(all_items_order.data(), playlist_size);
    }
}

void PlaylistView::sort_by_column_fb2k_v2_26(size_t column_index, bool is_descending, bool is_selection_only)
{
    const auto playlist_item_count = m_playlist_api->activeplaylist_get_item_count();
    const auto use_global_variables = m_track_values_script.is_valid() && cfg_use_track_values_for_sorting;

    bit_array_bittable mask;

    if (is_selection_only) {
        mask.resize(playlist_item_count);
        m_playlist_api->activeplaylist_get_selection_mask(mask);
    }

    tf::NullTextFormatTitleformatHook null_text_format_tf_hook;

    SYSTEMTIME st{};
    GetLocalTime(&st);

    std::vector<size_t> source_indices;

    if (is_selection_only) {
        source_indices = ranges::views::iota(0uz, playlist_item_count)
            | ranges::views::filter([&](auto index) { return mask[index]; }) | ranges::to<std::vector>;
    }

    const auto sort_item_count = is_selection_only ? source_indices.size() : playlist_item_count;
    std::vector<std::wstring> data{sort_item_count};
    concurrency::combinable<std::string> format_buffer;
    concurrency::combinable<std::string> cleaned_format_buffer;
    concurrency::combinable<tf::FieldProviderTitleformatHook> extra_fields_provider_tf_hook(
        create_extra_fields_provider_tf_hook);

    concurrency::parallel_for(0uz, sort_item_count, [&](size_t sort_item_index) {
        const auto item_index = is_selection_only ? source_indices[sort_item_index] : sort_item_index;
        auto& format_buffer_ref = format_buffer.local();
        auto& cleaned_format_buffer_ref = cleaned_format_buffer.local();

        {
            GlobalVariableList extra_items;
            DateTitleformatHook tf_hook_date(&st);
            auto& local_extra_fields_provider_tf_hook = extra_fields_provider_tf_hook.local();

            if (use_global_variables) {
                SetGlobalTitleformatHook<true, false> tf_hook_set_global(extra_items);
                tf::SplitterTitleformatHook tf_hook(&tf_hook_set_global, &tf_hook_date,
                    &local_extra_fields_provider_tf_hook, &null_text_format_tf_hook);
                pfc::string8 output;
                m_playlist_api->activeplaylist_item_format_title(
                    item_index, &tf_hook, output, m_track_values_script, nullptr, play_control::display_level_basic);
            }

            SetGlobalTitleformatHook<false, true> tf_hook_get_global(extra_items);
            tf::SplitterTitleformatHook tf_hook(use_global_variables ? &tf_hook_get_global : nullptr, &tf_hook_date,
                &local_extra_fields_provider_tf_hook, &null_text_format_tf_hook);

            mmh::StringAdaptor adapted_format_buffer(format_buffer_ref);
            m_playlist_api->activeplaylist_item_format_title(item_index, &tf_hook, adapted_format_buffer,
                m_column_data[column_index].m_sort_script, nullptr, play_control::display_level_basic);
        }

        const char* cleaned_text_cstr{};

        if (strchr(format_buffer_ref.c_str(), 3)) {
            cleaned_format_buffer_ref = uih::text_style::remove_colour_and_font_codes(format_buffer_ref);
            cleaned_text_cstr = cleaned_format_buffer_ref.data();
        } else {
            cleaned_text_cstr = format_buffer_ref.c_str();
        }

        data[sort_item_index].resize(pfc::stringcvt::estimate_utf8_to_wide_quick(cleaned_text_cstr));
        pfc::stringcvt::convert_utf8_to_wide_unchecked(data[sort_item_index].data(), cleaned_text_cstr);
    });

    mmh::Permutation sort_item_order(sort_item_count);
    sort_get_permutation(
        data.data(), sort_item_order,
        [](auto&& left, auto&& right) { return StrCmpLogicalW(left.c_str(), right.c_str()); }, true, is_descending,
        true);

    m_playlist_api->activeplaylist_undo_backup();

    if (is_selection_only) {
        mmh::Permutation playlist_item_order(playlist_item_count);

        for (size_t sort_item_index{}; sort_item_index < sort_item_count; sort_item_index++) {
            playlist_item_order[source_indices[sort_item_index]] = source_indices[sort_item_order[sort_item_index]];
        }

        m_playlist_api->activeplaylist_reorder_items(playlist_item_order.data(), playlist_item_count);
    } else {
        auto _ = suspend_smooth_scrolling();
        m_playlist_api->activeplaylist_reorder_items(sort_item_order.data(), playlist_item_count);
    }
}

void PlaylistView::notify_on_initialisation()
{
    set_use_dark_mode(colours::is_dark_mode_active());
    set_are_group_headers_sticky(cfg_sticky_group_headers);
    set_group_level_indentation_enabled(cfg_indent_groups);

    if (cfg_use_custom_group_indentation_amount)
        set_group_level_indentation_amount(cfg_custom_group_indentation_amount);

    set_root_group_indentation_amount(cfg_root_group_indentation_amount);

    set_group_info_area_size();
    set_is_group_info_area_sticky(cfg_sticky_artwork);
    set_is_group_info_area_header_spacing_enabled(cfg_artwork_group_header_spacing_enabled);
    set_show_group_info_area(cfg_show_artwork);
    set_show_header(cfg_header != 0);
    set_autosize(cfg_nohscroll != 0);
    set_always_show_focus(
        config_object::g_get_data_bool_simple(standard_config_objects::bool_playback_follows_cursor, false));
    set_vertical_item_padding(settings::playlist_view_item_padding);

    recreate_items_text_format(item_text_layout_cache_size);
    recreate_header_text_format();
    recreate_group_text_format(group_text_layout_cache_size);
    recreate_search_bar_text_format();

    set_sorting_enabled(cfg_header_hottrack != 0);
    set_show_sort_indicators(cfg_show_sort_arrows != 0);
    set_edge_style(cfg_frame);
    set_show_tooltips(cfg_tooltips_clipped != 0);
    set_alternate_selection_model(cfg_alternative_sel != 0);
    set_allow_header_rearrange(true);

    set_allow_autoscroll_callback([] { return cfg_playlist_middle_action == 0; });
    set_item_invalidated_callback([this](size_t index) { get_item(index)->m_stale_subitems.clear(); });
    set_is_item_stale_callback([this](size_t index) { return get_item(index)->m_stale_subitems.size() > 0; });

    m_artwork_manager = std::make_shared<ArtworkReaderManager>();

    m_playlist_api = playlist_manager_v4::get();
    m_playlist_cache.initialise(m_initial_scroll_positions);
    m_initial_scroll_positions.clear();

    m_playlist_search.emplace();

    m_playlist_search->on_ensure_visible(
        [this](size_t index) { ensure_visible(index, EnsureVisibleMode::PreferMinimalScrolling); });

    m_playlist_search->on_results_statistics_change(
        [this](playlist_search::Status status, auto&& match_index, auto&& match_count, auto&& query_error) {
            switch (status) {
            case playlist_search::Status::NoMatches:
                set_search_bar_results_text(L"No matches found");
                break;
            case playlist_search::Status::Matches:
                set_search_bar_results_text(std::format(
                    L"{:L} of {:L} match{}", *match_index, *match_count, *match_count != 1 ? L"es"sv : L""sv));
                break;
            case playlist_search::Status::Stale:
                set_search_bar_results_text(L"Results are out of date");
                break;
            case playlist_search::Status::StaleInitial:
                set_search_bar_results_text(L"Press F3 to repeat previous search");
                break;
            case playlist_search::Status::NoQuery:
                set_search_bar_results_text(L"");
                break;
            case playlist_search::Status::QueryError:
                set_search_bar_results_text(mmh::to_utf16(query_error));
                break;
            }
        });

    set_search_bar_host(std::make_shared<PlaylistViewSearchBarHost>(*m_playlist_search));

    refresh_columns();
    refresh_groups();
}

void PlaylistView::notify_on_create()
{
    pfc::hires_timer timer;
    timer.start();

    populate_list();

    m_playlist_api->register_callback(this,
        flag_all
            & ~(flag_on_default_format_changed | flag_on_playlist_locked | flag_on_playlist_created
                | flag_on_playlists_reorder | flag_on_playlists_removed | flag_on_playlists_removing));

    wil::com_ptr<PlaylistViewDropTarget> IDT_playlist = new PlaylistViewDropTarget(this);
    RegisterDragDrop(get_wnd(), IDT_playlist.get());

    if (s_windows.empty())
        s_create_message_window();

    s_windows.push_back(this);

    set_hour_timer();

    m_display_change_token
        = system_appearance_manager::add_display_changed_handler([this, self{ptr{this}}] { flush_artwork_images(); });

    m_use_hardware_acceleration_change_token = prefs::add_use_hardware_acceleration_changed_handler([this] {
        flush_artwork_images();

        if (m_artwork_manager)
            m_artwork_manager->deinitialise();

        if (get_show_group_info_area())
            invalidate_all();
    });

    register_metadb_io_callback();

    console::formatter formatter;
    formatter << "Playlist view initialised in: " << pfc::format_float(timer.query(), 0, 3) << " s";
}

void PlaylistView::notify_on_destroy()
{
    m_subscription_map.clear();
    m_column_list_callback_tokens.clear();

    m_metadb_io_change_token.reset();
    m_use_hardware_acceleration_change_token.reset();
    m_display_change_token.reset();

    if (const auto active_playlist = m_playlist_api->get_active_playlist();
        active_playlist != std::numeric_limits<size_t>::max())
        m_playlist_cache.set_item(active_playlist, save_scroll_position());

    std::erase(s_windows, this);
    if (s_windows.empty())
        s_destroy_message_window();

    RevokeDragDrop(get_wnd());
    m_playlist_api->unregister_callback(this);
    m_playlist_cache.deinitialise();
    m_column_data.remove_all();
    m_track_values_script.release();
    m_style_script.release();
    m_playlist_api.release();
    m_column_mask.set_size(0);

    m_library_autocomplete_v1.reset();
    m_library_autocomplete_v2.reset();

    m_artwork_manager->deinitialise();
    m_artwork_manager.reset();

    m_selection_holder.release();
    m_playlist_search.reset();
}

void PlaylistView::notify_on_set_focus(HWND wnd_lost)
{
    m_selection_holder = ui_selection_manager::get()->acquire();
    m_selection_holder->set_playlist_selection_tracking();
}
void PlaylistView::notify_on_kill_focus(HWND wnd_receiving)
{
    m_selection_holder.release();
}
bool PlaylistView::notify_on_contextmenu_header(const POINT& pt, const HDHITTESTINFO& hittest)
{
    uie::window_ptr p_this_temp = this;

    uih::Menu menu;
    uih::MenuCommandCollector collector;

    const auto is_nowhere = (hittest.flags & HHT_NOWHERE) != 0;
    const auto column_index = is_nowhere ? std::nullopt : get_real_column_index(hittest.iItem);
    PlaylistViewColumn::ptr column = column_index ? g_columns[column_index_display_to_actual(*column_index)] : nullptr;
    const auto is_shift_down = (GetKeyState(VK_SHIFT) & 0x8000) != 0;

    if (column) {
        const auto sort_column = [this, column](bool descending, bool selection_only) {
            if (const auto display_index = find_display_index_for_column(column))
                this->sort_by_column(*display_index, descending, selection_only);
        };

        menu.append_command(collector.add([sort_column] { sort_column(false, false); }), L"&Sort ascending");
        menu.append_command(collector.add([sort_column] { sort_column(true, false); }), L"Sort &descending");

        if (is_shift_down) {
            uih::Menu selection_menu;
            selection_menu.append_command(
                collector.add([sort_column] { sort_column(false, true); }), L"Sort a&scending");
            selection_menu.append_command(
                collector.add([sort_column] { sort_column(true, true); }), L"Sort d&escending");
            menu.append_submenu(std::move(selection_menu), L"Se&lection");
        }
        menu.append_separator();
    }

    if (is_shift_down) {
        menu.append_command(collector.add([this, column, is_nowhere] {
            auto insert_index = is_nowhere ? g_columns.size() : 0;

            if (column) {
                if (const auto column_index = fbh::as_optional(g_columns.entries().find_item(column)))
                    insert_index = *column_index + 1;
            }

            const auto new_column = std::make_shared<PlaylistViewColumn>();
            new_column->def.name = "New column";
            g_columns.insert_column(insert_index, new_column);
            show_column_editor(get_wnd(), new_column, true);
        }),
            L"New column…");

        if (column) {
            menu.append_command(collector.add([this, column] {
                const auto column_index = fbh::as_optional(g_columns.entries().find_item(column));

                if (!column_index)
                    return;

                const auto duplicate = std::make_shared<PlaylistViewColumn>(column->def);
                duplicate->def.name.modify([](auto& name) { name += " (copy)"; });
                g_columns.insert_column(*column_index + 1, duplicate);
                show_column_editor(get_wnd(), duplicate, true);
            }),
                L"Duplicate column…");

            menu.append_command(collector.add([this, column] {
                if (!g_columns.entries().have_item(column))
                    return;

                const auto message
                    = std::format("Are you sure you want to delete the column ‘{}’?", column->def.name.get().c_str());

                if (!dark::modal_info_box(get_wnd(), "Delete column", message.c_str(), uih::InfoBoxType::Neutral,
                        uih::InfoBoxModalType::YesNo))
                    return;

                g_columns.remove_column(column);
            }),
                L"Delete column");
        }
        menu.append_separator();
    }

    if (column) {
        menu.append_command(
            collector.add([this, column] { show_column_width_editor(get_wnd(), column); }), L"Set &width");
        menu.append_command(collector.add([this, column] { show_column_editor(get_wnd(), column); }), L"&Edit column");
        menu.append_separator();
    }

    menu.append_command(collector.add([] {
        cfg_nohscroll = cfg_nohscroll == 0;
        g_on_autosize_change();
    }),
        L"&Auto-sizing columns", {.is_checked = cfg_nohscroll != 0});

    menu.append_command(collector.add([] {
        cfg_show_artwork = !cfg_show_artwork;
        g_on_show_artwork_change();
    }),
        L"&Artwork", {.is_checked = cfg_show_artwork});

    menu.append_separator();

    pfc::string8 playlist_name;
    const auto playlist_api = playlist_manager::get();
    playlist_api->activeplaylist_get_name(playlist_name);

    auto playlist_columns = g_columns.entries() | std::views::filter([&](auto&& candidate_column) {
        return (!column || candidate_column != column)
            && string::match_wildcard_pattern(playlist_name.c_str(), candidate_column->def.playlist_filter_mode,
                candidate_column->def.playlist_filter_pattern.get());
    }) | std::ranges::to<std::vector>();

    std::ranges::sort(playlist_columns, [](auto&& left, auto&& right) {
        return StrCmpLogicalW(mmh::to_utf16(left->def.name.get().c_str()).c_str(),
                   mmh::to_utf16(right->def.name.get().c_str()).c_str())
            < 0;
    });

    auto pinned_columns = playlist_columns
        | std::views::filter([&](auto&& candidate_column) { return candidate_column->def.is_pinned; })
        | std::ranges::to<std::vector>();

    auto unpinned_columns = playlist_columns
        | std::views::filter([&](auto&& candidate_column) { return !candidate_column->def.is_pinned; })
        | std::ranges::to<std::vector>();

    const auto append_column_item = [&collector](auto& menu_, auto& column_) {
        const auto title = mmh::to_utf16(column_->def.name.get().c_str());
        menu_.append_command(collector.add([column_] { column_->def.is_shown = !column_->def.is_shown; }), title,
            {.is_checked = column_->def.is_shown});
    };

    if (column)
        append_column_item(menu, column);

    for (const auto& playlist_column : pinned_columns)
        append_column_item(menu, playlist_column);

    if (unpinned_columns.size() > 0) {
        uih::Menu more_columns_submenu;

        for (const auto& playlist_column : unpinned_columns)
            append_column_item(more_columns_submenu, playlist_column);

        menu.append_submenu(
            std::move(more_columns_submenu), column || pinned_columns.size() > 0 ? L"More &columns" : L"&Columns");
    }

    menu.append_separator();
    menu.append_command(
        collector.add([] { ui_control::get()->show_preferences(columns::config_get_playlist_view_guid()); }),
        L"&Preferences");

    menu_helpers::win32_auto_mnemonics(menu.get());
    collector.execute(menu.run(get_wnd(), pt));

    return true;
}

void PlaylistView::notify_on_menu_select(WPARAM wp, LPARAM lp)
{
    if (HIWORD(wp) & MF_POPUP) {
        m_status_text_override.release();
    } else {
        if (m_contextmenu_manager.is_valid() || m_mainmenu_manager.is_valid()) {
            unsigned id = LOWORD(wp);

            bool set = false;

            pfc::string8 desc;

            if (m_mainmenu_manager.is_valid() && id < m_contextmenu_manager_base) {
                set = m_mainmenu_manager->get_description(id - m_mainmenu_manager_base, desc);
            } else if (m_contextmenu_manager.is_valid() && id >= m_contextmenu_manager_base) {
                contextmenu_node* node = m_contextmenu_manager->find_by_id(id - m_contextmenu_manager_base);
                if (node)
                    set = node->get_description(desc);
            }

            ui_status_text_override::ptr p_status_override;

            if (set) {
                get_host()->override_status_text_create(p_status_override);

                if (p_status_override.is_valid()) {
                    p_status_override->override_text(desc);
                }
            }
            m_status_text_override = p_status_override;
        }
    }
}

bool PlaylistView::notify_on_contextmenu(const POINT& pt, bool from_keyboard)
{
    constexpr auto ID_SELECTION_BASE = 0x1000;
    constexpr auto ID_CUSTOM_BASE = 0x2000;

    const auto selection_count = m_playlist_api->activeplaylist_get_selection_count(2);
    const auto playlist_selection_exists = selection_count > 0;
    const auto show_shortcuts = standard_config_objects::query_show_keyboard_shortcuts_in_menus();

    uih::Menu menu;
    uih::MenuCommandCollector collector;

    mainmenu_manager::ptr mainmenu_api;
    contextmenu_manager::ptr contextmenu_api;

    playlist_position_reference_tracker tracked_item;
    tracked_item.m_playlist = m_playlist_api->get_active_playlist();

    auto client_pt = pt;
    ScreenToClient(get_wnd(), &client_pt);
    const auto hit_test = hit_test_ex(client_pt);

    if (hit_test.category == HitTestCategory::OnGroupInfoArea) {
        tracked_item.m_item = hit_test.index;

        menu.append_command(collector.add([&] {
            if (tracked_item.m_playlist == SIZE_MAX || tracked_item.m_item == SIZE_MAX
                || tracked_item.m_playlist != m_playlist_api->get_active_playlist())
                return;

            const auto item = get_item(tracked_item.m_item);
            const auto group = item->get_leaf_group();

            if (!group)
                return;

            group->reset_artwork();
            m_artwork_manager->cancel_for_group(group);
            invalidate_item_group_info_area(tracked_item.m_item);
        }),
            L"Reload");

        menu.append_command(collector.add([&] {
            flush_artwork_images();
            invalidate_all();
        }),
            L"Reload all");
    } else {
        const auto mainmenu_flags = show_shortcuts ? mainmenu_manager::flag_show_shortcuts : 0;
        const auto mainmenu_part
            = playlist_selection_exists ? mainmenu_groups::edit_part2_selection : mainmenu_groups::edit_part1;

        if (selection_count == 1) {
            pfc::bit_array_bittable selection(m_playlist_api->activeplaylist_get_item_count());
            m_playlist_api->activeplaylist_get_selection_mask(selection);

            for (const auto index : std::ranges::views::iota(0uz, selection.size())) {
                if (selection[index]) {
                    tracked_item.m_item = index;
                    break;
                }
            }

            menu.append_command(collector.add([&] {
                if (tracked_item.m_playlist != std::numeric_limits<size_t>::max()
                    && tracked_item.m_item != std::numeric_limits<size_t>::max()) {
                    m_playlist_api->playlist_execute_default_action(tracked_item.m_playlist, tracked_item.m_item);
                }
            }),
                L"Play"_zv, {.is_default = true});
            menu.append_separator();
        }

        mainmenu_api = mainmenu_manager::get();
        mainmenu_api->instantiate(mainmenu_part);
        mainmenu_api->generate_menu_win32(
            menu.get(), ID_SELECTION_BASE, ID_CUSTOM_BASE - ID_SELECTION_BASE, mainmenu_flags);

        if (menu.size() > 0)
            menu.append_separator();

        if (playlist_selection_exists) {
            menu.append_command(collector.add([&] { playlist_utils::cut(); }), L"Cut");
            menu.append_command(collector.add([&] { playlist_utils::copy(); }), L"Copy");
        }

        const auto can_paste = playlist_utils::check_clipboard();

        if (can_paste || !playlist_selection_exists)
            menu.append_command(collector.add([&] {
                if (playlist_selection_exists || from_keyboard) {
                    playlist_utils::paste_at_focused_item(get_wnd());
                } else {
                    playlist_utils::paste(get_wnd(), (std::numeric_limits<size_t>::max)());
                }
            }),
                L"Paste", {.is_disabled = !can_paste});

        if (playlist_selection_exists) {
            menu.append_separator();

            contextmenu_api = contextmenu_manager::get();
            const auto contextmenu_flags = show_shortcuts ? contextmenu_manager::flag_show_shortcuts : 0;

            const keyboard_shortcut_manager::shortcut_type shortcuts[]
                = {keyboard_shortcut_manager::TYPE_CONTEXT_PLAYLIST, keyboard_shortcut_manager::TYPE_CONTEXT};
            contextmenu_api->set_shortcut_preference(shortcuts, gsl::narrow<unsigned>(std::size(shortcuts)));
            contextmenu_api->init_context_playlist(contextmenu_flags);
            contextmenu_api->win32_build_menu(menu.get(), ID_CUSTOM_BASE, -1);
        }
    }

    menu_helpers::win32_auto_mnemonics(menu.get());
    m_contextmenu_manager_base = ID_CUSTOM_BASE;
    m_mainmenu_manager_base = ID_SELECTION_BASE;
    m_mainmenu_manager = mainmenu_api;
    m_contextmenu_manager = contextmenu_api;

    uie::window_ptr self_ptr = this;

    const auto cmd = menu.run(get_wnd(), pt);

    m_status_text_override.release();
    m_mainmenu_manager.release();
    m_contextmenu_manager.release();

    if (cmd >= ID_CUSTOM_BASE && contextmenu_api.is_valid())
        contextmenu_api->execute_by_id(cmd - ID_CUSTOM_BASE);
    else if (cmd >= ID_SELECTION_BASE && cmd < ID_CUSTOM_BASE && mainmenu_api.is_valid())
        mainmenu_api->execute_command(cmd - ID_SELECTION_BASE);
    else if (cmd > 0 && cmd < ID_SELECTION_BASE)
        collector.execute(cmd);

    return true;
}

void PlaylistView::notify_update_item_data(size_t index)
{
    string_array& subitems = get_item_subitems(index);
    PlaylistViewItem* item = get_item(index);

    pfc::string8_fast_aggressive output_buffer;
    pfc::string8_fast_aggressive str_dummy;
    output_buffer.prealloc(32);
    GlobalVariableList globals;
    bool b_global = m_track_values_script.is_valid();
    SYSTEMTIME st{};
    GetLocalTime(&st);

    DateTitleformatHook tf_hook_date(&st);
    auto extra_fields_provider_tf_hook = create_extra_fields_provider_tf_hook();

    const auto items_font_size = get_items_font_size_pt().value_or(0.f);
    const auto group_font_size = get_group_font_size_pt().value_or(0.f);
    tf::TextFormatTitleformatHook text_format_tf_hook(get_items_font_size_pt().value_or(0.f));

    if (b_global) {
        SetGlobalTitleformatHook<true, false> tf_hook_set_global(globals);
        tf::SplitterTitleformatHook tf_hook(
            &tf_hook_set_global, &tf_hook_date, &extra_fields_provider_tf_hook, &text_format_tf_hook);
        m_playlist_api->activeplaylist_item_format_title(
            index, &tf_hook, str_dummy, m_track_values_script, nullptr, play_control::display_level_all);
    }

    CellStyleData style_data_item = CellStyleData::create_default();

    bool colour_global_av = false;
    size_t column_count = m_column_data.get_count();

    const auto were_all_subitems_stale = subitems.size() != column_count;
    subitems.resize(column_count);

    item->m_style_data.set_count(column_count);

    metadb_handle_ptr ptr;
    m_playlist_api->activeplaylist_get_item_handle(ptr, index);

    SetGlobalTitleformatHook<false, true> tf_hook_get_global(globals);

    const auto item_display_index = get_item_display_index(index);
    const auto group_count = item->get_group_count();
    size_t group_display_index{item_display_index};

    for (auto group_index : ranges::views::iota(0uz, group_count) | ranges::views::reverse) {
        if (!is_group_visible(index, group_index))
            continue;

        --group_display_index;

        const auto group = item->get_group(group_index);

        if (group->m_style_data.is_valid())
            continue;

        tf::MergingTextFormatTitleformatHook group_style_text_format_tf_hook(group_font_size, {});

        CellStyleData style_data_group = CellStyleData::create_default();
        if (ptr.is_valid() && m_style_script.is_valid()) {
            StyleTitleformatHook tf_hook_style(style_data_group, group_display_index, true);
            tf::SplitterTitleformatHook tf_hook(&tf_hook_style, b_global ? &tf_hook_get_global : nullptr, &tf_hook_date,
                &extra_fields_provider_tf_hook, &group_style_text_format_tf_hook);
            ptr->format_title(&tf_hook, output_buffer, m_style_script, nullptr);
        }

        style_data_group.format_properties = group_style_text_format_tf_hook.consume_result();
        style_cache_manager::g_add_object(style_data_group, group->m_style_data);
    }

    uih::text_style::FormatProperties global_format_properties;

    for (size_t i = 0; i < column_count; i++) {
        assert(item->m_stale_subitems.size() == 0 || item->m_stale_subitems.size() == column_count);

        const auto is_stale
            = were_all_subitems_stale || (item->m_stale_subitems.size() == column_count && item->m_stale_subitems[i]);

        if (is_stale) {
            tf::SplitterTitleformatHook tf_hook(b_global ? &tf_hook_get_global : nullptr, &tf_hook_date,
                &extra_fields_provider_tf_hook, &text_format_tf_hook);

            m_playlist_api->activeplaylist_item_format_title(index, &tf_hook, output_buffer,
                m_column_data[i].m_display_script, nullptr, playback_control::display_level_all);

            subitems[i] = output_buffer;
        }

        if (item->m_style_data[i].is_valid())
            continue;

        CellStyleData style_temp = CellStyleData::create_default();

        bool b_custom = m_column_data[i].m_style_script.is_valid();

        if (!colour_global_av) {
            if (m_style_script.is_valid()) {
                StyleTitleformatHook tf_hook_style(style_data_item, item_display_index);
                tf::MergingTextFormatTitleformatHook global_style_text_format_tf_hook(items_font_size, {});
                tf::SplitterTitleformatHook global_style_tf_hook(&tf_hook_style,
                    b_global ? &tf_hook_get_global : nullptr, &tf_hook_date, &extra_fields_provider_tf_hook,
                    &global_style_text_format_tf_hook);

                m_playlist_api->activeplaylist_item_format_title(index, &global_style_tf_hook, output_buffer,
                    m_style_script, nullptr, play_control::display_level_all);

                global_format_properties = global_style_text_format_tf_hook.consume_result();
            }

            colour_global_av = true;
        }

        style_temp = style_data_item;

        if (b_custom && m_column_data[i].m_style_script.is_valid()) {
            StyleTitleformatHook tf_hook_style(style_temp, item_display_index);
            tf::MergingTextFormatTitleformatHook item_style_text_format_tf_hook(
                items_font_size, global_format_properties);
            tf::SplitterTitleformatHook column_style_tf_hook(&tf_hook_style, b_global ? &tf_hook_get_global : nullptr,
                &tf_hook_date, &extra_fields_provider_tf_hook, &item_style_text_format_tf_hook);

            m_playlist_api->activeplaylist_item_format_title(index, &column_style_tf_hook, output_buffer,
                m_column_data[i].m_style_script, nullptr, play_control::display_level_all);

            style_temp.format_properties = item_style_text_format_tf_hook.consume_result();
        } else {
            style_temp.format_properties = global_format_properties;
        }

        style_cache_manager::g_add_object(style_temp, get_item(index)->m_style_data[i]);
    }

    item->m_stale_subitems.clear();
}

const style_data_t& PlaylistView::get_style_data(size_t index)
{
    const auto item = get_item(index);
    const auto any_styles_stale = item->m_style_data.get_count() != get_column_count()
        || std::ranges::any_of(item->m_style_data, [](const auto& style_data) { return !style_data.is_valid(); });

    if (any_styles_stale)
        notify_update_item_data(index);

    return item->m_style_data;
}
bool PlaylistView::notify_on_middleclick(bool on_item, size_t index)
{
    return playlist_item_helpers::MiddleClickActionManager::run(cfg_playlist_middle_action, on_item, index);
}
bool PlaylistView::notify_on_doubleleftclick_nowhere()
{
    if (cfg_playlist_double.get_value().m_command != pfc::guid_null)
        return helpers::execute_main_menu_command(cfg_playlist_double);
    return false;
}

void PlaylistView::get_insert_items(size_t start, size_t count, InsertItemsContainer& items)
{
    items.set_count(count);

    metadb_handle_list_t<pfc::alloc_fast_aggressive> handles;
    handles.prealloc(count);

    bit_array_range bit_table(start, count);
    m_playlist_api->activeplaylist_get_items(handles, bit_table);

    const auto group_count = m_scripts.get_count();
    const auto metadb_v2_api = metadb_v2::tryGet();

    pfc::string8 playlist_name;
    m_playlist_api->activeplaylist_get_name(playlist_name);

    tf::FieldProviderTitleformatHook playlist_name_tf_hook({{"playlist_name", playlist_name}});
    tf::TextFormatTitleformatHook text_format_tf_hook(get_group_font_size_pt().value_or(0.f));
    tf::SplitterTitleformatHook combined_tf_hooks(&playlist_name_tf_hook, &text_format_tf_hook);

    if (metadb_v2_api.is_valid()) {
        metadb_v2_api->queryMultiParallel_(handles,
            [this, &handles, &items, &combined_tf_hooks, group_count](size_t index, const metadb_v2::rec_t& rec) {
                metadb_handle_v2::ptr track;
                track &= handles[index];

                std::string title;
                mmh::StringAdaptor adapted_string(title);

                items[index].m_groups.resize(group_count);

                for (auto&& [script, group] : ranges::views::zip(m_scripts, items[index].m_groups)) {
                    track->formatTitle_v2(rec, &combined_tf_hooks, adapted_string, script, nullptr);
                    group = title.c_str();
                }
            });

        return;
    }

    concurrency::parallel_for(0uz, count, [this, &items, &handles, &combined_tf_hooks, group_count](size_t index) {
        pfc::string8_fast temp;
        temp.prealloc(32);
        items[index].m_groups.resize(group_count);
        for (size_t i = 0; i < group_count; i++) {
            handles[index]->format_title(&combined_tf_hooks, temp, m_scripts[i], nullptr);
            items[index].m_groups[i] = temp;
        }
    });
}

void PlaylistView::flush_items()
{
    InsertItemsContainer items;
    get_insert_items(0, m_playlist_api->activeplaylist_get_item_count(), items);
    replace_items(0, items);
}
void PlaylistView::reset_items()
{
    clear_all_items();
    InsertItemsContainer items;
    get_insert_items(0, m_playlist_api->activeplaylist_get_item_count(), items);
    insert_items(0, items.get_size(), items.get_ptr());
}

size_t PlaylistView::get_highlight_item()
{
    if (play_control::get()->is_playing()) {
        size_t playing_index;
        size_t playing_playlist;
        m_playlist_api->get_playing_item_location(&playing_playlist, &playing_index);
        if (playing_playlist == m_playlist_api->get_active_playlist())
            return playing_index;
    }
    return pfc_infinite;
}

bool PlaylistView::notify_on_keyboard_keydown_filter(UINT msg, WPARAM wp, LPARAM lp)
{
    return g_process_keydown_keyboard_shortcuts(wp);
}

bool PlaylistView::notify_on_keyboard_keydown_remove()
{
    m_playlist_api->activeplaylist_undo_backup();
    m_playlist_api->activeplaylist_remove_selection();
    return true;
}

bool PlaylistView::notify_on_keyboard_keydown_search()
{
    if (cfg_use_search_bar) {
        show_search_box("Search playlist");
        return true;
    }

    return standard_commands::main_playlist_search();
}

bool PlaylistView::notify_on_keyboard_keydown_undo()
{
    m_playlist_api->activeplaylist_undo_restore();
    return true;
}
bool PlaylistView::notify_on_keyboard_keydown_redo()
{
    m_playlist_api->activeplaylist_redo_restore();
    return true;
}
bool PlaylistView::notify_on_keyboard_keydown_cut()
{
    return playlist_utils::cut();
}
bool PlaylistView::notify_on_keyboard_keydown_copy()
{
    return playlist_utils::copy();
}
bool PlaylistView::notify_on_keyboard_keydown_paste()
{
    return playlist_utils::paste_at_focused_item(get_wnd());
}

size_t PlaylistView::storage_get_focus_item() const
{
    return playlist_manager::get()->activeplaylist_get_focus_item();
}
void PlaylistView::storage_set_focus_item(size_t index)
{
    pfc::vartoggle_t<bool> tog(m_ignore_callback, true);
    playlist_manager::get()->activeplaylist_set_focus_item(index);
}
void PlaylistView::storage_get_selection_state(bit_array_var& out) const
{
    playlist_manager::get()->activeplaylist_get_selection_mask(out);
}
bool PlaylistView::storage_set_selection_state(
    const bit_array& p_affected, const bit_array& p_status, bit_array_var* p_changed)
{
    pfc::vartoggle_t<bool> tog(m_ignore_callback, true);

    const auto api = playlist_manager::get();

    size_t count = api->activeplaylist_get_item_count();
    bit_array_bittable previous_state(count);

    api->activeplaylist_get_selection_mask(previous_state);

    bool b_changed = false;

    for (size_t i = 0; i < count; i++)
        if (p_affected.get(i) && (p_status.get(i) != previous_state.get(i))) {
            b_changed = true;
            if (p_changed)
                p_changed->set(i, true);
            else
                break;
        }

    api->activeplaylist_set_selection(p_affected, p_status);
    return b_changed;
}
bool PlaylistView::storage_get_item_selected(size_t index) const
{
    return playlist_manager::get()->activeplaylist_is_item_selected(index);
}
size_t PlaylistView::storage_get_selection_count(size_t max) const
{
    return playlist_manager::get()->activeplaylist_get_selection_count(max);
}

void PlaylistView::execute_default_action(size_t index, size_t column, bool b_keyboard, bool b_ctrl)
{
    if (b_keyboard && b_ctrl) {
        const auto playlist_index = fbh::as_optional(m_playlist_api->get_active_playlist());

        if (!playlist_index)
            return;

        m_playlist_api->playlist_enum_items(
            *playlist_index,
            [&](size_t index_, const metadb_handle_ptr&, bool is_selected) {
                if (is_selected)
                    m_playlist_api->queue_add_item_playlist(*playlist_index, index_);
                return true;
            },
            bit_array_true());
        return;
    }

    m_playlist_api->activeplaylist_execute_default_action(index);
}
void PlaylistView::move_selection(int delta)
{
    m_playlist_api->activeplaylist_undo_backup();
    m_playlist_api->activeplaylist_move_selection(delta);
}

const GUID& PlaylistView::get_extension_guid() const
{
    return g_extension_guid;
}

void PlaylistView::get_name(pfc::string_base& out) const
{
    out.set_string("Playlist view");
}
bool PlaylistView::get_short_name(pfc::string_base& out) const
{
    out.set_string("Playlist");
    return true;
}
void PlaylistView::get_category(pfc::string_base& out) const
{
    out.set_string("Playlist Views");
}
unsigned PlaylistView::get_type() const
{
    return uie::type_panel | uie::type_playlist;
}

// {FB059406-5F14-4bd0-8A11-4242854CBBA5}
const GUID PlaylistView::g_extension_guid
    = {0xfb059406, 0x5f14, 0x4bd0, {0x8a, 0x11, 0x42, 0x42, 0x85, 0x4c, 0xbb, 0xa5}};

uie::window_factory<PlaylistView> g_pvt;

ColoursClient::factory<ColoursClient> g_appearance_client_ngpv_impl;

namespace {

class PlaylistViewItemFontClient : public fonts::client {
public:
    const GUID& get_client_guid() const override { return items_font_id; }
    void get_name(pfc::string_base& p_out) const override { p_out = "Playlist view: Items"; }

    fonts::font_type_t get_default_font_type() const override { return fonts::font_type_items; }

    void on_font_changed() const override { PlaylistView::s_on_font_change(); }
};

PlaylistViewItemFontClient::factory<PlaylistViewItemFontClient> _font_client_ngpv;

class PlaylistViewHeaderFontClient : public fonts::client {
public:
    const GUID& get_client_guid() const override { return header_font_id; }
    void get_name(pfc::string_base& p_out) const override { p_out = "Playlist view: Column titles"; }

    fonts::font_type_t get_default_font_type() const override { return fonts::font_type_items; }

    void on_font_changed() const override { PlaylistView::s_on_header_font_change(); }
};

PlaylistViewHeaderFontClient::factory<PlaylistViewHeaderFontClient> _font_header_client_ngpv;

class PlaylistViewGroupFontClient : public fonts::client {
public:
    const GUID& get_client_guid() const override { return group_font_id; }
    void get_name(pfc::string_base& p_out) const override { p_out = "Playlist view: Group titles"; }

    fonts::font_type_t get_default_font_type() const override { return fonts::font_type_items; }

    void on_font_changed() const override { PlaylistView::s_on_group_font_change(); }
};

PlaylistViewGroupFontClient::factory<PlaylistViewGroupFontClient> _font_group_header_client_ngpv;

class PlaylistViewSearchBarFontClient : public fonts::client {
public:
    const GUID& get_client_guid() const override { return search_bar_font_id; }
    void get_name(pfc::string_base& p_out) const override { p_out = "Playlist view: Search bar"; }

    fonts::font_type_t get_default_font_type() const override { return fonts::font_type_items; }

    void on_font_changed() const override { PlaylistView::s_on_search_bar_font_change(); }
};

PlaylistViewSearchBarFontClient::factory<PlaylistViewSearchBarFontClient> _font_search_bar_client_ngpv;

} // namespace

void ColoursClient::on_colour_changed(uint32_t mask) const
{
    if (cfg_show_artwork && cfg_artwork_reflection && (mask & (colours::colour_flag_background)))
        PlaylistView::s_flush_artwork();

    PlaylistView::s_update_all_items();
    PlaylistView::s_redraw_all();
}

void ColoursClient::on_bool_changed(uint32_t mask) const
{
    if (mask & colours::bool_flag_dark_mode_enabled)
        PlaylistView::s_on_dark_mode_status_change();
}

} // namespace cui::panels::playlist_view
