#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/file_browser.h"

namespace civ3::ui {

uint32_t file_browser_open(FileBrowser self, uint32_t unused, Window parent, FileBrowserSettings settings, uint32_t flags);
void file_browser_row_icon(Form form, uint32_t kind, uint32_t row, int32_t x, int32_t y, int32_t height);
void file_window_row_icon(Form form, uint32_t kind, uint32_t row, int32_t x, int32_t y, int32_t height);

uint32_t file_browser_folder_icon_initialize();
Sprite file_browser_folder_icon_construct();
uint32_t file_browser_folder_icon_register();
uint32_t file_browser_folder_icon_destroy();
uint32_t file_browser_file_icon_initialize();
Sprite file_browser_file_icon_construct();
uint32_t file_browser_file_icon_register();
uint32_t file_browser_file_icon_destroy();
uint32_t file_browser_up_icon_initialize();
Sprite file_browser_up_icon_construct();
uint32_t file_browser_up_icon_register();
uint32_t file_browser_up_icon_destroy();

} // namespace civ3::ui

