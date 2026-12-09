#include "pch.h"
#include "ng_playlist/ng_playlist.h"
#include "config_columns_v2.h"

#include "dark_mode_dialog.h"
#include "permutation_utils.h"
#include "ng_playlist/column_editor.h"

namespace cui::prefs {

namespace {

uih::ListView::InsertItem make_insert_item(const PlaylistViewColumn::ptr& column, size_t index)
{
    return uih::ListView::InsertItem{{column->def.title.get().c_str(), std::format("{}", index + 1).c_str(),
                                         column->def.is_shown ? "Yes" : "No", column->def.display_script.get().c_str()},
        {}};
}

} // namespace

cfg_uint saved_selected_column(GUID{0x6b77648d, 0x35ec, 0xb125, {0x49, 0xea, 0xa2, 0xe6, 0xd8, 0xa8, 0xed, 0x0c}}, 0);

void TabColumns::repopulate_column_list(bool is_initial)
{
    const auto selected_index = is_initial ? saved_selected_column : m_columns_list_view.get_selected_item_single();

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

    if (selected_index < g_columns.size()) {
        m_columns_list_view.set_item_selected_single(gsl::narrow<size_t>(selected_index), false);
        m_columns_list_view.ensure_visible(gsl::narrow<size_t>(selected_index));
    }
}

INT_PTR TabColumns::on_message(HWND wnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_INITDIALOG: {
        m_wnd = wnd;

        LOGFONT font{};
        GetObject(GetWindowFont(wnd), sizeof(font), &font);
        m_columns_list_view.set_font_from_log_font(font);
        m_columns_list_view.create(wnd, {7, 30, 313, 215}, true);

        repopulate_column_list(true);
        add_column_list_subscriptions();

        ShowWindow(m_columns_list_view.get_wnd(), SW_SHOWNORMAL);
    }

    break;
    case WM_DESTROY: {
        m_subscription_map.clear();
        m_column_list_callback_tokens.clear();

        const auto index = m_columns_list_view.get_selected_item_single();
        if (index != std::numeric_limits<size_t>::max()) {
            saved_selected_column = gsl::narrow<int>(index);
        }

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
            if (const auto index = get_selected_item_index())
                g_columns.move_up(*index);
            break;
        case IDC_DOWN:
            if (const auto index = get_selected_item_index())
                g_columns.move_down(*index);
            break;
        case IDC_DELETE:
            if (const auto index = get_selected_item_index())
                delete_column(*index);
            break;
        }
    }
    return 0;
}

void TabColumns::ColumnsListView::notify_on_initialisation()
{
    CoreDarkListView::notify_on_initialisation();

    set_selection_mode(SelectionMode::SingleRelaxed);
    set_show_tooltips(false);
    set_columns({{"Title", 105_spx}, {"Position", 60_spx}, {"Shown", 50_spx}, {"Display script", 200_spx}});
}

void TabColumns::ColumnsListView::notify_on_create()
{
    wil::com_ptr drop_target(new utils::SimpleListViewDropTarget(
        this, [this](size_t old_index, size_t new_index) { m_tab.on_column_list_reorder(old_index, new_index); }));

    RegisterDragDrop(get_wnd(), drop_target.get());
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
    const auto selection_index = fbh::as_optional(get_selected_item_single());

    if (!selection_index)
        return;

    const auto new_index = std::clamp(
        gsl::narrow<ptrdiff_t>(*selection_index) + delta, ptrdiff_t{}, gsl::narrow<ptrdiff_t>(get_item_count() - 1));

    if (new_index == *selection_index)
        return;

    m_tab.on_column_list_reorder(*selection_index, gsl::narrow<size_t>(new_index));
    set_item_selected_single(new_index, false);
    ensure_visible(new_index);
}

bool TabColumns::ColumnsListView::notify_create_inline_edit(const pfc::list_base_const_t<size_t>& indices,
    size_t column, pfc::string_base& p_text, size_t& p_flags, wil::com_ptr<IUnknown>& autocomplete_entries)
{
    size_t indices_count = indices.get_count();

    if (indices_count != 1 || indices[0] >= g_columns.size())
        return false;

    const auto edit_index = indices[0];
    m_inline_edit_column = g_columns[edit_index];
    p_text = m_inline_edit_column->def.title.get();
    return true;
}

void TabColumns::ColumnsListView::notify_save_inline_edit(const char* value)
{
    auto _ = wil::scope_exit([this] { m_inline_edit_column.reset(); });

    if (!m_inline_edit_column)
        return;

    m_inline_edit_column->def.title = value;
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

    m_subscription_map[column].subscribe(column->def.title, this, make_handler(ColumnListColumn::Title));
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

    m_column_list_callback_tokens.emplace_back(
        g_columns.add_column_removed_callback(this, [this](auto&& index, auto&& column) {
            assert(index < m_columns_list_view.get_item_count());

            const auto selected_item_index = m_columns_list_view.get_selected_item_single();
            m_columns_list_view.remove_item(index);
            m_subscription_map.erase(column);

            if (index < g_columns.size()) {
                for (auto iter_index : std::views::iota(index, m_columns_list_view.get_item_count()))
                    update_item_text(iter_index, ColumnListColumn::Index, g_columns[iter_index]);

                m_columns_list_view.invalidate_column(WI_EnumValue(ColumnListColumn::Index));
            }

            if (selected_item_index != index)
                return;

            if (index > 0)
                m_columns_list_view.set_item_selected_single(index - 1);
            else if (m_columns_list_view.get_item_count() > 0)
                m_columns_list_view.set_item_selected_single(0);
        }));

    m_column_list_callback_tokens.emplace_back(
        g_columns.add_columns_reordered_callback(this, [&](const size_t* new_order) {
            assert(g_columns.size() == m_columns_list_view.get_item_count());

            const auto selected_item = m_columns_list_view.get_selected_item_single();

            const auto count = g_columns.size();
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

            if (selected_item < g_columns.size() && new_order[selected_item] != selected_item) {
                std::span new_order_span(new_order, g_columns.size());
                const auto iter = ranges::find(new_order_span, selected_item);
                m_columns_list_view.set_item_selected_single(iter - new_order_span.begin());
            }
        }));

    m_column_list_callback_tokens.emplace_back(
        g_columns.add_column_all_replaced_callback(this, [&]() { repopulate_column_list(); }));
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
        case ColumnListColumn::Title:
            return playlist_column->def.title.get().c_str();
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

bool TabColumns::on_column_list_contextmenu(const POINT& pt, bool from_keyboard)
{
    auto get_selected_item_index = [&] { return fbh::as_optional(m_columns_list_view.get_selected_item_single()); };
    const auto initial_item_index = get_selected_item_index();

    uih::Menu menu;
    uih::MenuCommandCollector collector;

    if (initial_item_index) {
        const auto column = g_columns[*initial_item_index];
        menu.append_command(collector.add([this, column] { panels::playlist_view::show_column_editor(m_wnd, column); }),
            L"Edit", {.is_default = true});

        if (*initial_item_index > 0)
            menu.append_command(collector.add([this, &get_selected_item_index, initial_item_index] {
                if (const auto updated_index = get_selected_item_index(); updated_index == initial_item_index)
                    g_columns.move_up(*updated_index);
            }),
                L"Move up");

        if (*initial_item_index + 1 < g_columns.size())
            menu.append_command(collector.add([this, &get_selected_item_index, initial_item_index] {
                if (const auto updated_index = get_selected_item_index(); updated_index == initial_item_index)
                    g_columns.move_down(*updated_index);
            }),
                L"Move down");

        menu.append_command(collector.add([this, &get_selected_item_index, &initial_item_index] {
            if (const auto updated_index = get_selected_item_index(); updated_index == initial_item_index)
                m_columns_list_view.activate_inline_editing(*updated_index, 0);
        }),
            L"Rename");

        menu.append_command(collector.add([this, &get_selected_item_index, initial_item_index] {
            if (const auto updated_index = get_selected_item_index(); updated_index == initial_item_index)
                delete_column(*updated_index);
        }),
            L"Delete");

        menu.append_separator();
    }

    menu.append_command(collector.add([this, &get_selected_item_index] { add_column(); }), L"New…");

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

void TabColumns::add_column()
{
    const PlaylistViewColumn::ptr column = std::make_shared<PlaylistViewColumn>();
    column->def.title = "New column";

    const auto index = get_selected_item_index();
    const size_t insert_index = g_columns.insert_column(index ? *index + 1 : g_columns.size(), column);

    m_columns_list_view.set_item_selected_single(insert_index);
    m_columns_list_view.ensure_visible(insert_index);

    panels::playlist_view::show_column_editor(m_wnd, column, true);
}

void TabColumns::delete_column(size_t index)
{
    assert(index < g_columns.size());

    const auto column = g_columns[index];

    if (dark::modal_info_box(m_wnd, "Delete column",
            std::format("Are you sure you want to delete the column ‘{}’?", column->def.title.get().c_str()).c_str(),
            uih::InfoBoxType::Neutral, uih::InfoBoxModalType::YesNo)) {
        if (const auto refreshed_index = fbh::as_optional(g_columns.entries().find_item(column)))
            g_columns.remove_column(*refreshed_index);
    }
}

} // namespace cui::prefs
