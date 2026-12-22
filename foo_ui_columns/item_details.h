#pragma once

#include "pch.h"
#include "context_tracker.h"
#include "file_info_reader.h"
#include "item_details_text.h"
#include "window_resize_helper.h"

namespace cui::panels::item_details {

extern const GUID g_guid_item_details;
extern const GUID g_guid_item_details_tracking_mode;
extern const GUID g_guid_item_details_script;
extern const GUID g_guid_item_details_font_client;
extern const GUID g_guid_item_details_colour_client;
extern const GUID g_guid_item_details_hscroll;
extern const GUID g_guid_item_details_horizontal_alignment;
extern const GUID g_guid_item_details_vertical_alignment;
extern const GUID g_guid_item_details_word_wrapping;
extern const GUID g_guid_item_details_edge_style;

extern cfg_uint cfg_item_details_tracking_mode;
extern cfg_uint cfg_item_details_edge_style;
extern cfg_bool cfg_item_details_hscroll;
extern cfg_uint cfg_item_details_horizontal_alignment;
extern cfg_uint cfg_item_details_vertical_alignment;
extern cfg_bool cfg_item_details_word_wrapping;

class PlaylistItemModifiedCallback : public playlist_callback_single_impl_base {
public:
    PlaylistItemModifiedCallback(std::function<void(const bit_array& p_mask)> callback)
        : playlist_callback_single_impl_base(flag_on_items_modified | flag_on_items_modified_fromplayback)
        , m_callback(callback)
    {
    }

protected:
    void on_items_modified(const bit_array& p_mask) override { m_callback(p_mask); }

    void on_items_modified_fromplayback(const bit_array& p_mask, play_control::t_display_level p_level) override
    {
        m_callback(p_mask);
    }

private:
    std::function<void(const bit_array& p_mask)> m_callback;
};

class ItemDetails
    : public uie::container_uie_window_v3
    , public play_callback
    , public metadb_io_callback_dynamic {
    inline static std::unique_ptr<uie::container_window_v3> s_message_window;

    uie::container_window_v3_config get_window_config() override;

public:
    class MenuNodeTrackMode : public ui_extension::menu_node_command_t {
        service_ptr_t<ItemDetails> p_this;
        utils::TrackingMode m_tracking_mode;

    public:
        bool get_display_data(pfc::string_base& p_out, unsigned& p_displayflags) const override;
        bool get_description(pfc::string_base& p_out) const override;
        void execute() override;
        MenuNodeTrackMode(ItemDetails* p_wnd, utils::TrackingMode p_value);
    };

    class MenuNodeSourcePopup : public ui_extension::menu_node_popup_t {
        pfc::list_t<ui_extension::menu_node_ptr> m_items;

    public:
        bool get_display_data(pfc::string_base& p_out, unsigned& p_displayflags) const override;
        size_t get_children_count() const override;
        void get_child(size_t p_index, uie::menu_node_ptr& p_out) const override;
        explicit MenuNodeSourcePopup(ItemDetails* p_wnd);
    };

    class MenuNodeAlignment : public ui_extension::menu_node_command_t {
        service_ptr_t<ItemDetails> p_this;
        uint32_t m_type;

    public:
        static const char* get_name(uint32_t source);
        bool get_display_data(pfc::string_base& p_out, unsigned& p_displayflags) const override;
        bool get_description(pfc::string_base& p_out) const override;
        void execute() override;
        MenuNodeAlignment(ItemDetails* p_wnd, uint32_t p_value);
    };

    class MenuNodeAlignmentPopup : public ui_extension::menu_node_popup_t {
        pfc::list_t<ui_extension::menu_node_ptr> m_items;

    public:
        bool get_display_data(pfc::string_base& p_out, unsigned& p_displayflags) const override;
        size_t get_children_count() const override;
        void get_child(size_t p_index, uie::menu_node_ptr& p_out) const override;
        explicit MenuNodeAlignmentPopup(ItemDetails* p_wnd);
    };

    class MenuNodeOptions : public ui_extension::menu_node_command_t {
        service_ptr_t<ItemDetails> p_this;

    public:
        bool get_display_data(pfc::string_base& p_out, unsigned& p_displayflags) const override;
        bool get_description(pfc::string_base& p_out) const override;
        void execute() override;
        explicit MenuNodeOptions(ItemDetails* p_wnd);
    };
    class MenuNodeHorizontalScrolling : public ui_extension::menu_node_command_t {
        service_ptr_t<ItemDetails> p_this;

    public:
        bool get_display_data(pfc::string_base& p_out, unsigned& p_displayflags) const override;
        bool get_description(pfc::string_base& p_out) const override;
        void execute() override;
        explicit MenuNodeHorizontalScrolling(ItemDetails* p_wnd);
    };

    class MenuNodeWordWrap : public ui_extension::menu_node_command_t {
        service_ptr_t<ItemDetails> p_this;

    public:
        bool get_display_data(pfc::string_base& p_out, unsigned& p_displayflags) const override;
        bool get_description(pfc::string_base& p_out) const override;
        void execute() override;
        explicit MenuNodeWordWrap(ItemDetails* p_wnd);
    };

    // UIE funcs
    const GUID& get_extension_guid() const override;
    void get_name(pfc::string_base& out) const override;
    void get_category(pfc::string_base& out) const override;
    unsigned get_type() const override;

    enum {
        stream_version_current = 3
    };
    void set_config(stream_reader* p_reader, size_t p_size, abort_callback& p_abort) override;
    void get_config(stream_writer* p_writer, abort_callback& p_abort) const override;
    bool have_config_popup() const override;
    bool show_config_popup(HWND wnd_parent) override;

    void get_menu_items(ui_extension::menu_hook_t& p_hook) override;

    // PC
    void on_playback_starting(play_control::t_track_command p_command, bool p_paused) override {}
    void on_playback_new_track(metadb_handle_ptr p_track) noexcept override {}
    void on_playback_stop(play_control::t_stop_reason p_reason) noexcept override {}
    void on_playback_seek(double p_time) noexcept override;
    void on_playback_pause(bool p_state) noexcept override;
    void on_playback_edited(metadb_handle_ptr p_track) noexcept override;
    void on_playback_dynamic_info(const file_info& p_info) noexcept override;
    void on_playback_dynamic_info_track(const file_info& p_info) noexcept override;
    void on_playback_time(double p_time) noexcept override;
    void on_volume_change(float p_new_val) override {}

    // ML
    void on_changed_sorted(metadb_handle_list_cref p_items_sorted, bool p_fromhook) noexcept override;

    static void s_on_app_activate(bool b_activated);
    static void s_on_font_change();
    static void s_on_dark_mode_status_change();
    static void s_on_colours_change();

    enum class PaddingSide {
        Left,
        Top,
        Right,
        Bottom,
    };

    void set_horizontal_alignment(uint32_t horizontal_alignment);
    void set_vertical_alignment(VerticalAlignment vertical_alignment);
    void set_padding(PaddingSide side, const uih::IntegerAndDpi<int>& padding);

    void set_edge_style(uint32_t edge_style);

    void on_edge_style_change();

    void set_script(const char* p_script);

    void set_config_wnd(HWND wnd);

    ItemDetails();

private:
    static void s_create_message_window();
    static void s_destroy_message_window();

    LRESULT on_message(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) override;

    void on_app_activate(bool b_activated);

    void refresh_contents(bool reset_vertical_scroll_position = false, bool reset_horizontal_scroll_position = false,
        bool force_update = false);
    void request_full_file_info();
    void on_full_file_info_request_completion(std::shared_ptr<helpers::FullFileInfoRequest> request);
    void release_aborted_full_file_info_requests();
    void release_all_full_file_info_requests();

    void update_display_info();
    void reset_display_info();
    void on_layout_options_changed(
        bool reset_vertical_scroll_position = false, bool reset_horizontal_scroll_position = false);
    void on_tracking_mode_change();

    void absolute_scroll(
        uih::ScrollAxis axis, int new_position, bool suppress_smooth_scroll = false, bool quick_animation = false);
    void delta_scroll(uih::ScrollAxis axis, int delta, bool suppress_smooth_scroll = false);
    void internal_scroll(uih::ScrollAxis axis, int position, bool is_delta);

    void set_window_theme() const;
    void invalidate_all() const;
    void update_now();
    D2D1_SIZE_U get_required_d2d_render_target_size() const;
    void create_d2d_render_target();
    void reset_d2d_device_resources();
    void register_occlusion_event();
    void deregister_occlusion_event();
    bool check_occlusion_status(bool allow_deregister_event = false);

    void update_scrollbar(uih::ScrollAxis axis, bool reset_position);
    void update_scrollbars(bool reset_vertical_position, bool reset_horizontal_position);

    void on_size();
    void on_size(int cx, int cy);

    void recreate_text_format();
    void create_text_layout();
    void on_font_change();
    void on_colours_change();
    void on_dark_mode_status_change();

    inline static std::vector<ItemDetails*> s_windows;

    bool m_initialised{};
    int m_last_cx{};
    int m_last_cy{};
    std::optional<utils::ContextTracker> m_context_tracker;
    std::optional<PlaylistItemModifiedCallback> m_playlist_item_modified_callback;
    playback_control::ptr m_playback_control;
    playlist_manager_v4::ptr m_playlist_manager;
    std::shared_ptr<file_info_impl> m_full_file_info;
    std::shared_ptr<helpers::FullFileInfoRequest> m_full_file_info_request;
    std::vector<std::shared_ptr<helpers::FullFileInfoRequest>> m_aborting_full_file_info_requests;
    bool m_full_file_info_requested{};
    utils::TrackingMode m_tracking_mode;

    uih::direct_write::Context::Ptr m_direct_write_context;
    std::optional<uih::direct_write::TextFormat> m_text_format;
    std::optional<uih::direct_write::TextLayout> m_text_layout;
    wil::com_ptr<IDXGIFactory2> m_dxgi_factory;
    uih::d2d::MainThreadD2D1Factory m_d2d_factory;
    wil::com_ptr<ID2D1HwndRenderTarget> m_d2d_render_target;
    wil::com_ptr<ID2D1SolidColorBrush> m_d2d_text_brush;
    std::unordered_map<COLORREF, wil::com_ptr<ID2D1SolidColorBrush>> m_d2d_brush_cache;
    mmh::EventToken::Ptr m_use_hardware_acceleration_change_token;
    bool m_is_occlusion_status_timer_active{};
    std::optional<DWORD> m_occlusion_status_event_cookie;
    wil::unique_hpowernotify m_power_notify_handle;

    std::optional<RECT> m_text_rect{};

    pfc::string8 m_script;
    std::wstring m_formatted_text;
    titleformat_object::ptr m_to;

    uint32_t m_horizontal_alignment{};
    VerticalAlignment m_vertical_alignment{};
    uih::IntegerAndDpi<int> m_left_padding{3};
    uih::IntegerAndDpi<int> m_top_padding{};
    uih::IntegerAndDpi<int> m_right_padding{3};
    uih::IntegerAndDpi<int> m_bottom_padding{};
    uint32_t m_edge_style{};
    bool m_hscroll{};
    bool m_word_wrapping{};
    bool m_is_updating_scroll_bars{};
    int m_vertical_scroll_position{};
    int m_horizontal_scroll_position{};
    std::optional<uih::SmoothScrollHelper> m_smooth_scroll_helper{};
    std::optional<uih::AutoscrollHelper> m_autoscroll_helper{};

    HWND m_wnd_config{};
};

class ItemDetailsConfig {
public:
    pfc::string8 m_script;
    uint32_t m_edge_style{};
    uint32_t m_horizontal_alignment{};
    VerticalAlignment m_vertical_alignment{};
    uih::IntegerAndDpi<int> m_left_padding{};
    uih::IntegerAndDpi<int> m_top_padding{};
    uih::IntegerAndDpi<int> m_right_padding{};
    uih::IntegerAndDpi<int> m_bottom_padding{};
    LOGFONT m_code_generator_selected_font{};
    bool m_modal{};
    bool m_timer_active{};
    bool m_initialised{};
    service_ptr_t<ItemDetails> m_this;
    HWND m_wnd{};

    enum {
        timer_id = 100
    };

    ItemDetailsConfig(const char* p_text, uint32_t edge_style, uint32_t halign, VerticalAlignment valign,
        const uih::IntegerAndDpi<int>& left_padding, const uih::IntegerAndDpi<int>& top_padding,
        const uih::IntegerAndDpi<int>& right_padding, const uih::IntegerAndDpi<int>& bottom_padding);

    ItemDetailsConfig(const ItemDetailsConfig&) = default;
    ItemDetailsConfig(ItemDetailsConfig&&) = default;

    bool run_modal(HWND wnd);
    void run_modeless(HWND wnd, ItemDetails* p_this) &&;

private:
    static auto s_lower_padding_limit() { return -256_spx; }
    static auto s_upper_padding_limit() { return 25'000; }

    void kill_timer();
    void start_timer();
    void on_timer();

    INT_PTR CALLBACK on_message(HWND wnd, UINT msg, WPARAM wp, LPARAM lp);
    void initialise_edit_and_spin(int edit_id, int spin_id, uih::IntegerAndDpi<int>& value) const;

    std::optional<utils::WindowResizeHelper> m_resize_helper{};
};

} // namespace cui::panels::item_details
