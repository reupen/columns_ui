#include "pch.h"

#include "string.h"

#include "common.h"

namespace cui::string {

std::optional<float> safe_stof(const std::wstring& value)
{
    try {
        return std::stof(value);
    } catch (const std::exception&) {
        return {};
    }
}

std::optional<int> parse_int_forgiving(std::wstring_view string, const std::locale& loc)
{
    const auto& numpunct = std::use_facet<std::numpunct<wchar_t>>(loc);
    const auto decimal_point = numpunct.decimal_point();
    const auto thousands_sep = numpunct.thousands_sep();

    std::wstring cleaned_string;
    cleaned_string.reserve(string.size());

    for (const wchar_t chr : string) {
        if (chr == thousands_sep)
            continue;

        if (chr == decimal_point) {
            break;
        }

        cleaned_string.push_back(chr);
    }

    try {
        return std::stoi(cleaned_string);
    } catch (const std::exception&) {
        return {};
    }
}

bool match_string(
    std::wstring_view full_string, std::wstring_view partial_string, bool ignore_symbols, bool starts_with)
{
    const auto match_index = FindNLSStringEx(LOCALE_NAME_USER_DEFAULT,
        (starts_with ? FIND_STARTSWITH : FIND_FROMSTART) | LINGUISTIC_IGNOREDIACRITIC | NORM_IGNORECASE
            | NORM_IGNOREWIDTH | NORM_LINGUISTIC_CASING | (ignore_symbols ? NORM_IGNORESYMBOLS : 0),
        full_string.data(), gsl::narrow<int>(full_string.size()), partial_string.data(),
        gsl::narrow<int>(partial_string.size()), nullptr, nullptr, nullptr, 0);

    return match_index >= 0;
}

bool match_wildcard_pattern(wil::zstring_view input, WildcardFilterType match_type, wil::zstring_view pattern)
{
    switch (match_type) {
    default:
    case WildcardFilterType::FILTER_NONE:
        return true;
    case WildcardFilterType::FILTER_SHOW:
        return wildcard_helper::test(input.c_str(), pattern.c_str(), true);
    case WildcardFilterType::FILTER_HIDE: {
        return !wildcard_helper::test(input.c_str(), pattern.c_str(), true);
    }
    }
}

} // namespace cui::string
