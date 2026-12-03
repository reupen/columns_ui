#pragma once

#include "colour_manager_data.h"
#include "columns_v2.h"
#include "config_host.h"
#include "font_utils.h"

namespace columns {

const GUID& config_get_playlist_view_guid();
const GUID& config_get_main_guid();

} // namespace columns

namespace fonts {

extern const GUID playlist_switcher;
extern const GUID playlist_tabs;
extern const GUID splitter_tabs;
extern const GUID status_bar;
extern const GUID columns_playlist_items;
extern const GUID ng_playlist_items;
extern const GUID filter_items;
extern const GUID columns_playlist_header;
extern const GUID ng_playlist_header;
extern const GUID filter_header;

} // namespace fonts

void refresh_appearance_prefs();
void colour_code_gen(HWND parent, UINT edit, bool markers, bool init);
bool colour_picker(HWND wnd, COLORREF& out, COLORREF custom);
void preview_to_console(const char* spec, bool extra);

extern cui::fonts::ConfigFontDescription cfg_editor_font;

class EditorFontNotify {
public:
    void on_change()
    {
        remove_font();
        apply_font();
    }

    void set(HWND new_wnd)
    {
        remove_font();
        m_wnd = new_wnd;
        apply_font();
    }

    void release()
    {
        m_wnd = nullptr;
        remove_font();
    }

    EditorFontNotify() = default;
    EditorFontNotify(HWND wnd) { set(wnd); }

    EditorFontNotify(EditorFontNotify&& other) = default;
    EditorFontNotify& operator=(EditorFontNotify&& other) = default;

    EditorFontNotify(const EditorFontNotify&) = delete;
    EditorFontNotify& operator=(const EditorFontNotify&) = delete;

private:
    void apply_font()
    {
        if (m_wnd) {
            m_font.reset(CreateFontIndirect(&cfg_editor_font->log_font));
            SetWindowFont(m_wnd, m_font.get(), TRUE);
        }
    }
    void remove_font()
    {
        if (m_font && m_wnd)
            SetWindowFont(m_wnd, nullptr, FALSE);

        m_font.reset();
    }

    wil::unique_hfont m_font;
    HWND m_wnd{};
};

void speedtest(ColumnListCRef columns, bool b_global);

extern EditorFontNotify g_editor_font_notify;
extern const GUID g_guid_columns_ui_preferences_page;

void on_global_colours_change();

cui::colours::ColourScheme g_get_global_colour_scheme(bool is_dark = cui::colours::is_dark_mode_active());
void g_set_global_colour_scheme(cui::colours::ColourScheme p_mode, bool is_dark = cui::colours::is_dark_mode_active());

namespace cui::prefs {

PreferencesTab* g_get_tab_artwork();
PreferencesTab* g_get_tab_display2();
PreferencesTab* g_get_tab_global();
PreferencesTab* g_get_tab_playlist_dd();
PreferencesTab* g_get_tab_playlist_switcher();
PreferencesTab* g_get_tab_playlist_tabs();
PreferencesTab* g_get_tab_pview_artwork();
PreferencesTab* g_get_tab_playlist_view_search();
PreferencesTab* g_get_tab_status_bar();
PreferencesTab* g_get_tab_status_pane();
PreferencesTab* g_get_tab_system_tray();

extern cfg_uint g_last_colour;
extern service_factory_single_t<PreferencesTabsHost> page_main;
extern service_factory_single_t<PreferencesTabsHost> page_playlist_view;
extern service_factory_single_t<PreferencesTabsHost> page_playlist_switcher;
extern service_factory_single_t<PreferencesTabsHost> page_filters;

} // namespace cui::prefs
