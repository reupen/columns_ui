#include "pch.h"
#include "item_details.h"
#include "config.h"
#include "dark_mode_dialog.h"
#include "dialog_placement.h"
#include "font_picker.h"
#include "format_code_generator.h"
#include "prefs_utils.h"
#include "string.h"

namespace cui::panels::item_details {

namespace {

const dark::DialogDarkModeConfig dark_mode_config{.button_ids = {IDC_GEN_COLOUR, IDC_TOOLS, IDOK, IDCANCEL},
    .combo_box_ids = {IDC_HALIGN, IDC_VALIGN, IDC_EDGESTYLE},
    .edit_ids = {IDC_SCRIPT, IDC_COLOUR_CODE, IDC_LEFT_PADDING, IDC_TOP_PADDING, IDC_RIGHT_PADDING, IDC_BOTTOM_PADDING},
    .spin_ids = {IDC_LEFT_PADDING_SPIN, IDC_TOP_PADDING_SPIN, IDC_RIGHT_PADDING_SPIN, IDC_BOTTOM_PADDING_SPIN}};

constexpr GUID dialog_placement_id{0xa5f49d33, 0xac71, 0x4f21, {0x9a, 0x63, 0xf8, 0x03, 0x11, 0x78, 0xce, 0x04}};

} // namespace

INT_PTR CALLBACK ItemDetailsConfig::on_message(HWND wnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (m_resize_helper && m_resize_helper->handle_message(wnd, msg, wp, lp))
        return TRUE;

    switch (msg) {
    case WM_INITDIALOG: {
        m_wnd = wnd;

        if (!m_modal) {
            m_this->set_config_wnd(wnd);
            ShowWindow(GetDlgItem(wnd, IDOK), SW_HIDE);
            SetWindowText(GetDlgItem(wnd, IDCANCEL), L"Close");
        }

        uih::enhance_edit_control(wnd, IDC_SCRIPT);
        uSetWindowText(GetDlgItem(wnd, IDC_SCRIPT), m_script);

        initialise_edit_and_spin(IDC_LEFT_PADDING, IDC_LEFT_PADDING_SPIN, m_left_padding);
        initialise_edit_and_spin(IDC_TOP_PADDING, IDC_TOP_PADDING_SPIN, m_top_padding);
        initialise_edit_and_spin(IDC_RIGHT_PADDING, IDC_RIGHT_PADDING_SPIN, m_right_padding);
        initialise_edit_and_spin(IDC_BOTTOM_PADDING, IDC_BOTTOM_PADDING_SPIN, m_bottom_padding);

        HWND wnd_combo = GetDlgItem(wnd, IDC_EDGESTYLE);
        ComboBox_AddString(wnd_combo, L"None");
        ComboBox_AddString(wnd_combo, L"Sunken");
        ComboBox_AddString(wnd_combo, L"Grey");
        ComboBox_SetCurSel(wnd_combo, m_edge_style);

        wnd_combo = GetDlgItem(wnd, IDC_HALIGN);
        ComboBox_AddString(wnd_combo, L"Left");
        ComboBox_AddString(wnd_combo, L"Centre");
        ComboBox_AddString(wnd_combo, L"Right");
        ComboBox_SetCurSel(wnd_combo, m_horizontal_alignment);

        wnd_combo = GetDlgItem(wnd, IDC_VALIGN);
        ComboBox_AddString(wnd_combo, L"Top");
        ComboBox_AddString(wnd_combo, L"Centre");
        ComboBox_AddString(wnd_combo, L"Bottom");
        ComboBox_SetCurSel(wnd_combo, m_vertical_alignment);

        uih::enhance_edit_control(wnd, IDC_COLOUR_CODE);
        colour_code_gen(wnd, IDC_COLOUR_CODE, false, true);

        m_resize_helper.emplace(wnd,
            utils::WindowResizeHelper::ResizeConfigMap{
                {IDC_SCRIPT, utils::resize_flags::resize_width_height},
                {IDC_TOOLS, utils::resize_flags::move_y},
                {IDC_COLOUR_CODE, utils::resize_flags::move_y},
                {IDC_GEN_COLOUR, utils::resize_flags::move_y},
                {IDC_HALIGN_STATIC, utils::resize_flags::move_y},
                {IDC_HALIGN, utils::resize_flags::move_y},
                {IDC_VALIGN_STATIC, utils::resize_flags::move_y},
                {IDC_VALIGN, utils::resize_flags::move_y},
                {IDC_LEFT_PADDING_LABEL, utils::resize_flags::move_y},
                {IDC_LEFT_PADDING, utils::resize_flags::move_y},
                {IDC_LEFT_PADDING_SPIN, utils::resize_flags::move_y},
                {IDC_LEFT_PADDING_PX, utils::resize_flags::move_y},
                {IDC_TOP_PADDING_LABEL, utils::resize_flags::move_y},
                {IDC_TOP_PADDING, utils::resize_flags::move_y},
                {IDC_TOP_PADDING_SPIN, utils::resize_flags::move_y},
                {IDC_TOP_PADDING_PX, utils::resize_flags::move_y},
                {IDC_RIGHT_PADDING_LABEL, utils::resize_flags::move_y},
                {IDC_RIGHT_PADDING, utils::resize_flags::move_y},
                {IDC_RIGHT_PADDING_SPIN, utils::resize_flags::move_y},
                {IDC_RIGHT_PADDING_PX, utils::resize_flags::move_y},
                {IDC_BOTTOM_PADDING_LABEL, utils::resize_flags::move_y},
                {IDC_BOTTOM_PADDING, utils::resize_flags::move_y},
                {IDC_BOTTOM_PADDING_SPIN, utils::resize_flags::move_y},
                {IDC_BOTTOM_PADDING_PX, utils::resize_flags::move_y},
                {IDC_EDGESTYLE_STATIC, utils::resize_flags::move_y},
                {IDC_EDGESTYLE, utils::resize_flags::move_y},
                {IDOK, utils::resize_flags::move_x_y},
                {IDCANCEL, utils::resize_flags::move_x_y},
            });

        if (!m_modal) {
            SendMessage(wnd, DM_SETDEFID, IDCANCEL, NULL);
            SetFocus(GetDlgItem(wnd, IDCANCEL));
        }

        config::dialog_placement_manager.register_window(dialog_placement_id, wnd);
        m_initialised = true;

        return FALSE;
    }
    case WM_DESTROY:
        config::dialog_placement_manager.deregister_window(wnd);
        m_resize_helper.reset();

        if (m_timer_active)
            on_timer();

        if (!m_modal)
            m_this->set_config_wnd(nullptr);
        break;
    case WM_NCDESTROY:
        m_wnd = nullptr;
        break;
    case WM_CLOSE:
        if (m_modal) {
            SendMessage(wnd, WM_COMMAND, IDCANCEL, NULL);
            return TRUE;
        }
        break;
    case WM_TIMER:
        if (wp == timer_id)
            on_timer();
        break;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDOK:
            if (m_modal)
                EndDialog(wnd, 1);
            return TRUE;
        case IDCANCEL:
            if (m_modal)
                EndDialog(wnd, 0);
            else {
                DestroyWindow(wnd);
            }
            return TRUE;
        case IDC_GEN_COLOUR:
            colour_code_gen(wnd, IDC_COLOUR_CODE, false, false);
            break;
        case IDC_TOOLS:
            prefs::show_generic_title_formatting_tools_menu(
                wnd, reinterpret_cast<HWND>(lp), g_guid_item_details_font_client);
            break;
        case IDC_SCRIPT:
            switch (HIWORD(wp)) {
            case EN_CHANGE:
                m_script = uGetWindowText(HWND(lp));
                if (!m_modal)
                    start_timer();
                break;
            }
            break;
        case IDC_EDGESTYLE:
            switch (HIWORD(wp)) {
            case CBN_SELCHANGE:
                m_edge_style = ComboBox_GetCurSel((HWND)lp);
                if (!m_modal) {
                    m_this->set_edge_style(m_edge_style);
                    cfg_item_details_edge_style = m_edge_style;
                }
                break;
            }
            break;
        case IDC_HALIGN:
            switch (HIWORD(wp)) {
            case CBN_SELCHANGE:
                m_horizontal_alignment = ComboBox_GetCurSel((HWND)lp);
                if (!m_modal) {
                    m_this->set_horizontal_alignment(m_horizontal_alignment);
                    cfg_item_details_horizontal_alignment = m_horizontal_alignment;
                }
                break;
            }
            break;
        case IDC_VALIGN:
            switch (HIWORD(wp)) {
            case CBN_SELCHANGE:
                m_vertical_alignment = static_cast<VerticalAlignment>(ComboBox_GetCurSel((HWND)lp));
                if (!m_modal) {
                    m_this->set_vertical_alignment(m_vertical_alignment);
                    cfg_item_details_vertical_alignment = WI_EnumValue(m_vertical_alignment);
                }
                break;
            }
            break;
        case IDC_LEFT_PADDING:
        case IDC_TOP_PADDING:
        case IDC_RIGHT_PADDING:
        case IDC_BOTTOM_PADDING: {
            if (!m_initialised || HIWORD(wp) != EN_CHANGE)
                break;

            const auto value = string::parse_int_forgiving(uih::get_window_text(reinterpret_cast<HWND>(lp)));
            const auto clamped_value = std::clamp(value.value_or(0), s_lower_padding_limit(), s_upper_padding_limit());

            struct PaddingInfo {
                uih::IntegerAndDpi<int>* member;
                ItemDetails::PaddingSide padding_side;
            };

            std::unordered_map<int, PaddingInfo> padding_info_map{
                {IDC_LEFT_PADDING, {&m_left_padding, ItemDetails::PaddingSide::Left}},
                {IDC_TOP_PADDING, {&m_top_padding, ItemDetails::PaddingSide::Top}},
                {IDC_RIGHT_PADDING, {&m_right_padding, ItemDetails::PaddingSide::Right}},
                {IDC_BOTTOM_PADDING, {&m_bottom_padding, ItemDetails::PaddingSide::Bottom}},
            };

            const auto& [member, padding_side] = padding_info_map[LOWORD(wp)];
            *member = clamped_value;

            if (!m_modal)
                m_this->set_padding(padding_side, *member);

            break;
        }
        }
        break;
    }
    return FALSE;
}

void ItemDetailsConfig::initialise_edit_and_spin(int edit_id, int spin_id, uih::IntegerAndDpi<int>& value) const
{
    uih::enhance_edit_control(m_wnd, edit_id);
    SendDlgItemMessage(m_wnd, spin_id, UDM_SETRANGE32, s_lower_padding_limit(), s_upper_padding_limit());
    SendDlgItemMessage(m_wnd, spin_id, UDM_SETPOS32, NULL, value.get_scaled_value());
}

void ItemDetailsConfig::on_timer()
{
    m_this->set_script(m_script);
    kill_timer();
}

void ItemDetailsConfig::start_timer()
{
    kill_timer();

    SetTimer(m_wnd, timer_id, 667, nullptr);
    m_timer_active = true;
}

void ItemDetailsConfig::kill_timer()
{
    if (m_timer_active) {
        KillTimer(m_wnd, timer_id);
        m_timer_active = false;
    }
}

void ItemDetailsConfig::run_modeless(HWND wnd, ItemDetails* p_this) &&
{
    m_modal = false;
    m_this = p_this;
    modeless_dialog_box(
        IDD_ITEM_DETAILS_OPTIONS, dark_mode_config, wnd, [config{std::move(*this)}](auto&&... args) mutable {
            return config.on_message(std::forward<decltype(args)>(args)...);
        });
}

bool ItemDetailsConfig::run_modal(HWND wnd)
{
    m_modal = true;
    const auto dialog_result = modal_dialog_box(IDD_ITEM_DETAILS_OPTIONS, dark_mode_config, wnd,
        [this](auto&&... args) { return on_message(std::forward<decltype(args)>(args)...); });
    return dialog_result > 0;
}

ItemDetailsConfig::ItemDetailsConfig(const char* p_text, uint32_t edge_style, uint32_t halign, VerticalAlignment valign,
    const uih::IntegerAndDpi<int>& left_padding, const uih::IntegerAndDpi<int>& top_padding,
    const uih::IntegerAndDpi<int>& right_padding, const uih::IntegerAndDpi<int>& bottom_padding)
    : m_script(p_text)
    , m_edge_style(edge_style)
    , m_horizontal_alignment(halign)
    , m_vertical_alignment(valign)
    , m_left_padding(left_padding)
    , m_top_padding(top_padding)
    , m_right_padding(right_padding)
    , m_bottom_padding(bottom_padding)
{
}

} // namespace cui::panels::item_details
