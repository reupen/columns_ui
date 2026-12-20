#include "pch.h"
#include "columns_v2.h"

#include "permutation_utils.h"
#include "ng_playlist/column_editor.h"

namespace cui::playlist_view {

namespace {
const std::initializer_list default_columns{
    ColumnDefinition{
        .name{"Artist"},
        .display_script{"[%artist%]"},
        .edit_field{"ARTIST"},
        .width{180},
        .weight{100},
    },
    ColumnDefinition{
        .name{"#"},
        .display_script{"$ifgreater(%totaldiscs%,1,%disc%.,)[%tracknumber%]"},
        .edit_field{"TRACKNUMBER"},
        .width{22},
        .weight{10},
        .alignment{ALIGN_RIGHT},
    },
    ColumnDefinition{
        .name{"Title"},
        .display_script{"[%title%]"},
        .edit_field{"TITLE"},
        .width{300},
        .weight{150},
    },
    ColumnDefinition{
        .name{"Album artist"},
        .is_shown{false},
        .display_script{"[%album artist%]"},
        .edit_field{"ALBUM ARTIST"},
        .width{180},
        .weight{100},
    },
    ColumnDefinition{
        .name{"Album"},
        .display_script{"[%album%]"},
        .edit_field{"ALBUM"},
        .width{200},
        .weight{100},
    },
    ColumnDefinition{
        .name{"Composer"},
        .is_shown{false},
        .display_script{"[%composer%]"},
        .edit_field{"COMPOSER"},
        .width{180},
        .weight{100},
    },
    ColumnDefinition{
        .name{"Comments"},
        .is_shown{false},
        .display_script{"[%comment%]"},
        .edit_field{"COMMENT"},
        .width{200},
        .weight{100},
    },
    ColumnDefinition{
        .name{"Genre"},
        .is_shown{false},
        .display_script{"[%genre%]"},
        .edit_field{"GENRE"},
        .width{100},
        .weight{20},
    },
    ColumnDefinition{
        .name{"Year"},
        .display_script{"$if3(%year%,$year($meta(date,0)),)"},
        .edit_field{"DATE"},
        .width{40},
        .weight{10},
        .alignment{ALIGN_RIGHT},
    },
    ColumnDefinition{
        .name{"Date"},
        .is_shown{false},
        .display_script{"[%date%]"},
        .edit_field{"DATE"},
        .width{80},
        .weight{20},
    },
    ColumnDefinition{
        .name{"Rating"},
        .is_shown{false},
        .display_script{"$if(%rating%,$repeat(★,%rating%)$repeat(☆,$sub(5,%rating%)),)"},
        .edit_field{"RATING"},
        .use_custom_sorting_script{true},
        .sorting_script{"[%rating%]"},
        .width{100},
        .weight{10},
    },
    ColumnDefinition{
        .name{"Codec"},
        .is_shown{false},
        .display_script{"%codec%[ · %codec_profile%]"},
        .width{100},
        .weight{20},
    },
    ColumnDefinition{
        .name{"Channels"},
        .is_shown{false},
        .display_script{"[$caps(%channels%)]"},
        .use_custom_sorting_script{true},
        .sorting_script{"[$info(channels)]"},
        .width{80},
        .weight{10},

    },
    ColumnDefinition{
        .name{"Sample rate"},
        .is_shown{false},
        .display_script{"[%samplerate% Hz]"},
        .use_custom_sorting_script{true},
        .sorting_script{"[%samplerate%]"},
        .width{80},
        .weight{10},
        .alignment{ALIGN_RIGHT},
    },
    ColumnDefinition{
        .name{"Bit rate"},
        .is_shown{false},
        .display_script{"[%bitrate% kbps]"},
        .use_custom_sorting_script{true},
        .sorting_script{"[%bitrate%]"},
        .width{65},
        .weight{10},
        .alignment{ALIGN_RIGHT},
    },
    ColumnDefinition{
        .name{"Track gain"},
        .is_shown{false},
        .display_script{"[%replaygain_track_gain%]"},
        .use_custom_sorting_script{true},
        .sorting_script{"[$add($replace(%replaygain_track_gain%,.,),100000)]"},
        .width{80},
        .weight{10},
        .alignment{ALIGN_RIGHT},
    },
    ColumnDefinition{
        .name{"Album gain"},
        .is_shown{false},
        .display_script{"[%replaygain_album_gain%]"},
        .use_custom_sorting_script{true},
        .sorting_script{"[$add($replace(%replaygain_album_gain%,.,),100000)]"},
        .width{80},
        .weight{10},
        .alignment{ALIGN_RIGHT},
    },
    ColumnDefinition{
        .name{"Path"},
        .is_shown{false},
        .display_script{"[%path%]"},
        .width{200},
        .weight{150},
    },
    ColumnDefinition{
        .name{"Last modified"},
        .is_shown{false},
        .display_script{"[%last_modified%]"},
        .width{120},
        .weight{10},
    },
    ColumnDefinition{
        .name{"Size"},
        .is_shown{false},
        .display_script{"[%filesize_natural%]"},
        .use_custom_sorting_script{true},
        .sorting_script{"[%filesize%]"},
        .width{80},
        .weight{20},
        .alignment{ALIGN_RIGHT},
    },
    ColumnDefinition{
        .name{"Play count"},
        .is_shown{false},
        .display_script{"[%play_count%]"},
        .width{70},
        .weight{10},
        .alignment{ALIGN_RIGHT},
    },
    ColumnDefinition{
        .name{"Last played"},
        .is_shown{false},
        .display_script{"[%last_played%]"},
        .width{120},
        .weight{10},
    },
    ColumnDefinition{
        .name{"Length"},
        .display_script{"[%playback_time%$char(8200)/$char(8200)]%length%"},
        .use_custom_sorting_script{true},
        .sorting_script{"[%length_seconds%]"},
        .width{80},
        .weight{10},
        .alignment{ALIGN_RIGHT},
    },
};

} // namespace

} // namespace cui::playlist_view

void PlaylistViewColumn::read(stream_reader* reader, abort_callback& abortCallback)
{
    def.name = reader->read_string(abortCallback);
    def.display_script = reader->read_string(abortCallback);
    def.use_custom_style_script = reader->read_lendian_t<bool>(abortCallback);
    def.style_script = reader->read_string(abortCallback);
    def.use_custom_sorting_script = reader->read_lendian_t<bool>(abortCallback);
    def.sorting_script = reader->read_string(abortCallback);
    def.width = reader->read_lendian_t<int32_t>(abortCallback);
    def.alignment = reader->read_lendian_t<Alignment>(abortCallback);
    def.playlist_filter_mode = reader->read_lendian_t<WildcardFilterType>(abortCallback);
    def.playlist_filter_pattern = reader->read_string(abortCallback);
    def.weight = reader->read_lendian_t<cui::utils::observable_value_t<decltype(def.weight)>>(abortCallback);
    def.is_shown = reader->read_lendian_t<bool>(abortCallback);
    def.edit_field = reader->read_string(abortCallback);
}

void PlaylistViewColumn::read_extra(
    stream_reader* reader, ColumnStreamVersion streamVersion, abort_callback& abortCallback)
{
    if (streamVersion >= ColumnStreamVersion::v1)
        def.width.modify([&](auto& value) { value.dpi = reader->read_lendian_t<uint32_t>(abortCallback); });

    if (streamVersion >= ColumnStreamVersion::v2)
        def.is_pinned = reader->read_lendian_t<bool>(abortCallback);
}

void PlaylistViewColumn::write(stream_writer* out, abort_callback& abortCallback) const
{
    out->write_string(def.name.get().get_ptr(), abortCallback);
    out->write_string(def.display_script.get().get_ptr(), abortCallback);
    out->write_lendian_t(def.use_custom_style_script.get(), abortCallback);
    out->write_string(def.style_script.get(), abortCallback);
    out->write_lendian_t(def.use_custom_sorting_script.get(), abortCallback);
    out->write_string(def.sorting_script.get(), abortCallback);
    out->write_lendian_t(def.width.get().value, abortCallback);
    out->write_lendian_t(def.alignment.get(), abortCallback);
    out->write_lendian_t(def.playlist_filter_mode.get(), abortCallback);
    out->write_string(def.playlist_filter_pattern.get(), abortCallback);
    out->write_lendian_t(def.weight.get(), abortCallback);
    out->write_lendian_t(def.is_shown.get(), abortCallback);
    out->write_string(def.edit_field.get(), abortCallback);
}

void PlaylistViewColumn::write_extra(stream_writer* out, abort_callback& abortCallback) const
{
    out->write_lendian_t(def.width.get().dpi, abortCallback);
    out->write_lendian_t(def.is_pinned.get(), abortCallback);
}

void ColumnList::set_entries(pfc::list_t<PlaylistViewColumn::ptr> columns, const void* tag)
{
    m_columns = std::move(columns);

    for (const auto callbacks_copy = m_all_replaced_callbacks; auto&& callback_state : callbacks_copy)
        if (!tag || tag != callback_state->tag)
            callback_state->callback();
}

size_t ColumnList::insert_column(size_t index, PlaylistViewColumn::ptr column, const void* tag)
{
    const auto actual_index = m_columns.insert_item(std::move(column), index);

    for (const auto callbacks_copy = m_added_callbacks; auto&& callback_state : callbacks_copy)
        if (!tag || tag != callback_state->tag)
            callback_state->callback(actual_index, m_columns[actual_index]);

    return actual_index;
}

void ColumnList::remove_column(const PlaylistViewColumn::ptr& column, const void* tag)
{
    const auto index = fbh::as_optional(m_columns.find_item(column));

    if (!index)
        return;

    pfc::bit_array_bittable mask(m_columns.size());
    mask.set(*index, true);

    remove_columns(mask, tag);
}

void ColumnList::remove_columns(const std::vector<PlaylistViewColumn::ptr>& columns, const void* tag)
{
    pfc::bit_array_bittable mask(m_columns.size());

    for (const auto& column : columns) {
        if (const auto index = fbh::as_optional(m_columns.find_item(column)))
            mask.set(*index, true);
    }

    remove_columns(mask, tag);
}

void ColumnList::remove_columns(const pfc::bit_array& mask, const void* tag)
{
    const auto removed_columns = std::views::iota(0uz, m_columns.size())
        | std::views::filter([&](auto index) { return mask[index]; })
        | std::views::transform([&](auto index) { return m_columns[index]; }) | std::ranges::to<std::vector>();

    if (removed_columns.size() == 0)
        return;

    for (const auto index : std::views::iota(0uz, m_columns.size()) | std::views::reverse) {
        if (mask[index])
            m_columns.remove_by_idx(index);
    }

    for (const auto callbacks_copy = m_removed_callbacks; auto&& callback_state : callbacks_copy)
        if (!tag || tag != callback_state->tag)
            callback_state->callback(mask, removed_columns);
}

void ColumnList::reorder(const size_t* permutation, const void* tag)
{
    m_columns.reorder(permutation);

    for (const auto callbacks_copy = m_reordered_callbacks; auto&& callback_state : callbacks_copy)
        if (!tag || tag != callback_state->tag)
            callback_state->callback(permutation);
}

bool ColumnList::move(size_t from, size_t to)
{
    assert(from < size());
    assert(to < size());

    if (from == to || from >= size() || to >= size())
        return false;

    const auto permutation = cui::utils::create_shift_item_permutation(from, to, size());
    reorder(permutation.data());
    return true;
}

mmh::EventToken::Ptr ColumnList::add_column_added_callback(const void* tag, ColumnListColumnAddedCallback callback)
{
    return mmh::make_event_token(m_added_callbacks, CallbackState{tag, std::move(callback)});
}

mmh::EventToken::Ptr ColumnList::add_columns_removed_callback(
    const void* tag, ColumnListColumnsRemovedCallback callback)
{
    return mmh::make_event_token(m_removed_callbacks, CallbackState{tag, std::move(callback)});
}

mmh::EventToken::Ptr ColumnList::add_columns_reordered_callback(
    const void* tag, ColumnListColumnsReorderedCallback callback)
{
    return mmh::make_event_token(m_reordered_callbacks, CallbackState{tag, std::move(callback)});
}

mmh::EventToken::Ptr ColumnList::add_all_columns_replaced_callback(
    const void* tag, ColumnListAllColumnsReplacedCallback callback)
{
    return mmh::make_event_token(m_all_replaced_callbacks, CallbackState{tag, std::move(callback)});
}

void ConfigColumns::get_data_raw(stream_writer* out, abort_callback& p_abort)
{
    if (core_api::is_shutting_down())
        cui::panels::playlist_view::save_column_editors_before_shutdown();

    size_t num = entries().get_count();

    out->write_lendian_t(gsl::narrow<uint32_t>(num), p_abort);

    for (size_t n = 0; n < num; n++)
        entries()[n]->write(out, p_abort);

    // Extra data added in version 0.5.0
    out->write_lendian_t(static_cast<uint32_t>(ColumnStreamVersion::current), p_abort);

    for (size_t n = 0; n < num; n++) {
        stream_writer_memblock columnExtraData;
        entries()[n]->write_extra(&columnExtraData, p_abort);
        out->write_lendian_t(gsl::narrow<uint32_t>(columnExtraData.m_data.get_size()), p_abort);
        out->write(columnExtraData.m_data.get_ptr(), columnExtraData.m_data.get_size(), p_abort);
    }
}

void ConfigColumns::set_data_raw(stream_reader* p_reader, size_t p_sizehint, abort_callback& p_abort)
{
    pfc::list_t<PlaylistViewColumn::ptr> items;
    ColumnStreamVersion streamVersion = ColumnStreamVersion::v0;

    uint32_t num;
    p_reader->read_lendian_t(num, p_abort);
    for (size_t i = 0; i < num; i++) {
        PlaylistViewColumn::ptr item = std::make_shared<PlaylistViewColumn>();
        item->read(p_reader, p_abort);
        items.add_item(item);
    }

    // Extra data added in version 0.5.0
    try {
        uint32_t streamVersion_;
        p_reader->read_lendian_t(streamVersion_, p_abort);
        streamVersion = static_cast<ColumnStreamVersion>(streamVersion_);
    } catch (const exception_io_data_truncation&) {
    }

    if (streamVersion >= ColumnStreamVersion::v1) {
        for (size_t i = 0; i < num; i++) {
            uint32_t columnExtraDataSize;
            p_reader->read_lendian_t(columnExtraDataSize, p_abort);
            pfc::array_staticsize_t<uint8_t> columnExtraData(columnExtraDataSize);
            p_reader->read(columnExtraData.get_ptr(), columnExtraData.get_size(), p_abort);
            stream_reader_memblock_ref columnReader(columnExtraData);
            items[i]->read_extra(&columnReader, streamVersion, p_abort);
        }
    }
    set_entries(std::move(items));
}

void ConfigColumns::reset()
{
    pfc::list_t<PlaylistViewColumn::ptr> items;

    for (const auto& def : cui::playlist_view::default_columns) {
        items.add_item(std::make_shared<PlaylistViewColumn>(def));
    }

    set_entries(std::move(items));
}

ConfigColumns::ConfigColumns(const GUID& p_guid) : cfg_var(p_guid)
{
    reset();
}
