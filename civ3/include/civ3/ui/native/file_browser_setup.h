#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/file_browser.h"

namespace civ3::ui {

uint32_t file_browser_open(rc::Cpu& c, FileBrowser self, uint32_t unused, Window parent, FileBrowserSettings settings, uint32_t flags);
void file_browser_row_icon(rc::Cpu& c, Form form, uint32_t kind, uint32_t row, int32_t x, int32_t y, int32_t height);
void file_window_row_icon(rc::Cpu& c, Form form, uint32_t kind, uint32_t row, int32_t x, int32_t y, int32_t height);


uint32_t file_browser_folder_icon_initialize(rc::Cpu& c);
uint32_t file_browser_folder_icon_construct(rc::Cpu& c);
uint32_t file_browser_folder_icon_register(rc::Cpu& c);
uint32_t file_browser_folder_icon_destroy(rc::Cpu& c);
uint32_t file_browser_file_icon_initialize(rc::Cpu& c);
uint32_t file_browser_file_icon_construct(rc::Cpu& c);
uint32_t file_browser_file_icon_register(rc::Cpu& c);
uint32_t file_browser_file_icon_destroy(rc::Cpu& c);
uint32_t file_browser_up_icon_initialize(rc::Cpu& c);
uint32_t file_browser_up_icon_construct(rc::Cpu& c);
uint32_t file_browser_up_icon_register(rc::Cpu& c);
uint32_t file_browser_up_icon_destroy(rc::Cpu& c);

} // namespace civ3::ui

CIV3_NATIVE(cdecl, civ3::ui::file_browser_folder_icon_initialize, file_browser_folder_icon_initialize);
CIV3_NATIVE(cdecl, civ3::ui::file_browser_folder_icon_construct, file_browser_folder_icon_construct);
CIV3_NATIVE(cdecl, civ3::ui::file_browser_folder_icon_register, file_browser_folder_icon_register);
CIV3_NATIVE(cdecl, civ3::ui::file_browser_folder_icon_destroy, file_browser_folder_icon_destroy);
CIV3_NATIVE(cdecl, civ3::ui::file_browser_file_icon_initialize, file_browser_file_icon_initialize);
CIV3_NATIVE(cdecl, civ3::ui::file_browser_file_icon_construct, file_browser_file_icon_construct);
CIV3_NATIVE(cdecl, civ3::ui::file_browser_file_icon_register, file_browser_file_icon_register);
CIV3_NATIVE(cdecl, civ3::ui::file_browser_file_icon_destroy, file_browser_file_icon_destroy);
CIV3_NATIVE(cdecl, civ3::ui::file_browser_up_icon_initialize, file_browser_up_icon_initialize);
CIV3_NATIVE(cdecl, civ3::ui::file_browser_up_icon_construct, file_browser_up_icon_construct);
CIV3_NATIVE(cdecl, civ3::ui::file_browser_up_icon_register, file_browser_up_icon_register);
CIV3_NATIVE(cdecl, civ3::ui::file_browser_up_icon_destroy, file_browser_up_icon_destroy);

CIV3_NATIVE(thiscall, civ3::ui::file_browser_open, file_browser_open);
CIV3_NATIVE(cdecl, civ3::ui::file_browser_row_icon, file_browser_row_icon);
CIV3_NATIVE(cdecl, civ3::ui::file_window_row_icon, file_window_row_icon);
