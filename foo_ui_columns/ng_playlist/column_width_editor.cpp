#include "pch.h"
#include "columns_v2.h"
#include "dark_mode_dialog.h"
#include "dialog_placement.h"
#include "ng_playlist.h"
#include "../string.h"

namespace cui::panels::playlist_view {

namespace {

constexpr GUID dialog_placement_id{0x47e81595, 0x9e65, 0x400b, {0x87, 0xae, 0xcb, 0x6f, 0x7e, 0x1d, 0x5c, 0x13}};

std::unordered_map<PlaylistViewColumn::ptr, HWND> open_editor_windows;

std::optional<int> get_edit_value(HWND edit_wnd)
{
    return string::parse_int_forgiving(uih::get_window_text(edit_wnd));
}

void initialise_edit_and_spin(HWND edit_wnd, HWND spin_wnd)
{
    uih::enhance_edit_control(edit_wnd);
    SendMessage(spin_wnd, UDM_SETRANGE32, 0, 9999);
}

struct OriginalValues {
    std::optional<uih::IntegerAndDpi<int32_t>> width;
    std::optional<uint32_t> weight;
};

struct ColumnsWidthEditorState {
    OriginalValues original_values{};
    HWND width_edit_wnd{};
    HWND width_spin_wnd{};
    HWND weight_edit_wnd{};
    HWND weight_spin_wnd{};
    HWND revert_changes_wnd{};
    bool initialised{};
    utils::Observable<bool> can_revert_changes;
    std::shared_ptr<utils::Subscriptions> subscriptions;
};

} // namespace

void show_column_width_editor(HWND playlist_view_wnd, PlaylistViewColumn::ptr column)
{
    if (const auto iter = open_editor_windows.find(column); iter != open_editor_windows.end()) {
        SetForegroundWindow(iter->second);
        return;
    }

    const auto wnd = dark::modeless_dialog_box(IDD_EDIT_COLUMN_WIDTH,
        {.button_ids = {IDC_REVERT_CHANGES, IDOK},
            .edit_ids = {IDC_WIDTH, IDC_WEIGHT},
            .spin_ids = {IDC_WIDTH_SPIN, IDC_WEIGHT_SPIN}},
        playlist_view_wnd, [column, state{ColumnsWidthEditorState{}}](auto wnd, auto msg, auto wp, auto lp) mutable {
            switch (msg) {
            case WM_INITDIALOG: {
                const auto title = std::format(L"{} – Edit width", mmh::to_utf16(column->def.name.get().c_str()));
                SetWindowText(wnd, title.c_str());
                state.subscriptions = std::make_shared<utils::Subscriptions>();

                state.width_edit_wnd = GetDlgItem(wnd, IDC_WIDTH);
                state.width_spin_wnd = GetDlgItem(wnd, IDC_WIDTH_SPIN);
                initialise_edit_and_spin(state.width_edit_wnd, state.width_spin_wnd);
                state.subscriptions->bind(column->def.width, &state, [&state](auto&& value) {
                    SendMessage(state.width_spin_wnd, UDM_SETPOS32, 0, value.get_scaled_value());
                });

                state.weight_edit_wnd = GetDlgItem(wnd, IDC_WEIGHT);
                state.weight_spin_wnd = GetDlgItem(wnd, IDC_WEIGHT_SPIN);
                initialise_edit_and_spin(state.weight_edit_wnd, state.weight_spin_wnd);
                state.subscriptions->bind(column->def.weight, &state,
                    [&state](auto&& value) { SendMessage(state.weight_spin_wnd, UDM_SETPOS32, 0, value); });

                state.revert_changes_wnd = GetDlgItem(wnd, IDC_REVERT_CHANGES);

                state.subscriptions->subscribe(state.can_revert_changes, &state,
                    [&](bool value) { EnableWindow(state.revert_changes_wnd, value); });

                config::dialog_placement_manager.register_window(dialog_placement_id, wnd);

                state.initialised = true;
                return TRUE;
            }
            case WM_COMMAND:
                switch (wp) {
                case IDC_WIDTH | EN_CHANGE << 16: {
                    if (!state.initialised)
                        return TRUE;

                    const auto new_value = get_edit_value(reinterpret_cast<HWND>(lp));

                    if (new_value && *new_value != column->def.width.get().get_scaled_value()) {
                        if (!state.original_values.width) {
                            state.original_values.width.emplace(column->def.width);
                            state.can_revert_changes = true;
                        }

                        column->def.width.set(*new_value, &state);
                    }

                    return TRUE;
                }
                case IDC_WEIGHT | EN_CHANGE << 16: {
                    if (!state.initialised)
                        return TRUE;

                    const auto new_value = get_edit_value(reinterpret_cast<HWND>(lp));

                    if (new_value && *new_value != static_cast<int>(column->def.weight)) {
                        if (!state.original_values.weight) {
                            state.original_values.weight.emplace(column->def.weight);
                            state.can_revert_changes = true;
                        }

                        column->def.weight.set(*new_value, &state);
                    }

                    return TRUE;
                }
                case IDCANCEL:
                case IDOK:
                    DestroyWindow(wnd);
                    return TRUE;
                case IDC_REVERT_CHANGES:
                    if (!state.can_revert_changes)
                        return TRUE;

                    if (state.original_values.width)
                        column->def.width = *state.original_values.width;

                    if (state.original_values.weight)
                        column->def.weight = *state.original_values.weight;

                    state.original_values = {};
                    state.can_revert_changes = false;

                    return TRUE;
                }
                break;
            case WM_CLOSE:
                DestroyWindow(wnd);
                return TRUE;
            case WM_DESTROY:
                config::dialog_placement_manager.deregister_window(wnd);
                state.subscriptions.reset();
                open_editor_windows.erase(column);
                break;
            }

            return FALSE;
        });

    ShowWindow(wnd, SW_SHOWNORMAL);
    open_editor_windows.insert_or_assign(column, wnd);
}

} // namespace cui::panels::playlist_view
