#include "pch.h"

#include "columns_speed_test.h"
#include "ng_playlist/ng_playlist.h"
#include "config.h"
#include "format_code_generator.h"
#include "help.h"
#include "urls.h"

namespace cui::prefs {

namespace {

class TabTrackValues : public PreferencesTab {
public:
    BOOL ConfigProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp)
    {
        switch (msg) {
        case WM_INITDIALOG:
            m_wnd = wnd;

            colour_code_gen(wnd, IDC_COLOUR, false, true);

            SendDlgItemMessage(wnd, IDC_STRING, EM_LIMITTEXT, 0, 0);

            SendDlgItemMessage(wnd, IDC_USE_TRACK_VALUES, BM_SETCHECK, cfg_use_track_values, 0);
            SendDlgItemMessage(wnd, IDC_USE_TRACK_VALUES_SORTING, BM_SETCHECK, cfg_use_track_values_for_sorting, 0);
            uSendDlgItemMessageText(wnd, IDC_STRING, WM_SETTEXT, 0, cfg_track_values_script);

            uih::enhance_edit_control(wnd, IDC_STRING);
            g_editor_font_notify.set(GetDlgItem(wnd, IDC_STRING));

            enable_or_disable_script_field();
            break;
        case WM_DESTROY:
            g_editor_font_notify.release();
            save_script();
            panels::playlist_view::PlaylistView::s_update_all_items();
            break;
        case WM_NCDESTROY:
            wnd = nullptr;
            break;
        case WM_COMMAND:
            switch (wp) {
            case IDC_USE_TRACK_VALUES:
                cfg_use_track_values = Button_GetCheck(reinterpret_cast<HWND>(lp)) == BST_CHECKED;
                enable_or_disable_script_field();
                break;
            case IDC_USE_TRACK_VALUES_SORTING:
                cfg_use_track_values_for_sorting = Button_GetCheck(reinterpret_cast<HWND>(lp)) == BST_CHECKED;
                enable_or_disable_script_field();
                break;
            case IDC_TOOLS: {
                RECT rc{};
                GetWindowRect(reinterpret_cast<HWND>(lp), &rc);

                uih::Menu menu;
                uih::MenuCommandCollector collector;

                menu.append_command(collector.add([parent_wnd{GetAncestor(wnd, GA_ROOT)}] {
                    utils::open_format_code_generator(parent_wnd, panels::playlist_view::items_font_id);
                }),
                    L"Format code generator");

                menu.append_separator();
                menu.append_command(collector.add([wnd] { speed_test(wnd); }), L"Speed test");

                menu.append_separator();
                menu.append_command(collector.add([wnd] {
                    if (auto font_description = fonts::select_font(GetParent(wnd), cfg_editor_font->log_font)) {
                        cfg_editor_font = *font_description;
                        g_editor_font_notify.on_change();
                    };
                }),
                    L"Change editor font");
                menu.append_separator();

                menu_helpers::win32_auto_mnemonics(menu.get());

                collector.execute(menu.run(wnd, {rc.left, rc.bottom}));
                break;
            }
            case IDC_TFHELP: {
                RECT rc{};
                GetWindowRect(reinterpret_cast<HWND>(lp), &rc);

                uih::Menu menu;
                uih::MenuCommandCollector collector;

                menu.append_command(
                    collector.add([] { standard_commands::main_titleformat_help(); }), L"Title formatting help");
                menu.append_command(
                    collector.add([wnd] { help::open_style_script_help(GetParent(wnd)); }), L"Style script help");
                menu.append_command(
                    collector.add([wnd] { help::open_track_values_help(GetParent(wnd)); }), L"Track values help");

                menu.append_separator();
                menu.append_command(
                    collector.add([wnd] { help::open_text_styling_help(GetParent(wnd)); }), L"Text styling help");

                menu_helpers::win32_auto_mnemonics(menu.get());

                collector.execute(menu.run(wnd, {rc.left, rc.bottom}));
                break;
            }
            case IDC_APPLY:
                save_script();
                panels::playlist_view::PlaylistView::s_update_all_items();
                break;
            case IDC_PICK_COLOUR:
                colour_code_gen(wnd, IDC_COLOUR, false, false);
                break;
            }
        }
        return 0;
    }
    HWND create(HWND wnd) override
    {
        return m_helper.create(wnd, IDD_PREFS_PVIEW_TRACK_VALUES,
            [this](auto&&... args) { return ConfigProc(std::forward<decltype(args)>(args)...); });
    }
    const char* get_name() override { return "Track values"; }
    bool get_help_url(pfc::string_base& p_out) override
    {
        p_out = mmh::to_utf8(urls::track_values_help).c_str();
        return true;
    }

private:
    void enable_or_disable_script_field() const
    {
        EnableWindow(GetDlgItem(m_wnd, IDC_STRING), cfg_use_track_values || cfg_use_track_values_for_sorting);
    }

    void save_script() const { cfg_track_values_script = uGetDlgItemText(m_wnd, IDC_STRING); }

    HWND m_wnd{};
    PreferencesTabHelper m_helper{{IDC_TITLE1}};
};

TabTrackValues g_tab_track_values;

} // namespace

PreferencesTab* g_get_tab_track_values()
{
    return &g_tab_track_values;
}

} // namespace cui::prefs
