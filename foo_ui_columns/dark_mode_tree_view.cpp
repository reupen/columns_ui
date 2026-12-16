#include "pch.h"

#include "dark_mode_tree_view.h"

namespace cui::dark {

void update_tree_view_checkbox_state_image_list(HWND tree_view_wnd)
{
    constexpr std::array theme_states{CBS_UNCHECKEDNORMAL, CBS_CHECKEDNORMAL};
    constexpr int first_image_offset = 1;
    constexpr int image_count = std::size(theme_states) + first_image_offset;

    const auto image_list = TreeView_GetImageList(tree_view_wnd, TVSIL_STATE);

    if (!image_list || ImageList_GetImageCount(image_list) != image_count)
        return;

    const auto dc = wil::GetDC(tree_view_wnd);

    if (!dc)
        return;

    wil::unique_htheme theme{OpenThemeData(tree_view_wnd, L"Button")};

    if (!theme)
        return;

    SIZE image_size{};
    if (FAILED(
            GetThemePartSize(theme.get(), dc.get(), BP_CHECKBOX, CBS_UNCHECKEDNORMAL, nullptr, TS_DRAW, &image_size)))
        return;

    if (image_size.cx <= 0 || image_size.cy <= 0 || image_size.cx > std::numeric_limits<int>::max() / image_count)
        return;

    const auto bitmap_width = image_size.cx * image_count;

    BITMAPINFO bitmap_info{};
    bitmap_info.bmiHeader.biSize = sizeof(bitmap_info.bmiHeader);
    bitmap_info.bmiHeader.biWidth = bitmap_width;
    bitmap_info.bmiHeader.biHeight = image_size.cy;
    bitmap_info.bmiHeader.biPlanes = 1;
    bitmap_info.bmiHeader.biBitCount = 32;
    bitmap_info.bmiHeader.biCompression = BI_RGB;

    void* bitmap_bits{};
    wil::unique_hbitmap bitmap{CreateDIBSection(dc.get(), &bitmap_info, DIB_RGB_COLORS, &bitmap_bits, nullptr, 0)};

    if (!bitmap || !bitmap_bits)
        return;

    {
        wil::unique_hdc memory_dc{CreateCompatibleDC(dc.get())};
        if (!memory_dc)
            return;

        const auto old_bitmap = wil::SelectObject(memory_dc.get(), bitmap.get());

        for (auto index : std::views::iota(first_image_offset, image_count)) {
            RECT rect{index * image_size.cx, 0, (index + 1) * image_size.cx, image_size.cy};

            if (FAILED(DrawThemeBackground(theme.get(), memory_dc.get(), BP_CHECKBOX,
                    theme_states[index - first_image_offset], &rect, nullptr))) {
                return;
            }
        }
    }

    ImageList_RemoveAll(image_list);
    ImageList_Add(image_list, bitmap.get(), nullptr);
}

} // namespace cui::dark
