#include "pch.h"
#include "columns_v2.h"
#include "dark_mode_dialog.h"
#include "string.h"
#include "ng_playlist/ng_playlist.h"

namespace cui::panels::playlist_view {

namespace {

std::unordered_map<PlaylistViewColumn::ptr, HWND> open_editor_windows;

std::optional<unsigned> get_edit_value(HWND edit_wnd)
{
    return string::parse_int_forgiving(uih::get_window_text(edit_wnd));
}

void initialise_edit_and_spin(HWND edit_wnd, HWND spin_wnd, auto value)
{
    uih::enhance_edit_control(edit_wnd);
    SendMessage(spin_wnd, UDM_SETRANGE32, 0, 9999);
    SendMessage(spin_wnd, UDM_SETPOS32, 0, value);
}

struct ColumnsWidthEditorState {
    int32_t original_width{};
    int32_t new_width{};
    uint32_t original_weight{};
    uint32_t new_weight{};
    HWND width_edit_wnd{};
    HWND width_spin_wnd{};
    HWND weight_edit_wnd{};
    HWND weight_spin_wnd{};
    bool initialised{};
    bool committed{};
    bool previewed{};
};

} // namespace

void show_columns_width_editor(HWND playlist_view_wnd, PlaylistViewColumn::ptr column)
{
    if (const auto iter = open_editor_windows.find(column); iter != open_editor_windows.end()) {
        SetForegroundWindow(iter->second);
        return;
    }

    const auto wnd = dark::modeless_dialog_box(IDD_EDIT_COLUMN_WIDTH,
        {.button_ids = {IDOK, IDCANCEL}, .spin_ids = {IDC_WIDTH_SPIN, IDC_WEIGHT_SPIN}}, playlist_view_wnd,
        [column,
            state{ColumnsWidthEditorState{.original_width = column->def.width,
                .new_width = column->def.width,
                .original_weight = column->def.weight,
                .new_weight = column->def.weight}}](auto wnd, auto msg, auto wp, auto lp) mutable {
            switch (msg) {
            case WM_INITDIALOG: {
                const auto title = std::format(L"{} – Edit width", mmh::to_utf16(column->def.title.c_str()));
                SetWindowText(wnd, title.c_str());

                state.width_edit_wnd = GetDlgItem(wnd, IDC_WIDTH);
                state.width_spin_wnd = GetDlgItem(wnd, IDC_WIDTH_SPIN);
                initialise_edit_and_spin(state.width_edit_wnd, state.width_spin_wnd, column->def.width);

                state.weight_edit_wnd = GetDlgItem(wnd, IDC_WEIGHT);
                state.weight_spin_wnd = GetDlgItem(wnd, IDC_WEIGHT_SPIN);
                initialise_edit_and_spin(state.weight_edit_wnd, state.weight_spin_wnd, column->def.weight);

                state.initialised = true;
                return TRUE;
            }
            case WM_COMMAND:
                switch (wp) {
                case IDC_WIDTH | EN_CHANGE << 16: {
                    if (!state.initialised)
                        return TRUE;

                    const auto new_value = get_edit_value(reinterpret_cast<HWND>(lp));

                    if (new_value && *new_value != static_cast<unsigned>(column->def.width)) {
                        column->def.width = static_cast<int>(*new_value);
                        state.new_width = *new_value;
                        state.previewed = true;
                        PlaylistView::g_on_column_widths_change();
                    }

                    return TRUE;
                }
                case IDC_WEIGHT | EN_CHANGE << 16: {
                    if (!state.initialised)
                        return TRUE;

                    const auto new_value = get_edit_value(reinterpret_cast<HWND>(lp));

                    if (new_value && *new_value != column->def.weight) {
                        column->def.weight = *new_value;
                        state.new_weight = *new_value;
                        state.previewed = true;
                        PlaylistView::g_on_column_widths_change();
                    }

                    return TRUE;
                }
                case IDOK: {
                    state.committed = true;
                    DestroyWindow(wnd);
                    return TRUE;
                }
                case IDCANCEL:
                    DestroyWindow(wnd);
                    return TRUE;
                }
                break;
            case WM_CLOSE:
                DestroyWindow(wnd);
                return TRUE;
            case WM_DESTROY:
                if (!state.committed && state.previewed && column->def.width == state.new_width
                    && column->def.weight == state.new_weight) {
                    column->def.width = state.original_width;
                    column->def.weight = state.original_weight;
                    PlaylistView::g_on_columns_change();
                }
                open_editor_windows.erase(column);
                break;
            }

            return FALSE;
        });

    ShowWindow(wnd, SW_SHOWNORMAL);
    open_editor_windows.insert_or_assign(column, wnd);
}

} // namespace cui::panels::playlist_view
