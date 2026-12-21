#pragma once

#include "core_dark_list_view.h"
#include "list_view_drop_target.h"
#include "ng_playlist/column_editor.h"

namespace cui::prefs {

enum class ColumnListColumn : uint32_t {
    Name,
    Index,
    Shown,
    DisplayScript,
};

class TabColumns : public PreferencesTab {
public:
    static TabColumns& get_instance()
    {
        static TabColumns instance;
        return instance;
    }

    HWND create(HWND wnd) override
    {
        return m_helper.create(wnd, IDD_PREFS_COLUMNS,
            [this](auto&&... args) { return on_message(std::forward<decltype(args)>(args)...); });
    }

    const char* get_name() override { return "Columns"; }

    HWND get_wnd() const { return m_helper.get_wnd(); }

private:
    class ColumnsListView : public helpers::CoreDarkListView {
        friend class TabColumns;

    public:
        explicit ColumnsListView(TabColumns* tab) : m_tab(*tab) {}

    private:
        void notify_on_destroy() override { RevokeDragDrop(get_wnd()); }

        bool do_drag_drop(WPARAM wp) override;

        void move_selection(int delta) override;

        bool notify_on_contextmenu(const POINT& pt, bool from_keyboard) override
        {
            return m_tab.on_column_list_contextmenu(pt, from_keyboard);
        }

        void execute_default_action(size_t index, size_t column, bool b_keyboard, bool b_ctrl) override
        {
            panels::playlist_view::show_column_editor(m_tab.get_wnd(), g_columns[index]);
        }

        bool notify_before_create_inline_edit(
            const pfc::list_base_const_t<size_t>& indices, size_t column, bool b_source_mouse) override
        {
            return column == 0 && indices.size() == 1;
        }

        bool notify_create_inline_edit(const pfc::list_base_const_t<size_t>& indices, size_t column,
            pfc::string_base& p_text, size_t& p_flags, wil::com_ptr<IUnknown>& autocomplete_entries) override;

        void notify_save_inline_edit(const char* value) override;

        void notify_on_column_size_change(size_t index, int new_width) override;

        void notify_exit_inline_edit() override { m_inline_edit_column.reset(); }

        TabColumns& m_tab;
        PlaylistViewColumn::ptr m_inline_edit_column;
    };

    TabColumns() = default;

    INT_PTR on_message(HWND wnd, UINT msg, WPARAM wp, LPARAM lp);

    void repopulate_column_list(bool is_initial = false);

    std::optional<size_t> get_selected_item_index() const
    {
        return fbh::as_optional(m_columns_list_view.get_selected_item_single());
    }

    pfc::bit_array_bittable get_selection_mask() const;

    void create_columns_list_view();
    void add_column_subscriptions(const PlaylistViewColumn::ptr& column);
    void add_column_list_subscriptions();
    void update_item_text(size_t index, ColumnListColumn list_column, const PlaylistViewColumn::ptr& playlist_column);
    void enable_or_disable_edit_button() const;

    bool on_column_list_contextmenu(const POINT& pt, bool from_keyboard);
    void on_column_list_reorder(size_t old_index, size_t new_index);
    bool can_move_selection_by_offset(int offset) const;
    void move_selection_by_offset(int offset);
    void move_selection_to_index(const pfc::bit_array& mask, size_t insert_mark);
    void add_column();
    void duplicate_column(const PlaylistViewColumn::ptr& column);
    void delete_selection();

    HWND m_wnd{};
    PreferencesTabHelper m_helper{{IDC_TITLE1}};
    ColumnsListView m_columns_list_view{this};
    std::vector<mmh::EventToken::Ptr> m_column_list_callback_tokens;
    std::unordered_map<PlaylistViewColumn::ptr, utils::Subscriptions> m_subscription_map;
};

} // namespace cui::prefs
