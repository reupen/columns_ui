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

const dark::DialogDarkModeConfig dark_mode_config{
    .button_ids = {IDC_PLAYLIST_FILTER_SYNTAX, IDC_REVERT_CHANGES, IDC_PICK_COLOUR, IDC_TOOLS, IDCANCEL, IDOK},
    .checkbox_ids = {IDC_SHOW_COLUMN, IDC_CUSTOM_COLOUR, IDC_CUSTOM_SORT},
    .combo_box_ids = {IDC_ALIGNMENT, IDC_PLAYLIST_FILTER_TYPE},
    .edit_ids = {IDC_NAME, IDC_EDIT_FIELD, IDC_PLAYLIST_FILTER_STRING, IDC_DISPLAY_SCRIPT, IDC_STYLE_SCRIPT,
        IDC_SORTING_SCRIPT, IDC_COLOUR}};

constexpr std::array hwnd_map_ctrl_ids = {IDC_SHOW_COLUMN, IDC_CUSTOM_COLOUR, IDC_CUSTOM_SORT, IDC_ALIGNMENT,
    IDC_PLAYLIST_FILTER_TYPE, IDC_NAME, IDC_EDIT_FIELD, IDC_PLAYLIST_FILTER_STRING, IDC_DISPLAY_SCRIPT,
    IDC_STYLE_SCRIPT, IDC_SORTING_SCRIPT, IDC_COLOUR, IDC_REVERT_CHANGES, IDCANCEL, IDOK};

constexpr std::array script_ctrl_ids{IDC_DISPLAY_SCRIPT, IDC_STYLE_SCRIPT, IDC_SORTING_SCRIPT};

std::unordered_map<PlaylistViewColumn::ptr, HWND> open_editor_windows;

struct OriginalValues {
    std::optional<pfc::string8> title;
    std::optional<bool> is_shown;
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

struct ColumnsWidthEditorState {
    OriginalValues original_values{};
    bool can_revert_changes{};
    std::unordered_map<int, HWND> hwnd_map;
    HWND revert_changes_wnd{};
    bool initialised{};
    std::shared_ptr<std::vector<EditorFontNotify>> editor_fonts;
    std::optional<utils::WindowResizeHelper> resize_helper;
    std::shared_ptr<utils::Subscriptions> subscriptions;
};

void update_observable(ColumnsWidthEditorState& state, auto& original_value, auto& observable, const auto& value)
{
    assert(!state.initialised || observable.get() != value);

    if (!state.initialised || observable.get() == value)
        return;

    if (!original_value)
        original_value.emplace(observable.get());

    if (!state.can_revert_changes) {
        EnableWindow(state.revert_changes_wnd, TRUE);
        state.can_revert_changes = true;
    }

    observable.set(value, &state);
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

                const auto bind_edit_control = [&](auto& value, int id) {
                    state.subscriptions->bind(
                        value, &state, [wnd, id](const auto& text) { uSetWindowText(GetDlgItem(wnd, id), text); });
                };

                bind_edit_control(column->def.title, IDC_NAME);
                bind_edit_control(column->def.edit_field, IDC_EDIT_FIELD);
                bind_edit_control(column->def.playlist_filter_pattern, IDC_PLAYLIST_FILTER_STRING);
                bind_edit_control(column->def.display_script, IDC_DISPLAY_SCRIPT);
                bind_edit_control(column->def.style_script, IDC_STYLE_SCRIPT);
                bind_edit_control(column->def.sorting_script, IDC_SORTING_SCRIPT);

                const auto bind_checkbox = [&](auto& value, int id) {
                    state.subscriptions->bind(value, &state,
                        [wnd, id](bool checked) { CheckDlgButton(wnd, id, checked ? BST_CHECKED : BST_UNCHECKED); });
                };

                bind_checkbox(column->def.is_shown, IDC_SHOW_COLUMN);
                bind_checkbox(column->def.use_custom_style_script, IDC_CUSTOM_COLOUR);
                bind_checkbox(column->def.use_custom_sorting_script, IDC_CUSTOM_SORT);

                state.subscriptions->bind(column->def.use_custom_style_script, nullptr,
                    [wnd](bool enabled) { EnableWindow(GetDlgItem(wnd, IDC_STYLE_SCRIPT), enabled); });

                state.subscriptions->bind(column->def.use_custom_sorting_script, nullptr,
                    [wnd](bool enabled) { EnableWindow(GetDlgItem(wnd, IDC_SORTING_SCRIPT), enabled); });

                state.subscriptions->bind(column->def.alignment, &state, [wnd](auto value) {
                    SendDlgItemMessage(wnd, IDC_ALIGNMENT, CB_SETCURSEL, static_cast<WPARAM>(value), 0);
                });

                state.subscriptions->bind(column->def.playlist_filter_mode, nullptr, [wnd](auto value) {
                    SendDlgItemMessage(wnd, IDC_PLAYLIST_FILTER_TYPE, CB_SETCURSEL, static_cast<WPARAM>(value), 0);

                    for (auto ctrl_id : {IDC_PLAYLIST_FILTER_STRING, IDC_PLAYLIST_FILTER_SYNTAX})
                        EnableWindow(GetDlgItem(wnd, ctrl_id), value != WildcardFilterType::FILTER_NONE);
                });

                state.revert_changes_wnd = GetDlgItem(wnd, IDC_REVERT_CHANGES);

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
                        {IDC_COLOUR, utils::resize_flags::move_x_y},
                        {IDC_PICK_COLOUR, utils::resize_flags::move_x_y},
                        {IDC_TOOLS, utils::resize_flags::move_x_y},
                        {IDC_REVERT_CHANGES, utils::resize_flags::move_y},
                        {IDCANCEL, utils::resize_flags::move_x_y},
                        {IDOK, utils::resize_flags::move_x_y},
                    });

                config::dialog_placement_manager.register_window(dialog_placement_id, wnd);

                state.initialised = true;
                return TRUE;
            }
            case WM_COMMAND: {
                switch (wp) {
                case IDC_SHOW_COLUMN:
                    update_observable(state, state.original_values.is_shown, column->def.is_shown,
                        Button_GetCheck(reinterpret_cast<HWND>(lp)) == BST_CHECKED);
                    return TRUE;
                case IDC_NAME | EN_CHANGE << 16:
                    update_observable(state, state.original_values.title, column->def.title,
                        uGetWindowText(reinterpret_cast<HWND>(lp)));
                    return TRUE;
                case IDC_EDIT_FIELD | EN_CHANGE << 16:
                    update_observable(state, state.original_values.edit_field, column->def.edit_field,
                        uGetWindowText(reinterpret_cast<HWND>(lp)));
                    return TRUE;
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
                case IDC_PLAYLIST_FILTER_STRING | EN_CHANGE << 16:
                    update_observable(state, state.original_values.playlist_filter_pattern,
                        column->def.playlist_filter_pattern, uGetWindowText(reinterpret_cast<HWND>(lp)));
                    return TRUE;
                case IDC_PLAYLIST_FILTER_SYNTAX:
                    dark::modeless_info_box(wnd, "Playlist filter syntax",
                        "Enter the playlist names to match, separated by semicolons (;).\n"
                        "\n"
                        "Matching is case-insensitive. Wildcards (* and ?) are allowed.",
                        uih::InfoBoxType::Neutral);
                    return TRUE;
                case IDC_DISPLAY_SCRIPT | EN_CHANGE << 16:
                    update_observable(state, state.original_values.display_script, column->def.display_script,
                        uGetWindowText(reinterpret_cast<HWND>(lp)));
                    return TRUE;
                case IDC_CUSTOM_COLOUR:
                    update_observable(state, state.original_values.use_custom_style_script,
                        column->def.use_custom_style_script,
                        Button_GetCheck(reinterpret_cast<HWND>(lp)) == BST_CHECKED);
                    return TRUE;
                case IDC_STYLE_SCRIPT | EN_CHANGE << 16:
                    update_observable(state, state.original_values.style_script, column->def.style_script,
                        uGetWindowText(reinterpret_cast<HWND>(lp)));
                    return TRUE;
                case IDC_CUSTOM_SORT:
                    update_observable(state, state.original_values.use_custom_sorting_script,
                        column->def.use_custom_sorting_script,
                        Button_GetCheck(reinterpret_cast<HWND>(lp)) == BST_CHECKED);
                    return TRUE;
                case IDC_SORTING_SCRIPT | EN_CHANGE << 16:
                    update_observable(state, state.original_values.sorting_script, column->def.sorting_script,
                        uGetWindowText(reinterpret_cast<HWND>(lp)));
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
                case IDC_REVERT_CHANGES: {
                    if (!state.can_revert_changes)
                        return TRUE;

                    state.initialised = false;

                    const auto revert_value = [](auto&& target, auto&& original) {
                        if (original)
                            target = *original;
                    };

                    revert_value(column->def.title, state.original_values.title);
                    revert_value(column->def.is_shown, state.original_values.is_shown);
                    revert_value(column->def.edit_field, state.original_values.edit_field);
                    revert_value(column->def.alignment, state.original_values.alignment);
                    revert_value(column->def.playlist_filter_mode, state.original_values.playlist_filter_mode);
                    revert_value(column->def.playlist_filter_pattern, state.original_values.playlist_filter_pattern);
                    revert_value(column->def.display_script, state.original_values.display_script);
                    revert_value(column->def.use_custom_style_script, state.original_values.use_custom_style_script);
                    revert_value(column->def.style_script, state.original_values.style_script);
                    revert_value(
                        column->def.use_custom_sorting_script, state.original_values.use_custom_sorting_script);
                    revert_value(column->def.sorting_script, state.original_values.sorting_script);

                    state.initialised = true;

                    state.original_values = OriginalValues{};
                    state.can_revert_changes = false;
                    EnableWindow(state.revert_changes_wnd, FALSE);

                    PlaylistView::g_on_columns_change();
                    return TRUE;
                }
                case IDCANCEL:
                    if (is_new) {
                        if (const auto index = fbh::as_optional(g_columns.entries().find_item(column))) {
                            g_columns.remove_column(*index);
                        }
                    }
                    [[fallthrough]];
                case IDOK:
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
            case WM_DESTROY:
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

} // namespace cui::panels::playlist_view
