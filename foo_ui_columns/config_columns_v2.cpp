#include "pch.h"
#include "ng_playlist/ng_playlist.h"
#include "config_columns_v2.h"

#include "dark_mode_dialog.h"
#include "permutation_utils.h"
#include "ng_playlist/column_editor.h"
#include "ng_playlist/column_width_editor.h"

namespace cui::prefs {

namespace {

class SavedColumnWidths : public cfg_var {
public:
    SavedColumnWidths(const GUID& id) : cfg_var(id) {}

    int get(ColumnListColumn column) const { return m_column_widths.at(column).get_scaled_value(); }

    void set(ColumnListColumn column, int width) { m_column_widths.at(column) = width; }

    void set_data_raw(stream_reader* p_stream, t_size p_sizehint, abort_callback& p_abort) override
    {
        if (p_sizehint == 0)
            return;

        for (const auto column_id : column_ids) {
            auto& width = m_column_widths.at(column_id);
            p_stream->read_lendian_t(width.value, p_abort);
            p_stream->read_lendian_t(width.dpi, p_abort);
        }
    }

    void get_data_raw(stream_writer* p_stream, abort_callback& p_abort) override
    {
        for (const auto column : column_ids) {
            const auto& width = m_column_widths.at(column);
            p_stream->write_lendian_t(width.value, p_abort);
            p_stream->write_lendian_t(width.dpi, p_abort);
        }
    }

private:
    static constexpr std::array column_ids{
        ColumnListColumn::Name, ColumnListColumn::Index, ColumnListColumn::Shown, ColumnListColumn::DisplayScript};

    std::unordered_map<ColumnListColumn, uih::IntegerAndDpi<int>> m_column_widths{
        {ColumnListColumn::Name, 105},
        {ColumnListColumn::Index, 60},
        {ColumnListColumn::Shown, 50},
        {ColumnListColumn::DisplayScript, 200},
    };
};

SavedColumnWidths saved_column_widths({0x89c2d701, 0x5ba0, 0x4212, {0x92, 0x64, 0x9d, 0x5b, 0xc7, 0x92, 0x52, 0x03}});

uih::ListView::InsertItem make_insert_item(const PlaylistViewColumn::ptr& column, size_t index)
{
    return uih::ListView::InsertItem{{column->def.name.get().c_str(), std::format("{}", index + 1).c_str(),
                                         column->def.is_shown ? "Yes" : "No", column->def.display_script.get().c_str()},
        {}};
}

} // namespace

void TabColumns::repopulate_column_list(bool is_initial)
{
    m_subscription_map.clear();
    m_columns_list_view.remove_all_items();

    std::vector<uih::ListView::InsertItem> insert_items;
    insert_items.reserve(g_columns.size());

    std::ranges::transform(
        std::views::enumerate(g_columns.entries()), std::back_inserter(insert_items), [](const auto& index_and_column) {
            const auto& [index, column] = index_and_column;
            return make_insert_item(column, index);
        });

    m_columns_list_view.insert_items(0, insert_items.size(), insert_items.data());

    for (auto&& column : g_columns.entries())
        add_column_subscriptions(column);

    enable_or_disable_edit_button();
}

INT_PTR TabColumns::on_message(HWND wnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_INITDIALOG: {
        m_wnd = wnd;

        create_columns_list_view();
        repopulate_column_list(true);
        add_column_list_subscriptions();

        ShowWindow(m_columns_list_view.get_wnd(), SW_SHOWNORMAL);
        break;
    }
    case WM_DESTROY: {
        m_subscription_map.clear();
        m_column_list_callback_tokens.clear();
        m_columns_list_view.destroy();
        m_wnd = nullptr;
        break;
    }
    case WM_COMMAND:
        switch (wp) {
        case IDC_NEW:
            add_column();
            break;
        case IDC_EDIT:
            if (const auto index = get_selected_item_index())
                panels::playlist_view::show_column_editor(wnd, g_columns[*index]);
            break;
        case IDC_UP:
            move_selection_by_offset(-1);
            break;
        case IDC_DOWN:
            move_selection_by_offset(1);
            break;
        case IDC_DELETE:
            delete_selection();
            break;
        }
    }
    return 0;
}

bool TabColumns::ColumnsListView::do_drag_drop(WPARAM wp)
{
    DWORD drop_effect{DROPEFFECT_NONE};
    const auto data_object = utils::create_simple_list_view_data_object(get_wnd());
    LOG_IF_FAILED(uih::ole::do_drag_drop(get_wnd(), wp, data_object.get(), DROPEFFECT_MOVE, NULL, &drop_effect));
    return true;
}

void TabColumns::ColumnsListView::move_selection(int delta)
{
    m_tab.move_selection_by_offset(delta);
}

bool TabColumns::ColumnsListView::notify_create_inline_edit(const pfc::list_base_const_t<size_t>& indices,
    size_t column, pfc::string_base& p_text, size_t& p_flags, wil::com_ptr<IUnknown>& autocomplete_entries)
{
    size_t indices_count = indices.get_count();

    if (indices_count != 1 || indices[0] >= g_columns.size())
        return false;

    const auto edit_index = indices[0];
    m_inline_edit_column = g_columns[edit_index];
    p_text = m_inline_edit_column->def.name.get();
    return true;
}

void TabColumns::ColumnsListView::notify_save_inline_edit(const char* value)
{
    auto _ = wil::scope_exit([this] { m_inline_edit_column.reset(); });

    if (!m_inline_edit_column)
        return;

    m_inline_edit_column->def.name = value;
}

void TabColumns::ColumnsListView::notify_on_column_size_change(size_t index, int new_width)
{
    saved_column_widths.set(static_cast<ColumnListColumn>(index), new_width);
}

pfc::bit_array_bittable TabColumns::get_selection_mask() const
{
    pfc::bit_array_bittable mask(m_columns_list_view.get_item_count());
    m_columns_list_view.get_selection_state(mask);
    return mask;
}

void TabColumns::create_columns_list_view()
{
    LOGFONT font{};
    GetObject(GetWindowFont(m_wnd), sizeof(font), &font);
    m_columns_list_view.set_font_from_log_font(font);

    m_columns_list_view.set_selection_mode(uih::ListView::SelectionMode::Multiple);
    m_columns_list_view.set_show_tooltips(false);
    m_columns_list_view.set_columns({{"Name", saved_column_widths.get(ColumnListColumn::Name)},
        {"Position", saved_column_widths.get(ColumnListColumn::Index)},
        {"Shown", saved_column_widths.get(ColumnListColumn::Shown)},
        {"Display script", saved_column_widths.get(ColumnListColumn::DisplayScript)}});
    m_columns_list_view.set_selection_changed_callback(
        [this](const pfc::bit_array&, const pfc::bit_array&, uih::lv::notification_source_t) {
            enable_or_disable_edit_button();
        });

    m_columns_list_view.create(m_wnd, {7, 30, 313, 215}, true);

    wil::com_ptr drop_target(new utils::SimpleListViewDropTarget(&m_columns_list_view,
        [this](const pfc::bit_array& mask, size_t insert_mark) { move_selection_to_index(mask, insert_mark); }));

    RegisterDragDrop(m_columns_list_view.get_wnd(), drop_target.get());
}

void TabColumns::add_column_subscriptions(const PlaylistViewColumn::ptr& column)
{
    auto make_handler = [&](ColumnListColumn list_column) {
        return [this, list_column, column](auto&& value) {
            if (const auto index = fbh::as_optional(g_columns.entries().find_item(column))) {
                update_item_text(*index, list_column, column);
                m_columns_list_view.invalidate_cell(*index, WI_EnumValue(list_column));
            }
        };
    };

    m_subscription_map[column].subscribe(column->def.name, this, make_handler(ColumnListColumn::Name));
    m_subscription_map[column].subscribe(column->def.is_shown, this, make_handler(ColumnListColumn::Shown));
    m_subscription_map[column].subscribe(
        column->def.display_script, this, make_handler(ColumnListColumn::DisplayScript));
}

void TabColumns::add_column_list_subscriptions()
{
    m_column_list_callback_tokens.emplace_back(
        g_columns.add_column_added_callback(this, [this](auto&& index, auto&& column) {
            const auto insert_item = make_insert_item(column, index);
            m_columns_list_view.insert_items(index, 1, &insert_item);
            add_column_subscriptions(column);

            if (index + 1 >= g_columns.size())
                return;

            for (auto iter_index : std::views::iota(index + 1, m_columns_list_view.get_item_count()))
                update_item_text(iter_index, ColumnListColumn::Index, g_columns[iter_index]);

            m_columns_list_view.invalidate_column(WI_EnumValue(ColumnListColumn::Index));
        }));

    m_column_list_callback_tokens.emplace_back(g_columns.add_columns_removed_callback(
        this, [this](const pfc::bit_array& mask, const std::span<const PlaylistViewColumn::ptr>& removed_columns) {
            const auto item_count = m_columns_list_view.get_item_count();

            assert(mask.calc_count(true, 0, item_count) == removed_columns.size());

            const auto selected_count = m_columns_list_view.get_selection_count();

            m_columns_list_view.remove_items(mask);

            for (const auto& column : removed_columns)
                m_subscription_map.erase(column);

            enable_or_disable_edit_button();

            const auto new_item_count = m_columns_list_view.get_item_count();

            for (const auto index : std::views::iota(size_t{}, new_item_count))
                update_item_text(index, ColumnListColumn::Index, g_columns[index]);

            m_columns_list_view.invalidate_column(WI_EnumValue(ColumnListColumn::Index));

            if (new_item_count > 0 && selected_count > 0 && m_columns_list_view.get_selection_count() == 0) {
                const auto first_removed = mask.find_first(true, 0, item_count);

                m_columns_list_view.set_item_selected_single(
                    std::min(first_removed > 0 ? first_removed - 1 : 0, new_item_count - 1));
            }
        }));

    m_column_list_callback_tokens.emplace_back(
        g_columns.add_columns_reordered_callback(this, [this](const size_t* new_order) {
            assert(g_columns.size() == m_columns_list_view.get_item_count());

            const auto count = g_columns.size();
            const auto focused_before = m_columns_list_view.get_focus_item_optional();

            pfc::bit_array_bittable selected_before(count);
            m_columns_list_view.get_selection_state(selected_before);

            for (size_t index{}; index < count;) {
                if (new_order[index] == index) {
                    ++index;
                    continue;
                }

                const auto first = index;
                while (index < count && new_order[index] != index)
                    ++index;

                std::vector<uih::ListView::InsertItem> insert_items;
                insert_items.reserve(index - first);
                for (const auto item_index : std::views::iota(first, index))
                    insert_items.push_back(make_insert_item(g_columns[item_index], item_index));

                m_columns_list_view.replace_items(first, insert_items.size(), insert_items.data());
            }

            std::vector<size_t> new_positions(count);
            for (const auto index : std::views::iota(0uz, count))
                new_positions[new_order[index]] = index;

            pfc::bit_array_bittable selected_after(count);

            for (const auto index : std::views::iota(0uz, count)) {
                if (!selected_before[index])
                    continue;

                const auto new_index = new_positions[index];
                selected_after.set(new_index, true);
            }

            m_columns_list_view.set_selection_state(pfc::bit_array_true(), selected_after);

            if (focused_before && *focused_before < count) {
                const auto focused_after = new_positions[*focused_before];
                m_columns_list_view.set_focus_item(focused_after);
                m_columns_list_view.ensure_visible(focused_after);
            }
        }));

    m_column_list_callback_tokens.emplace_back(
        g_columns.add_all_columns_replaced_callback(this, [&]() { repopulate_column_list(); }));
}

void TabColumns::update_item_text(
    size_t index, ColumnListColumn list_column, const PlaylistViewColumn::ptr& playlist_column)
{
    auto item = m_columns_list_view.get_item(index);
    assert(item->m_subitems.size() == 4);

    std::string position;

    item->m_subitems[WI_EnumValue(list_column)] = [&] {
        switch (list_column) {
        default:
        case ColumnListColumn::Name:
            return playlist_column->def.name.get().c_str();
        case ColumnListColumn::Index:
            std::format_to(std::back_inserter(position), "{}", index + 1);
            return position.c_str();
        case ColumnListColumn::Shown:
            return playlist_column->def.is_shown ? "Yes" : "No";
        case ColumnListColumn::DisplayScript:
            return playlist_column->def.display_script.get().c_str();
        }
    }();
}

void TabColumns::enable_or_disable_edit_button() const
{
    EnableWindow(GetDlgItem(m_wnd, IDC_EDIT), m_columns_list_view.get_selection_count() == 1);
}

bool TabColumns::on_column_list_contextmenu(const POINT& pt, bool from_keyboard)
{
    const auto selection_count = m_columns_list_view.get_selection_count();
    const auto initial_item_index = get_selected_item_index();
    const auto column = initial_item_index ? g_columns[*initial_item_index] : PlaylistViewColumn::ptr{};

    uih::Menu menu;
    uih::MenuCommandCollector collector;

    if (initial_item_index) {
        menu.append_command(collector.add([this, column] { panels::playlist_view::show_column_editor(m_wnd, column); }),
            L"Edit", {.is_default = true});

        menu.append_command(
            collector.add([this, column] { panels::playlist_view::show_column_width_editor(m_wnd, column); }),
            L"Set width");
    }

    if (selection_count > 0) {
        auto selected_columns = std::views::iota(0uz, g_columns.size())
            | std::views::filter([&](auto index) { return m_columns_list_view.get_item_selected(index); })
            | std::views::transform([&](auto index) { return g_columns[index]; }) | std::ranges::to<std::vector>();

        const auto any_pinned
            = std::ranges::any_of(selected_columns, [](const auto& column) { return column->def.is_pinned.get(); });
        const auto any_unpinned
            = std::ranges::any_of(selected_columns, [](const auto& column) { return !column->def.is_pinned.get(); });

        if (any_unpinned)
            menu.append_command(collector.add([selected_columns] {
                for (const auto& column : selected_columns)
                    column->def.is_pinned = true;
            }),
                L"Pin to header menu");

        if (any_pinned)
            menu.append_command(collector.add([selected_columns{std::move(selected_columns)}] {
                for (const auto& column : selected_columns)
                    column->def.is_pinned = false;
            }),
                L"Unpin from header menu");

        if (column) {
            menu.append_command(collector.add([this, index = *initial_item_index] {
                m_columns_list_view.activate_inline_editing(index, 0);
            }),
                L"Rename");

            menu.append_command(collector.add([this, column] { duplicate_column(column); }), L"Duplicate…");
        }

        menu.append_separator();

        if (can_move_selection_by_offset(-1))
            menu.append_command(collector.add([this] { move_selection_by_offset(-1); }), L"Move up");

        if (can_move_selection_by_offset(1))
            menu.append_command(collector.add([this] { move_selection_by_offset(1); }), L"Move down");

        menu.append_command(collector.add([this] { delete_selection(); }), L"Delete");

        menu.append_separator();
    }

    menu.append_command(collector.add([this] { add_column(); }), L"New…");

    menu_helpers::win32_auto_mnemonics(menu.get());

    collector.execute(menu.run(m_columns_list_view.get_wnd(), pt));

    return true;
}

void TabColumns::on_column_list_reorder(size_t old_index, size_t new_index)
{
    if (old_index == new_index)
        return;

    auto permutation = utils::create_shift_item_permutation(old_index, new_index, m_columns_list_view.get_item_count());
    g_columns.reorder(permutation.data());
}

bool TabColumns::can_move_selection_by_offset(int offset) const
{
    const auto count = m_columns_list_view.get_item_count();

    if (count == 0)
        return false;

    const auto mask = get_selection_mask();

    std::vector<size_t> permutation(count);
    pfc::create_move_items_permutation(permutation.data(), count, mask, offset);

    return !std::ranges::equal(permutation, std::views::iota(0uz, count));
}

void TabColumns::move_selection_by_offset(int offset)
{
    const auto count = m_columns_list_view.get_item_count();

    if (count == 0)
        return;

    const auto mask = get_selection_mask();

    std::vector<size_t> permutation(count);
    pfc::create_move_items_permutation(permutation.data(), count, mask, offset);

    if (std::ranges::equal(permutation, std::views::iota(0uz, count)))
        return;

    g_columns.reorder(permutation.data());
}

void TabColumns::move_selection_to_index(const pfc::bit_array& mask, size_t insert_mark)
{
    const auto count = m_columns_list_view.get_item_count();

    std::vector<size_t> permutation(count);

    if (!pfc::create_drop_permutation(permutation.data(), count, mask, insert_mark))
        return;

    g_columns.reorder(permutation.data());
}

void TabColumns::add_column()
{
    const PlaylistViewColumn::ptr column = std::make_shared<PlaylistViewColumn>();
    column->def.name = "New column";

    size_t insert_index = g_columns.size();

    for (const auto index : std::views::iota(0uz, m_columns_list_view.get_item_count()) | std::views::reverse) {
        if (m_columns_list_view.get_item_selected(index)) {
            insert_index = index + 1;
            break;
        }
    }

    const size_t new_index = g_columns.insert_column(insert_index, column);

    m_columns_list_view.set_item_selected_single(new_index);
    m_columns_list_view.ensure_visible(new_index);

    panels::playlist_view::show_column_editor(m_wnd, column, true);
}

void TabColumns::duplicate_column(const PlaylistViewColumn::ptr& column)
{
    const auto index = fbh::as_optional(g_columns.entries().find_item(column));

    if (!index)
        return;

    const auto duplicate = std::make_shared<PlaylistViewColumn>(column->def);
    duplicate->def.name.modify([](auto& name) { name += " (copy)"; });
    const auto new_index = g_columns.insert_column(*index + 1, duplicate);

    m_columns_list_view.set_item_selected_single(new_index);
    m_columns_list_view.ensure_visible(new_index);

    panels::playlist_view::show_column_editor(m_wnd, duplicate, true);
}

void TabColumns::delete_selection()
{
    const auto item_count = m_columns_list_view.get_item_count();
    const auto mask = get_selection_mask();
    const auto selection = std::views::iota(0uz, item_count)
        | std::views::filter([&](auto index) { return mask[index]; })
        | std::views::transform([&](auto index) { return g_columns[index]; }) | std::ranges::to<std::vector>();

    if (selection.size() == 0)
        return;

    const auto message = [&] {
        if (selection.size() == 1)
            return std::format(
                "Are you sure you want to delete the column ‘{}’?", selection[0]->def.name.get().c_str());

        if (selection.size() == 2)
            return std::format("Are you sure you want to delete columns ‘{}’ and ‘{}’?",
                selection[0]->def.name.get().c_str(), selection[1]->def.name.get().c_str());

        return std::format("Are you sure you want to delete ‘{}’ and {} more columns?",
            selection[0]->def.name.get().c_str(), selection.size() - 1);
    }();

    if (!dark::modal_info_box(m_wnd, selection.size() == 1 ? "Delete column" : "Delete columns", message.c_str(),
            uih::InfoBoxType::Neutral, uih::InfoBoxModalType::YesNo))
        return;

    g_columns.remove_columns(selection);
}

} // namespace cui::prefs
