#pragma once

namespace cui::toolbars::buttons {

class FCBReader {
public:
    FCBReader(stream_reader* reader, t_filesize size, abort_callback& aborter)
        : m_reader(reader)
        , m_size(size)
        , m_aborter(aborter)
    {
    }

    [[nodiscard]] t_filesize get_remaining() const { return m_position > m_size ? 0 : m_size - m_position; }

    void ensure_remaining(size_t num_items, size_t item_size = 1) const
    {
        if (item_size == 0 || num_items > get_remaining() / item_size)
            throw exception_io_data_truncation();
    }

    template <typename Item>
    Item read_item()
    {
        Item value{};
        m_reader->read_lendian_t(value, m_aborter);
        m_position += sizeof(Item);
        return value;
    }

    void read(void* out, size_t size)
    {
        const auto read = m_reader->read(out, size, m_aborter);
        m_position += read;

        if (read != size)
            throw exception_io_data_truncation();
    }

    void skip(size_t size)
    {
        const auto read = static_cast<size_t>(m_reader->skip(size, m_aborter));
        m_position += read;

        if (read != size)
            throw exception_io_data_truncation();
    }

    void skip_remaining(abort_callback& p_abort) { skip(static_cast<size_t>(get_remaining())); }

    template <typename Byte = uint8_t>
    std::vector<Byte> read_bytes(size_t size)
    {
        ensure_remaining(size);

        std::vector<Byte> data(size);
        read(data.data(), data.size());

        return data;
    }

private:
    stream_reader* m_reader{};
    t_filesize m_position{};
    t_filesize m_size{};
    abort_callback& m_aborter;
};

class MemoryFCBReader : public FCBReader {
public:
    MemoryFCBReader(std::vector<uint8_t> data, abort_callback& aborter)
        : FCBReader(&m_reader, data.size(), aborter)
        , m_data(std::move(data))
        , m_reader(m_data.data(), m_data.size())
    {
    }

private:
    std::vector<uint8_t> m_data;
    stream_reader_memblock_ref m_reader;
};

} // namespace cui::toolbars::buttons
