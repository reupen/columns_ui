#pragma once

#include "common.h"
#include "observable.h"

namespace cui::playlist_view {

struct ColumnDefinition {
    utils::Observable<pfc::string8> name;
    utils::Observable<bool> is_shown{true};
    utils::Observable<bool> is_pinned{};
    utils::Observable<pfc::string8> display_script;
    utils::Observable<pfc::string8> edit_field;
    utils::Observable<bool> use_custom_style_script;
    utils::Observable<pfc::string8> style_script;
    utils::Observable<bool> use_custom_sorting_script;
    utils::Observable<pfc::string8> sorting_script;
    utils::Observable<uih::IntegerAndDpi<int32_t>> width{100};
    utils::Observable<uint32_t> weight{1};
    utils::Observable<Alignment> alignment{ALIGN_LEFT};
    utils::Observable<WildcardFilterType> playlist_filter_mode{WildcardFilterType::FILTER_NONE};
    utils::Observable<pfc::string8> playlist_filter_pattern;
};

} // namespace cui::playlist_view

enum class ColumnStreamVersion {
    v0 = 0,
    v1 = 1,
    v2 = 2,
    current = v2
};

class PlaylistViewColumn {
    using self_t = PlaylistViewColumn;

public:
    using ptr = std::shared_ptr<self_t>;

    cui::playlist_view::ColumnDefinition def;

    void read(stream_reader* reader, abort_callback& abortCallback);
    void write(stream_writer* writer, abort_callback& abortCallback) const;
    void read_extra(stream_reader* reader, ColumnStreamVersion streamVersion, abort_callback& abortCallback);
    void write_extra(stream_writer* writer, abort_callback& abortCallback) const;

    PlaylistViewColumn() = default;
    PlaylistViewColumn(const cui::playlist_view::ColumnDefinition& def_) : def(def_) {}

    PlaylistViewColumn(const PlaylistViewColumn&) = default;
    PlaylistViewColumn& operator=(const PlaylistViewColumn&) = default;
    PlaylistViewColumn(PlaylistViewColumn&&) = default;
    PlaylistViewColumn& operator=(PlaylistViewColumn&&) = default;
    ~PlaylistViewColumn() = default;

private:
    service_ptr_t<titleformat_object> to_display;
    service_ptr_t<titleformat_object> to_colour;
    service_ptr_t<titleformat_object> to_sort;
};

using ColumnListCRef = const pfc::list_base_const_t<PlaylistViewColumn::ptr>&;

using ColumnListColumnAddedCallback = std::function<void(size_t index, const PlaylistViewColumn::ptr& column)>;
using ColumnListColumnsRemovedCallback
    = std::function<void(const pfc::bit_array& mask, const std::span<const PlaylistViewColumn::ptr>& removed_columns)>;
using ColumnListColumnsReorderedCallback = std::function<void(const size_t* new_order)>;
using ColumnListAllColumnsReplacedCallback = std::function<void()>;

class ColumnList {
public:
    const PlaylistViewColumn::ptr& operator[](size_t index) const { return m_columns[index]; }

    const pfc::list_t<PlaylistViewColumn::ptr>& entries() const { return m_columns; }
    [[nodiscard]] size_t size() const { return m_columns.size(); }

    void set_entries(pfc::list_t<PlaylistViewColumn::ptr> columns, const void* tag = nullptr);
    size_t insert_column(size_t index, PlaylistViewColumn::ptr column, const void* tag = nullptr);
    void remove_column(const PlaylistViewColumn::ptr& column, const void* tag = nullptr);
    void remove_columns(const std::vector<PlaylistViewColumn::ptr>& columns, const void* tag = nullptr);

    void reorder(const size_t* permutation, const void* tag = nullptr);
    bool move(size_t from, size_t to);

    mmh::EventToken::Ptr add_column_added_callback(const void* tag, ColumnListColumnAddedCallback callback);
    mmh::EventToken::Ptr add_columns_removed_callback(const void* tag, ColumnListColumnsRemovedCallback callback);
    mmh::EventToken::Ptr add_columns_reordered_callback(const void* tag, ColumnListColumnsReorderedCallback callback);
    mmh::EventToken::Ptr add_all_columns_replaced_callback(
        const void* tag, ColumnListAllColumnsReplacedCallback callback);

private:
    void remove_columns(const pfc::bit_array& mask, const void* tag);

    template <typename Callback>
    struct CallbackState {
        using Ptr = std::shared_ptr<CallbackState>;

        const void* tag{};
        Callback callback;
    };

    pfc::list_t<PlaylistViewColumn::ptr> m_columns;

    std::vector<CallbackState<ColumnListColumnAddedCallback>::Ptr> m_added_callbacks;
    std::vector<CallbackState<ColumnListColumnsRemovedCallback>::Ptr> m_removed_callbacks;
    std::vector<CallbackState<ColumnListColumnsReorderedCallback>::Ptr> m_reordered_callbacks;
    std::vector<CallbackState<ColumnListAllColumnsReplacedCallback>::Ptr> m_all_replaced_callbacks;
};

class ConfigColumns
    : public cfg_var
    , public ColumnList {
public:
    void reset();

    ConfigColumns(const GUID& p_guid);

protected:
    void get_data_raw(stream_writer* out, abort_callback& p_abort) override;
    void set_data_raw(stream_reader* p_reader, size_t p_sizehint, abort_callback& p_abort) override;
};

extern ConfigColumns g_columns;
