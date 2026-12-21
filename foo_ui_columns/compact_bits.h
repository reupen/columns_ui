#pragma once

namespace cui::utils {

class CompactBits {
public:
    class BitReference {
    public:
        BitReference& operator=(bool new_value) noexcept
        {
            m_word = new_value ? (m_word | m_mask) : (m_word & ~m_mask);
            return *this;
        }

        BitReference& operator=(const BitReference& other) noexcept { return *this = static_cast<bool>(other); }

        operator bool() const noexcept { return (m_word & m_mask) != 0; }

    private:
        friend class CompactBits;
        BitReference(uint32_t& word, uint32_t mask) noexcept : m_word(word), m_mask(mask) {}

        uint32_t& m_word;
        uint32_t m_mask;
    };

    explicit CompactBits(size_t bit_count = 0)
        : m_words(bit_count == 0 ? nullptr : std::make_unique<uint32_t[]>((bit_count - 1) / 32 + 1))
        , m_bit_count(bit_count)
    {
    }

    CompactBits(CompactBits&& other) noexcept
        : m_words(std::move(other.m_words))
        , m_bit_count(std::exchange(other.m_bit_count, 0))
    {
    }

    CompactBits& operator=(CompactBits&& other) noexcept
    {
        if (this != &other) {
            m_words = std::move(other.m_words);
            m_bit_count = std::exchange(other.m_bit_count, 0);
        }

        return *this;
    }

    auto operator[](this auto& self, size_t index) noexcept
    {
        assert(index < self.m_bit_count);

        uint32_t& word = self.m_words[index / 32];
        const uint32_t mask = uint32_t{1} << (index % 32);

        if constexpr (std::is_const_v<std::remove_reference_t<decltype(self)>>)
            return (word & mask) != 0;
        else
            return BitReference(word, mask);
    }

    size_t size() const noexcept { return m_bit_count; }

    void resize(size_t new_bit_count)
    {
        if (new_bit_count == m_bit_count)
            return;

        CompactBits resized(new_bit_count);

        for (const auto index : std::views::iota(0uz, std::min(m_bit_count, new_bit_count)))
            resized[index] = (*this)[index];

        *this = std::move(resized);
    }

    void clear() { resize(0); }

private:
    std::unique_ptr<uint32_t[]> m_words;
    size_t m_bit_count;
};

} // namespace cui::utils
