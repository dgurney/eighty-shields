// The shadow check's known differences (civ3/state/shadow.cpp): a call
// whose only differences are bytes of these is "same but for known
// differences". Each entry is as narrow as its evidence: the departures
// (docs/re/departures.md) by title, with the addresses that decide them,
// and the bytes nothing reads, with their readers. And the functions it
// leaves apart, with the evidence that nothing recompiled shares what
// their originals would need.

#include "shadow_known.h"

#include <cstring>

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

// Where the hand-written functions, at other depths than the originals,
// leave other pointers into the frames of their callees: each place with
// its writers and every reader after the writing call returns.
constexpr FramePlace frame_places[] = {
	{0, 0x00cad39c, 4, 0,
	 "window_handling, the window whose input or paint is being handled, which the input handlers, the controls' "
	 "paints and window_refresh set before they call on: nothing reads it (its 38 references in the exe are stores, "
	 "and hand-written code only writes it)"},
	{0, 0x00cad3ac, 4, 0,
	 "engine_input_last, the window engine_input_target (0x00608d00) found last: nothing reads it (its one "
	 "reference in the exe is that store, and no hand-written code names it)"},
	{0, 0x00cc3efc, 4, 0,
	 "file_browser_running, the browser that file_browser_save and _load run: nothing reads it (both references "
	 "in the exe are their stores)"},
	{0, 0x00cadfb8, 4, 0,
	 "list_box_drawing, the list box drawing its rows (list_box_mouse_down, tagged_list_box_add): its readers, the "
	 "row callbacks file_browser_row_icon (0x0062ac90) and file_window_row_icon (0x004a00f0), test it for null "
	 "only, and it is not null in either run"},
	{0, 0x00cad408, 4, 0,
	 "focus_lost, the control that last lost the focus (window_focus, window_focus_next): window_focus_next reads "
	 "it only after its own store, and file_browser_clicked (0x0062abe0) compares it with its browser's text field, "
	 "which the Save and Load dialogs keep where the originals' frames have it (civ3/game/save_dialogs.cpp), so "
	 "that a field of a browser gone before is equal to it in both runs or in neither, and a control at another "
	 "depth is no field of a browser"},
	{0x00666224, 0x1c, 4, 0,
	 "a name list's name (NameList, civ3/include/civ3/ui/name_list.h), the string the adds take, often on their "
	 "callers' stacks: its only reader, the list's fill (0x0061b790), reads it as the add's string, so a stale one "
	 "is read only through, as the stack's bytes, which the stack audit's poison runs cover (docs/re/stack.md, "
	 "\"What the reads change\")"},
	{0x006718a4, 0x1c, 4, 0,
	 "a text list's key (the choice grid's names, civ3/ui/choice_grid.cpp), the add's argument: its only reader, "
	 "the list's fill (text_list_fill_item), copies it into the item it fills during the add, and the grid's reset "
	 "frees the items before the next adds"},
	{0x00666408, 0x578, 4, 0,
	 "a game popup's script text (Popup::script_text), its caller's text that popup_read_script keeps: nothing reads "
	 "it (hand-written code only writes it, and the exe's recompiled readers of a field at 0x578 are of other "
	 "classes)"},
	{0x00666408, 0x13d8, 4, 0,
	 "a game popup's picture (Popup::unknown_13d8), set by the script's sprite word and the callers that show a "
	 "picture, cleared by popup_reset: read by popup_prepare and popup_draw_text, which run in the show of the "
	 "popup that set it, while the setter's frame lives"},
	{0, 0, 0, 0x00a28194,
	 "the animator's animations (Animator::animations, civ3/include/civ3/ui/animator.h), up to the storage's end: "
	 "the animations of a strike are on its stack, and animator_queue_units (0x004efb70) appends pointers to them; "
	 "those left in the vector are read only through, by the animator's recompiled code, as the stack's bytes, which "
	 "the stack audit's poison runs cover (docs/re/stack.md, \"What the reads change\"), and the vector's code reads "
	 "nothing past its last, which an append writes before it moves"},
	{0, 0, 0, 0x00a281a4,
	 "the animator's battle effects (battle_effects, its 0x18ec), up to the storage's end: as its animations"},
	{0, 0, 0, 0x00a281b4,
	 "the animator's waiting units (battle_units, its 0x18fc), up to the storage's end: as its animations"},
};

} // namespace

std::span<const Known> known() { return table; }

const FramePlace* frame_place_of(uint32_t a, const uint8_t* mem) {
	const auto rd = [mem](uint32_t at) {
		uint32_t v;
		std::memcpy(&v, mem + at, 4);
		return v;
	};
	for (const FramePlace& p : frame_places) {
		if (p.vector) {
			// The header: the allocator's byte, then first, last and end.
			if (a - rd(p.vector + 4) < rd(p.vector + 12) - rd(p.vector + 4)) return &p;
			continue;
		}
		if (!p.vtable) {
			if (a - p.at < p.size) return &p;
			continue;
		}
		if (a >= p.at && rd(a - p.at) == p.vtable) return &p;
	}
	return nullptr;
}

std::span<const Apart> apart() { return apart_table; }

} // namespace civ3::shadow
