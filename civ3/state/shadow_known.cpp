// The shadow check's known differences (civ3/state/shadow.cpp): a call
// whose only differences are bytes of these is "same but for known
// differences". Each entry is as narrow as its evidence: the departures
// (docs/re/departures.md) by title, with the addresses that decide them,
// and the bytes nothing reads, with their readers. And the functions it
// leaves apart, with the evidence that nothing recompiled shares what
// their originals would need.

#include "shadow_known.h"

namespace civ3::shadow {

namespace {

constexpr Known table[] = {
	{"city_set_up", Reg::ecx, 0x36c, 4,
	 "the city's teleports this turn, which neither the original's constructors nor its set-up (0x004ae2a0) set "
	 "before the first upkeep clears them (0x004be999), and the rewrite's set-up sets to 0 (docs/re/departures.md, "
	 "\"A new city's teleports\")"},
	{"mapped_file_open", Reg::ecx, 0xc, 4,
	 "the mapping, where the hand-written open keeps the platform's view (civ3/engine/files.cpp) and the original "
	 "a handle of CreateFileMappingA, which only the mapped file's close reads, hand-written (the apart table's "
	 "mapped_file_close)"},
	{"mapped_file_create", Reg::ecx, 0xc, 4,
	 "the mapping, where the hand-written create keeps the platform's view (civ3/engine/files.cpp) and the original "
	 "a handle of CreateFileMappingA, which only the mapped file's close reads, hand-written (the apart table's "
	 "mapped_file_close)"},
	{"civilopedia_section_construct", Reg::ecx, 0x134, 4,
	 "a head's chosen row, which the original's constructor (0x004d5c30) leaves as the heap had it and the "
	 "rewrite's sets to none, -1 (docs/re/departures.md, \"A section's head's chosen row\")"},
};

// The mapped file's view and mapping (civ3/engine/files.cpp).
constexpr const char* mapped_view =
	"its original (0x0062b0c0) unmaps the view at 0x04 with UnmapViewOfFile and closes the handle at 0x0c, where the "
	"hand-written open and create leave the platform's view (platform::file::map), which the HLE's UnmapViewOfFile "
	"does not know: it writes back no view that a create made. Those fields are hand-written code's alone: every call "
	"of the mapped file's methods (0x0062ae90 to 0x0062b0c0) is, but for exception funclets, which no guest exception "
	"runs; so is every call of CreateFileMappingA, MapViewOfFile and UnmapViewOfFile (the mapped file's and the "
	"scenario stream's, 0x0059a440 and 0x0059a5e0); and the FLC's file (its 0x54) is read by the hand-written FLC "
	"functions alone, whose recompiled destructors (0x004c8c80, 0x004034e0) call flc_close and flc_player_release";

// The file browser's folder (civ3/ui/file_browser.cpp).
constexpr const char* browser_folder =
	"its original reads or moves the process's current directory (GetCurrentDirectoryA and SetCurrentDirectoryA, and "
	"FindFirstFileA's and _access's relative names), which the hand-written browser keeps as its folder (0x34) and "
	"never moves, so that its run on their state works in the game's folder. Nothing recompiled reads the folder or "
	"opened_in (0x138): the browser's recompiled destructor (0x004a0a10) and the file window's methods touch neither. "
	"The current directory's recompiled readers are the network game's resynch saves (0x0046f0f1, 0x0046fbff, "
	"0x0047df4f), under mp_poll. The browser's modal loop runs no poll, its window's slot 0x118 (0x004123c0) returns "
	"1 and its popups' (popup_none_shown, 0x00613ba0) poll nothing. The loop's message pump runs the engine's "
	"timers, whose callbacks (0x004d7ec0, 0x004ee4e0, 0x004ee500, 0x004ee790 and 0x004de5c0) reach neither mp_poll "
	"nor the resynch saves by direct calls; 0x004de5c0's calls through pointers (the frame pump's slot 0x124 and "
	"one through esi) are not followed";

constexpr Apart apart_table[] = {
	{"mapped_file_close", mapped_view},
	{"file_browser_list", browser_folder},
	{"file_browser_load", browser_folder},
	{"file_browser_save", browser_folder},
	{"file_browser_accept", browser_folder},
	{"file_browser_clicked", browser_folder},
};

} // namespace

std::span<const Known> known() { return table; }

std::span<const Apart> apart() { return apart_table; }

} // namespace civ3::shadow
