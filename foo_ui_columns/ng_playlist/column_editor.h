#pragma once
#include "columns_v2.h"

namespace cui::panels::playlist_view {

void show_column_editor(HWND playlist_view_wnd, PlaylistViewColumn::ptr column, bool is_new = false);

}
