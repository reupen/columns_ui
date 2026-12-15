#include "pch.h"

#include "columns_v2.h"
#include "config.h"
#include "dark_mode_dialog.h"
#include "dialog_placement.h"
#include "format_code_generator.h"
#include "help.h"
#include "window_resize_helper.h"
#include "ng_playlist/ng_playlist.h"

namespace cui::panels::playlist_view {

namespace {

constexpr GUID dialog_placement_id{0x4415678c, 0xf979, 0x4d54, {0x83, 0x52, 0x51, 0x75, 0x5d, 0xb0, 0x75, 0x48}};
constexpr auto MSG_SAVE_CHANGES = WM_USER + 3;

const dark::DialogDarkModeConfig dark_mode_config{.button_ids
    = {IDC_PLAYLIST_FILTER_SYNTAX, IDC_REVERT_CHANGES, IDC_PICK_COLOUR, IDC_TOOLS, IDC_APPLY, IDCANCEL, IDOK},
    .checkbox_ids = {IDC_SHOW_COLUMN, IDC_PIN_COLUMN, IDC_CUSTOM_COLOUR, IDC_CUSTOM_SORT, IDC_AUTO_APPLY_SCRIPTS},
    .combo_box_ids = {IDC_ALIGNMENT, IDC_PLAYLIST_FILTER_TYPE},
    .edit_ids = {IDC_NAME, IDC_EDIT_FIELD, IDC_PLAYLIST_FILTER_STRING, IDC_DISPLAY_SCRIPT, IDC_STYLE_SCRIPT,
        IDC_SORTING_SCRIPT, IDC_COLOUR}};

constexpr std::array hwnd_map_ctrl_ids
    = {IDC_SHOW_COLUMN, IDC_PIN_COLUMN, IDC_CUSTOM_COLOUR, IDC_CUSTOM_SORT, IDC_ALIGNMENT, IDC_PLAYLIST_FILTER_TYPE,
        IDC_NAME, IDC_EDIT_FIELD, IDC_PLAYLIST_FILTER_STRING, IDC_DISPLAY_SCRIPT, IDC_STYLE_SCRIPT, IDC_SORTING_SCRIPT,
        IDC_COLOUR, IDC_AUTO_APPLY_SCRIPTS, IDC_APPLY, IDC_REVERT_CHANGES, IDCANCEL, IDOK};

constexpr std::array script_ctrl_ids{IDC_DISPLAY_SCRIPT, IDC_STYLE_SCRIPT, IDC_SORTING_SCRIPT};

cfg_bool last_auto_apply_scripts{{0x46a924f1, 0x71cd, 0x410b, {0x8f, 0x50, 0xcb, 0x39, 0xc8, 0x1c, 0x8c, 0x68}}, true};

std::unordered_map<PlaylistViewColumn::ptr, HWND> open_editor_windows;

struct OriginalValues {
    std::optional<pfc::string8> title;
    std::optional<bool> is_shown;
    std::optional<bool> is_pinned;
    std::optional<pfc::string8> display_script;
    std::optional<pfc::string8> edit_field;
    std::optional<bool> use_custom_style_script;
    std::optional<pfc::string8> style_script;
    std::optional<bool> use_custom_sorting_script;
    std::optional<pfc::string8> sorting_script;
    std::optional<Alignment> alignment;
    std::optional<WildcardFilterType> playlist_filter_mode;
    std::optional<pfc::string8> playlist_filter_pattern;
};

struct DirtyFlags {
    bool display_script{};
    bool use_custom_style_script{};
    bool style_script{};
    bool use_custom_sorting_script{};
    bool sorting_script{};

    bool any_set() const
    {
        return display_script || use_custom_style_script || style_script || use_custom_sorting_script || sorting_script;
    }
};

template <typename Value>
struct Setting {
    std::reference_wrapper<utils::Observable<Value>> column_value;
    std::reference_wrapper<std::optional<Value>> original_value;
    std::optional<std::reference_wrapper<bool>> dirty_flag;
};

struct ColumnsWidthEditorState {
    OriginalValues original_values{};
    DirtyFlags dirty_flags{};
    utils::Observable<bool> auto_apply_scripts{last_auto_apply_scripts};
    utils::Observable<bool> can_revert_changes{};
    std::unordered_map<int, HWND> hwnd_map;
    bool initialised{};
    std::shared_ptr<std::vector<EditorFontNotify>> editor_fonts;
    std::optional<utils::WindowResizeHelper> resize_helper;
    std::shared_ptr<utils::Subscriptions> subscriptions;
    std::unordered_map<int, Setting<pfc::string8>> string_settings;
    std::unordered_map<int, Setting<bool>> bool_settings;
};

void save_original_value(ColumnsWidthEditorState& state, auto& original_value, auto& observable)
{
    if (original_value)
        return;

    original_value.emplace(observable.get());
    state.can_revert_changes = true;
}

void update_observable(
    ColumnsWidthEditorState& state, auto& original_value, auto& observable, auto&& value, bool was_dirty = false)
{
    assert(!state.initialised || observable.get() != value || was_dirty);

    if (!state.initialised || observable.get() == value)
        return;

    save_original_value(state, original_value, observable);
    observable.set(std::forward<decltype(value)>(value), &state);
}

template <typename Value>
void handle_setting_update(ColumnsWidthEditorState& state, Setting<Value>& setting, auto&& new_value)
{
    if (state.auto_apply_scripts || !setting.dirty_flag) {
        update_observable(state, setting.original_value.get(), setting.column_value.get(),
            std::forward<decltype(new_value)>(new_value));
        return;
    }

    save_original_value(state, setting.original_value.get(), setting.column_value.get());

    if (!state.dirty_flags.any_set())
        EnableWindow(state.hwnd_map[IDC_APPLY], TRUE);

    if (setting.dirty_flag)
        setting.dirty_flag->get() = true;
}

void apply_scripts(ColumnsWidthEditorState& state)
{
    for (auto&& [id, setting] : state.bool_settings)
        if (setting.dirty_flag && setting.dirty_flag->get())
            update_observable(state, setting.original_value.get(), setting.column_value.get(),
                Button_GetCheck(state.hwnd_map[id]) == BST_CHECKED, true);

    for (auto&& [id, setting] : state.string_settings)
        if (setting.dirty_flag && setting.dirty_flag->get())
            update_observable(state, setting.original_value.get(), setting.column_value.get(),
                uGetWindowText(state.hwnd_map[id]), true);

    state.dirty_flags = {};
}

void set_control_value(HWND ctrl_wnd, const auto& value)
{
    if constexpr (std::is_same_v<std::decay_t<decltype(value)>, bool>)
        Button_SetCheck(ctrl_wnd, value ? BST_CHECKED : BST_UNCHECKED);
    else if constexpr (std::is_same_v<std::decay_t<decltype(value)>, pfc::string8>)
        uSetWindowText(ctrl_wnd, value.c_str());
    else
        static_assert(false, "Unexpected type");
}

void enable_window_for_checkbox(HWND button_wnd, HWND enable_wnd)
{
    EnableWindow(enable_wnd, Button_GetCheck(button_wnd) == BST_CHECKED);
}

} // namespace

void show_column_editor(HWND playlist_view_wnd, PlaylistViewColumn::ptr column, bool is_new)
{
    if (const auto iter = open_editor_windows.find(column); iter != open_editor_windows.end()) {
        SetForegroundWindow(iter->second);
        return;
    }

    const auto wnd = dark::modeless_dialog_box(IDD_EDIT_COLUMN, dark_mode_config, playlist_view_wnd,
        [column, is_new, state{ColumnsWidthEditorState{}}](auto wnd, auto msg, auto wp, auto lp) mutable -> INT_PTR {
            if (state.resize_helper && state.resize_helper->handle_message(wnd, msg, wp, lp))
                return TRUE;

            switch (msg) {
            case WM_INITDIALOG: {
                const auto title = std::format(L"{} – Edit column", mmh::to_utf16(column->def.title.get().c_str()));
                SetWindowText(wnd, title.c_str());
                state.subscriptions = std::make_shared<utils::Subscriptions>();

                state.hwnd_map = hwnd_map_ctrl_ids
                    | std::views::transform([&](auto ctrl_id) { return std::pair{ctrl_id, GetDlgItem(wnd, ctrl_id)}; })
                    | std::ranges::to<std::unordered_map>();

                for (const auto id : dark_mode_config.edit_ids)
                    uih::enhance_edit_control(state.hwnd_map[id]);

                state.bool_settings.insert_range(std::initializer_list<std::pair<int, Setting<bool>>>{
                    {IDC_SHOW_COLUMN, {column->def.is_shown, state.original_values.is_shown, {}}},
                    {IDC_PIN_COLUMN, {column->def.is_pinned, state.original_values.is_pinned, {}}},
                    {IDC_CUSTOM_COLOUR,
                        {column->def.use_custom_style_script, state.original_values.use_custom_style_script,
                            state.dirty_flags.use_custom_style_script}},
                    {IDC_CUSTOM_SORT,
                        {column->def.use_custom_sorting_script, state.original_values.use_custom_sorting_script,
                            state.dirty_flags.use_custom_sorting_script}}});

                state.string_settings.insert_range(std::initializer_list<std::pair<int, Setting<pfc::string8>>>{
                    {IDC_NAME, {column->def.title, state.original_values.title, {}}},
                    {IDC_EDIT_FIELD, {column->def.edit_field, state.original_values.edit_field, {}}},
                    {IDC_PLAYLIST_FILTER_STRING,
                        {column->def.playlist_filter_pattern, state.original_values.playlist_filter_pattern, {}}},
                    {IDC_DISPLAY_SCRIPT,
                        {column->def.display_script, state.original_values.display_script,
                            state.dirty_flags.display_script}},
                    {IDC_STYLE_SCRIPT,
                        {column->def.style_script, state.original_values.style_script, state.dirty_flags.style_script}},
                    {IDC_SORTING_SCRIPT,
                        {column->def.sorting_script, state.original_values.sorting_script,
                            state.dirty_flags.sorting_script}}});

                state.editor_fonts = std::make_shared<std::vector<EditorFontNotify>>();

                for (const auto ctrl_id : script_ctrl_ids) {
                    Edit_LimitText(GetDlgItem(wnd, ctrl_id), 0);
                    state.editor_fonts->emplace_back(state.hwnd_map[ctrl_id]);
                }

                if (is_new) {
                    ShowWindow(state.hwnd_map[IDC_REVERT_CHANGES], SW_HIDE);
                    ShowWindow(state.hwnd_map[IDOK], SW_SHOW);
                    SetWindowText(state.hwnd_map[IDCANCEL], L"Cancel");
                }

                colour_code_gen(wnd, IDC_COLOUR, true, true);

                for (const auto text : {L"Left", L"Centre", L"Right"})
                    SendDlgItemMessage(wnd, IDC_ALIGNMENT, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text));
                for (const auto text : {L"Show on all playlists", L"Show only on playlists:", L"Hide on playlists:"})
                    SendDlgItemMessage(wnd, IDC_PLAYLIST_FILTER_TYPE, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text));

                const auto bind_control = [&](auto& value, int id) {
                    const auto ctrl_wnd = state.hwnd_map[id];

                    state.subscriptions->bind(
                        value, &state, [ctrl_wnd](const auto& value) { set_control_value(ctrl_wnd, value); });
                };

                for (auto&& [id, setting] : state.string_settings)
                    bind_control(setting.column_value.get(), id);

                for (auto&& [id, setting] : state.bool_settings)
                    bind_control(setting.column_value.get(), id);

                enable_window_for_checkbox(state.hwnd_map[IDC_CUSTOM_COLOUR], state.hwnd_map[IDC_STYLE_SCRIPT]);
                enable_window_for_checkbox(state.hwnd_map[IDC_CUSTOM_SORT], state.hwnd_map[IDC_SORTING_SCRIPT]);

                state.subscriptions->bind(column->def.alignment, &state, [wnd](auto value) {
                    SendDlgItemMessage(wnd, IDC_ALIGNMENT, CB_SETCURSEL, static_cast<WPARAM>(value), 0);
                });

                state.subscriptions->bind(column->def.playlist_filter_mode, nullptr, [wnd](auto value) {
                    SendDlgItemMessage(wnd, IDC_PLAYLIST_FILTER_TYPE, CB_SETCURSEL, static_cast<WPARAM>(value), 0);

                    for (auto ctrl_id : {IDC_PLAYLIST_FILTER_STRING, IDC_PLAYLIST_FILTER_SYNTAX})
                        EnableWindow(GetDlgItem(wnd, ctrl_id), value != WildcardFilterType::FILTER_NONE);
                });

                Button_SetCheck(
                    state.hwnd_map[IDC_AUTO_APPLY_SCRIPTS], state.auto_apply_scripts ? BST_CHECKED : BST_UNCHECKED);

                state.subscriptions->bind(state.auto_apply_scripts, &state, [&](bool value) {
                    if (value)
                        apply_scripts(state);

                    EnableWindow(state.hwnd_map[IDC_APPLY], state.dirty_flags.any_set());
                });

                state.subscriptions->subscribe(state.can_revert_changes, &state,
                    [&](bool value) { EnableWindow(state.hwnd_map[IDC_REVERT_CHANGES], value); });

                state.resize_helper.emplace(wnd,
                    utils::WindowResizeHelper::ResizeConfigMap{
                        {IDC_NAME, utils::ResizeWeights{.width = 1. / 3.}},
                        {IDC_EDIT_FIELD_LABEL, utils::ResizeWeights{.x = 1. / 3., .width = 1. / 3.}},
                        {IDC_EDIT_FIELD, utils::ResizeWeights{.x = 1. / 3., .width = 1. / 3.}},
                        {IDC_ALIGNMENT_LABEL, utils::ResizeWeights{.x = 2. / 3., .width = 1. / 3.}},
                        {IDC_ALIGNMENT, utils::ResizeWeights{.x = 2. / 3., .width = 1. / 3.}},
                        {IDC_PLAYLIST_FILTER_STRING, utils::resize_flags::resize_width},
                        {IDC_PLAYLIST_FILTER_SYNTAX, utils::resize_flags::move_x},
                        {IDC_DISPLAY_SCRIPT, utils::ResizeWeights{.width = 1., .height = 2. / 5.}},
                        {IDC_CUSTOM_COLOUR, utils::ResizeWeights{.y = 2.5 / 6., .width = 1.}},
                        {IDC_STYLE_SCRIPT, utils::ResizeWeights{.y = 2.5 / 6., .width = 1., .height = 2.5 / 6.}},
                        {IDC_CUSTOM_SORT, utils::ResizeWeights{.y = 5. / 6.}},
                        {IDC_SORTING_SCRIPT, utils::ResizeWeights{.y = 5. / 6., .width = 1., .height = 1. / 6.}},
                        {IDC_COLOUR, utils::resize_flags::move_y},
                        {IDC_PICK_COLOUR, utils::resize_flags::move_y},
                        {IDC_TOOLS, utils::resize_flags::move_y},
                        {IDC_AUTO_APPLY_SCRIPTS, utils::resize_flags::move_x_y},
                        {IDC_APPLY, utils::resize_flags::move_x_y},
                        {IDC_REVERT_CHANGES, utils::resize_flags::move_y},
                        {IDCANCEL, utils::resize_flags::move_x_y},
                        {IDOK, utils::resize_flags::move_x_y},
                    });

                config::dialog_placement_manager.register_window(dialog_placement_id, wnd);

                state.initialised = true;
                return TRUE;
            }
            case WM_COMMAND: {
                if (const auto iter = state.bool_settings.find(LOWORD(wp));
                    iter != state.bool_settings.end() && HIWORD(wp) == BN_CLICKED) {
                    auto& setting = iter->second;
                    const auto new_value = Button_GetCheck(reinterpret_cast<HWND>(lp)) == BST_CHECKED;
                    handle_setting_update(state, setting, new_value);

                    if (wp == IDC_CUSTOM_COLOUR)
                        enable_window_for_checkbox(state.hwnd_map[IDC_CUSTOM_COLOUR], state.hwnd_map[IDC_STYLE_SCRIPT]);
                    else if (wp == IDC_CUSTOM_SORT)
                        enable_window_for_checkbox(state.hwnd_map[IDC_CUSTOM_SORT], state.hwnd_map[IDC_SORTING_SCRIPT]);

                    return TRUE;
                }

                if (const auto iter = state.string_settings.find(LOWORD(wp));
                    iter != state.string_settings.end() && HIWORD(wp) == EN_CHANGE) {
                    auto& setting = iter->second;
                    auto new_value = uGetWindowText(reinterpret_cast<HWND>(lp));
                    handle_setting_update(state, setting, std::move(new_value));
                    return TRUE;
                }

                switch (wp) {
                case IDC_ALIGNMENT | CBN_SELCHANGE << 16:
                    if (const auto index = ComboBox_GetCurSel(reinterpret_cast<HWND>(lp)); index != CB_ERR)
                        update_observable(state, state.original_values.alignment, column->def.alignment,
                            static_cast<Alignment>(index));
                    return TRUE;
                case IDC_PLAYLIST_FILTER_TYPE | CBN_SELCHANGE << 16:
                    if (const auto index = ComboBox_GetCurSel(reinterpret_cast<HWND>(lp)); index != CB_ERR)
                        update_observable(state, state.original_values.playlist_filter_mode,
                            column->def.playlist_filter_mode, static_cast<WildcardFilterType>(index));
                    return TRUE;
                case IDC_PLAYLIST_FILTER_SYNTAX:
                    dark::modeless_info_box(wnd, "Playlist filter syntax",
                        "Enter the playlist names to match, separated by semicolons (;).\n"
                        "\n"
                        "Matching is case-insensitive. Wildcards (* and ?) are allowed.",
                        uih::InfoBoxType::Neutral);
                    return TRUE;
                case IDC_PICK_COLOUR:
                    colour_code_gen(wnd, IDC_COLOUR, true, false);
                    return TRUE;
                case IDC_TOOLS: {
                    RECT rect{};
                    GetWindowRect(GetDlgItem(wnd, IDC_TOOLS), &rect);

                    uih::Menu menu;
                    uih::MenuCommandCollector collector;
                    menu.append_command(
                        collector.add([] { standard_commands::main_titleformat_help(); }), L"Title formatting help");
                    menu.append_command(
                        collector.add([wnd] { help::open_style_script_help(wnd); }), L"Style script help");
                    menu.append_command(
                        collector.add([wnd] { help::open_global_variables_help(wnd); }), L"Global variables help");
                    menu.append_separator();
                    menu.append_command(
                        collector.add([wnd] { help::open_text_styling_help(wnd); }), L"Text styling help");
                    menu.append_command(collector.add([wnd] { utils::open_format_code_generator(wnd, items_font_id); }),
                        L"Format code generator");
                    menu.append_separator();
                    menu.append_command(
                        collector.add([] { speedtest(g_columns.entries(), cfg_global != 0); }), L"Speed test");
                    menu.append_separator();
                    menu.append_command(collector.add([wnd, &state] {
                        if (auto font = fonts::select_font(wnd, cfg_editor_font->log_font)) {
                            cfg_editor_font = *font;
                            g_editor_font_notify.on_change();
                            for (auto& editor_font : *state.editor_fonts)
                                editor_font.on_change();
                        }
                    }),
                        L"Change editor font");

                    menu_helpers::win32_auto_mnemonics(menu.get());
                    collector.execute(menu.run(wnd, {rect.left, rect.bottom}));
                    return TRUE;
                }
                case IDC_AUTO_APPLY_SCRIPTS:
                    state.auto_apply_scripts = Button_GetCheck(state.hwnd_map[LOWORD(wp)]) == BST_CHECKED;
                    last_auto_apply_scripts = state.auto_apply_scripts;
                    return TRUE;
                case IDC_APPLY:
                    apply_scripts(state);
                    EnableWindow(state.hwnd_map[LOWORD(wp)], FALSE);
                    return TRUE;
                case IDC_REVERT_CHANGES: {
                    if (!state.can_revert_changes)
                        return TRUE;

                    state.initialised = false;

                    const auto revert_value = [](auto&& target, auto&& original) {
                        if (original)
                            target = *original;
                    };

                    const auto revert_value_with_dirty_flag
                        = [&](int ctrl_id, auto&& target, auto&& original, auto&& dirty_flag) {
                              if (!original)
                                  return;

                              if (dirty_flag && dirty_flag->get() && target.get() == *original) {
                                  const auto ctrl_wnd = state.hwnd_map[ctrl_id];
                                  set_control_value(ctrl_wnd, *original);
                                  dirty_flag->get() = false;
                                  return;
                              }

                              target = *original;
                          };

                    for (auto&& [id, setting] : state.bool_settings)
                        revert_value_with_dirty_flag(
                            id, setting.column_value.get(), setting.original_value.get(), setting.dirty_flag);

                    for (auto&& [id, setting] : state.string_settings)
                        revert_value_with_dirty_flag(
                            id, setting.column_value.get(), setting.original_value.get(), setting.dirty_flag);

                    revert_value(column->def.alignment, state.original_values.alignment);
                    revert_value(column->def.playlist_filter_mode, state.original_values.playlist_filter_mode);

                    state.initialised = true;

                    state.original_values = {};
                    state.dirty_flags = {};
                    state.can_revert_changes = false;

                    if (!state.auto_apply_scripts)
                        EnableWindow(state.hwnd_map[IDC_APPLY], FALSE);

                    enable_window_for_checkbox(state.hwnd_map[IDC_CUSTOM_COLOUR], state.hwnd_map[IDC_STYLE_SCRIPT]);
                    enable_window_for_checkbox(state.hwnd_map[IDC_CUSTOM_SORT], state.hwnd_map[IDC_SORTING_SCRIPT]);

                    return TRUE;
                }
                case IDCANCEL:
                    if (is_new) {
                        if (const auto index = fbh::as_optional(g_columns.entries().find_item(column))) {
                            g_columns.remove_column(*index);
                        }
                    }
                    DestroyWindow(wnd);
                    return TRUE;
                case IDOK:
                    if (is_new)
                        apply_scripts(state);

                    DestroyWindow(wnd);
                    return TRUE;
                }
                break;
            }
            case DM_GETDEFID:
                return MAKELRESULT(is_new ? IDOK : IDCANCEL, DC_HASDEFID);
            case WM_CLOSE:
                SendMessage(wnd, WM_COMMAND, IDCANCEL, 0);
                return TRUE;
            case MSG_SAVE_CHANGES:
                if (!is_new)
                    apply_scripts(state);
                return TRUE;
            case WM_DESTROY:
                if (!is_new)
                    apply_scripts(state);

                config::dialog_placement_manager.deregister_window(wnd);
                state.subscriptions.reset();
                open_editor_windows.erase(column);
                break;
            case WM_NCDESTROY:
                state.resize_helper.reset();
                break;
            }

            return FALSE;
        });

    ShowWindow(wnd, SW_SHOWNORMAL);
    open_editor_windows.insert_or_assign(column, wnd);
}

void save_column_editors_before_shutdown()
{
    for (const auto wnd : open_editor_windows | std::ranges::views::values)
        SendMessage(wnd, MSG_SAVE_CHANGES, 0, 0);
}

} // namespace cui::panels::playlist_view
