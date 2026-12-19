#include "pch.h"

#include "columns_speed_test.h"
#include "ng_playlist/ng_playlist.h"
#include "config.h"
#include "format_code_generator.h"
#include "help.h"
#include "urls.h"

extern const char* default_global_style_script;

namespace cui::prefs {

namespace {

class TabStyle : public PreferencesTab {
public:
    HWND create(HWND wnd) override
    {
        return m_helper.create(wnd, IDD_PREFS_PVIEW_STYLE,
            [this](auto&&... args) { return handle_message(std::forward<decltype(args)>(args)...); });
    }
    const char* get_name() override { return "Style"; }
    bool get_help_url(pfc::string_base& p_out) override
    {
        p_out = mmh::to_utf8(urls::style_script_help).c_str();
        return true;
    }

private:
    INT_PTR handle_message(HWND wnd, UINT msg, WPARAM wp, LPARAM lp)
    {
        switch (msg) {
        case WM_INITDIALOG:
            m_wnd = wnd;
            colour_code_gen(wnd, IDC_COLOUR, false, true);

            SendDlgItemMessage(wnd, IDC_STRING, EM_LIMITTEXT, 0, 0);
            uSendDlgItemMessageText(wnd, IDC_STRING, WM_SETTEXT, 0, cfg_style_script);
            uih::enhance_edit_control(wnd, IDC_STRING);
            g_editor_font_notify.set(GetDlgItem(wnd, IDC_STRING));
            break;
        case WM_DESTROY:
            g_editor_font_notify.release();
            save_script();
            panels::playlist_view::PlaylistView::s_update_all_items();
            break;
        case WM_NCDESTROY:
            m_wnd = nullptr;
            break;
        case WM_COMMAND:
            switch (wp) {
            case IDC_TOOLS: {
                RECT rc{};
                GetWindowRect(reinterpret_cast<HWND>(lp), &rc);

                uih::Menu menu;
                uih::MenuCommandCollector collector;

                menu.append_command(collector.add([parent_wnd{GetAncestor(wnd, GA_ROOT)}] {
                    utils::open_format_code_generator(parent_wnd, panels::playlist_view::items_font_id);
                }),
                    L"Format code generator");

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
                menu.append_command(collector.add([wnd] {
                    cfg_style_script = default_global_style_script;

                    uSendDlgItemMessageText(wnd, IDC_STRING, WM_SETTEXT, 0, cfg_style_script);

                    panels::playlist_view::PlaylistView::s_update_all_items();
                }),
                    L"Reset style script");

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
                    collector.add([wnd] { help::open_style_script_help(GetParent(wnd)); }), L"Style script help");
                menu.append_command(
                    collector.add([] { standard_commands::main_titleformat_help(); }), L"Title formatting help");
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

    void save_script() const { cfg_style_script = uGetDlgItemText(m_wnd, IDC_STRING); }

    HWND m_wnd{};
    PreferencesTabHelper m_helper{{IDC_TITLE1}};
};

TabStyle g_tab_style;

} // namespace

PreferencesTab* g_get_tab_style()
{
    return &g_tab_style;
}

} // namespace cui::prefs
