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

// The campaigns' entries (civ3/game/campaign_entries.cpp, CampaignEntry).
constexpr uint32_t campaign_entry_vtable = 0x00668d98;
constexpr const char* campaign_last_error =
	"an entry's DataIO last_error, which the cleared entry that the record's read and the vector's reset fill the "
	"vector with leaves as the original's frame held it (no constructor sets it) and the entries' copy constructor "
	"copies into each new entry, and which the rewrite's cleared entry sets to 0. Nothing reads it: of DataIO's code "
	"only dataio_fail (0x004fcc10) sets it and dataio_assign copies it, and every function that touches an entry is "
	"hand-written (the record's and the entries' methods, campaign_entries.cpp, the vtable's slots, and the Hall of "
	"Fame's and the Campaigns screen's code; in the exe only those functions' originals name the record, "
	"campaign_record at 0x009b9c08); the record's file keeps the entries' blocks, none of the DataIO. The tester's "
	"known difference of the same field (tools/tester/crates/gen/src/known/table.rs, stack-reads.toml's copy at "
	"0x004ab7b5)";

// jgl.dll's blits' statics in its .data, which the hand-written blits keep as
// C++ locals (jgl/sprite_draw.cpp, jgl/sprite_blit_effects.cpp).
constexpr const char* blit_statics_16 =
	"the statics of jgl's 16-bit sprite blit (0x1000a1d0) and of its object's two other blits (0x1000a440, "
	"0x1000a740): their loops' counts, row skips and pitches, the key, the table and the scale's ratios. On every "
	"path of jgl.dll to each read of one of them a write of it by the same function comes first, and no direct call "
	"between them reaches a function that writes them; the indirect calls between them are the surface's and the "
	"palette's accessors (surface slots 0x10, 0x20, 0x24, 0xcc, 0xe0, 0xe4, 0xe8 and palette slots 0x18 and 0x1c), "
	"which write none of them; and no instruction or data of jgl.dll holds their addresses (`recomp scratch "
	"game_gog/Conquests/jgl.dll 10070da0 10070dd0`), so nothing else can reach them";

constexpr const char* blit_statics_8_to_16 =
	"the statics of jgl's blits of 8-bit sprites onto 16-bit surfaces (0x1000ada0, 0x1000b980, 0x1000d120, "
	"0x100141e0, 0x10014db0, the translucent ones of 0x10015f90 to 0x10032500, and the others of 0x10009f50 to "
	"0x10015f90 and 0x10032500 to 0x10034400 that use them): their loops' counts, row skips, pitches, tables, colour, "
	"fixed-point steps and fractions, the scale's ratios, and the two row steps (0x10070dec, 0x10070df0) that each "
	"walk writes through the pointers at 0x1006c108 and 0x1006c10c before its rows' loop and reads only in it "
	"(0x1000b417, 0x1000b42d and 0x1000b4d8 of one). On every path of jgl.dll to each other read of them a write of "
	"it by the same function comes first, and no direct call between them reaches a function that writes them; the "
	"indirect calls between them are the surface's and the palette's accessors (surface slots 0x10, 0x20, 0x24, "
	"0xcc, 0xe0, 0xe4 and palette slots 0x18 and 0x1c), which write none of them; and nothing else of jgl.dll holds "
	"their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070dd0 10070e34`): the two pointers are written "
	"by nothing";

// The statics of jgl's draws behind (surface slot 0x38, jgl/surface.cpp),
// which the hand-written draws keep as C++ locals.
constexpr const char* draw_behind_statics =
	"the statics of jgl's draws of an 8-bit surface behind a 16-bit one (0x10006a90: a row's width and a quarter "
	"of it, the rows, the rows' steps and the palette's table at 0x10070d68, 0x10070d6c, 0x10070d70 and "
	"0x10070d78 to 0x10070d80) and behind an 8-bit one (0x10007340: the rows' steps and the count of 4-pixel groups "
	"at 0x10070d84, 0x10070d8c and 0x10070d90). Each read of them in jgl.dll is in 0x10006a90, 0x10007340 or "
	"surface slot 0x3c's draw 0x10006d20, after a write of it by the same function on every path, and no direct "
	"call between them reaches a function that writes them; the indirect calls between them are the surfaces' and "
	"the palette's accessors (surface slots 0x14, 0x1c, 0x24, 0xcc, 0xd8, 0xdc, 0xe0, 0xe4 and palette slots 0x18 "
	"and 0x1c), which write none of them; and no instruction or data of jgl.dll holds their addresses (`recomp "
	"scratch game_gog/Conquests/jgl.dll 10070d54 10070da0`)";

constexpr const char* blit_statics_8_to_8 =
	"the statics of jgl's blits of 8-bit sprites onto 8-bit surfaces (0x10036210, 0x10036cc0, 0x10037770 and the "
	"others of 0x10036210 to 0x1003b290 that use them, 0x10038240, 0x10038dd0, 0x100398e0 and 0x1003a520): their "
	"loops' counts, row skips, pitches, fixed-point steps and fractions, the scale's ratios, the keyed blit's "
	"colour, and the two row steps (0x10070e94, 0x10070e98) that each of their 28 walks writes through the pointers "
	"at 0x1006c118 and 0x1006c11c before its rows' loop and reads only after that (0x1003727f and 0x10037295, "
	"then 0x1003728c and 0x10037326, of one). On every path of jgl.dll to each other read of them a write of it by the same function "
	"comes first, and no direct call between them reaches a function that writes them; the indirect calls between "
	"them are the surface's accessors (surface slots 0x10, 0x18, 0x24, 0xcc and 0xe0), which write none of them; "
	"and nothing else of jgl.dll holds their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070e84 "
	"10070edc`, whose uncovered reads are of 0x10070eb0, which nothing writes and these blits do not use): the two "
	"pointers are written by nothing (`... 1006c108 1006c120`). Each entry is a range of them that its blit "
	"writes";

// jgl.dll's surfaces' fills' row skips in its .data, which the hand-written
// fills keep as C++ locals or drop (jgl/surface_draw.cpp).
constexpr const char* fill_16_static =
	"the row skip of jgl's 16-bit fill of a rectangle (0x10003f70), which it writes once (0x10004079) and nothing "
	"in jgl.dll reads, and no instruction or data of jgl.dll holds its address (`recomp scratch "
	"game_gog/Conquests/jgl.dll 10070d5c 10070d60`)";
constexpr const char* fill_8_static =
	"the row skip of jgl's 8-bit fill of a rectangle (0x10006510), which only its own rows' loop reads "
	"(0x100065dd), after its write (0x100065a9) with no call between; no other function of jgl.dll writes or "
	"reads it, and no instruction or data of jgl.dll holds its address (`recomp scratch "
	"game_gog/Conquests/jgl.dll 10070d64 10070d68`)";

// The C runtime's time zone, which __tzset (0x0065399d, behind its once flag
// at 0x00ccf690, 0x0065396f) sets from GetTimeZoneInformation.
constexpr const char* time_zone =
	"the C runtime's time zone that __tzset sets the first time it runs (0x0065399d, behind 0x0065396f's flag "
	"0x00ccf690): _timezone, _daylight, _dstbias and the two names' buffers (0x0073d418 to 0x0073d4a3), the "
	"daylight time's cached years (0x0073d4b0, 0x0073d4c0), whether it asked Windows (0x00ccf5d8) and the "
	"TIME_ZONE_INFORMATION it got (0x00ccf5e0). The original _findfirst and _findnext run it, through "
	"__timet_from_ft and __loctotime_t (0x00652d18), and the hand-written ones, which convert the times "
	"themselves (civ3/crt/fileops.cpp), do not. Its readers are __loctotime_t, which calls __tzset first, and "
	"_isindst (0x00653c45, through 0x00653c24), which only __loctotime_t calls: so nothing reads those bytes "
	"before a __tzset sets them, and they are only whether it has run yet";

constexpr Known table[] = {
	{"_findfirst", Reg::none, 0x0073d418, 0x8c, time_zone},
	{"_findfirst", Reg::none, 0x0073d4b0, 4, time_zone},
	{"_findfirst", Reg::none, 0x0073d4c0, 4, time_zone},
	{"_findfirst", Reg::none, 0x00ccf5d8, 4, time_zone},
	{"_findfirst", Reg::none, 0x00ccf5e0, 0xac, time_zone},
	{"_findfirst", Reg::none, 0x00ccf690, 4, time_zone},
	{"_findnext", Reg::none, 0x0073d418, 0x8c, time_zone},
	{"_findnext", Reg::none, 0x0073d4b0, 4, time_zone},
	{"_findnext", Reg::none, 0x0073d4c0, 4, time_zone},
	{"_findnext", Reg::none, 0x00ccf5d8, 4, time_zone},
	{"_findnext", Reg::none, 0x00ccf5e0, 0xac, time_zone},
	{"_findnext", Reg::none, 0x00ccf690, 4, time_zone},
	{"jgl_surface_draw_behind_8_to_16", Reg::none, 0x10070d68, 0xc, draw_behind_statics},
	{"jgl_surface_draw_behind_8_to_16", Reg::none, 0x10070d78, 0xc, draw_behind_statics},
	{"jgl_surface_draw_behind_8_to_8", Reg::none, 0x10070d84, 4, draw_behind_statics},
	{"jgl_surface_draw_behind_8_to_8", Reg::none, 0x10070d8c, 8, draw_behind_statics},
	{"jgl_surface_fill_16", Reg::none, 0x10070d5c, 4, fill_16_static},
	{"jgl_surface_fill_8", Reg::none, 0x10070d64, 4, fill_8_static},
	{"sprite_blit_16", Reg::none, 0x10070da0, 0x30, blit_statics_16},
	{"sprite_blit_8_to_16", Reg::none, 0x10070dd0, 0x64, blit_statics_8_to_16},
	{"sprite_blit_direct_8_to_16", Reg::none, 0x10070dd0, 0x64, blit_statics_8_to_16},
	{"sprite_blit_keyed_8_to_16", Reg::none, 0x10070dd0, 0x64, blit_statics_8_to_16},
	{"sprite_blit_shaded_8_to_16", Reg::none, 0x10070dd0, 0x64, blit_statics_8_to_16},
	{"sprite_blit_filtered_8_to_16", Reg::none, 0x10070dd0, 0x64, blit_statics_8_to_16},
	{"sprite_blit_shaded_16", Reg::none, 0x10070da0, 0x30, blit_statics_16},
	{"sprite_blit_translucent_555_1", Reg::none, 0x10070dd0, 0x64, blit_statics_8_to_16},
	{"sprite_blit_translucent_555_2", Reg::none, 0x10070dd0, 0x64, blit_statics_8_to_16},
	{"sprite_blit_translucent_555_3", Reg::none, 0x10070dd0, 0x64, blit_statics_8_to_16},
	{"sprite_blit_translucent_555_4", Reg::none, 0x10070dd0, 0x64, blit_statics_8_to_16},
	{"sprite_blit_translucent_555_5", Reg::none, 0x10070dd0, 0x64, blit_statics_8_to_16},
	{"sprite_blit_translucent_555_6", Reg::none, 0x10070dd0, 0x64, blit_statics_8_to_16},
	{"sprite_blit_translucent_555_7", Reg::none, 0x10070dd0, 0x64, blit_statics_8_to_16},
	{"sprite_blit_translucent_555_8", Reg::none, 0x10070dd0, 0x64, blit_statics_8_to_16},
	{"sprite_blit_translucent_555_9", Reg::none, 0x10070dd0, 0x64, blit_statics_8_to_16},
	{"sprite_blit_translucent_555_10", Reg::none, 0x10070dd0, 0x64, blit_statics_8_to_16},
	{"sprite_blit_translucent_555_11", Reg::none, 0x10070dd0, 0x64, blit_statics_8_to_16},
	{"sprite_blit_translucent_555_12", Reg::none, 0x10070dd0, 0x64, blit_statics_8_to_16},
	{"sprite_blit_translucent_555_13", Reg::none, 0x10070dd0, 0x64, blit_statics_8_to_16},
	{"sprite_blit_translucent_555_14", Reg::none, 0x10070dd0, 0x64, blit_statics_8_to_16},
	{"sprite_blit_translucent_555_15", Reg::none, 0x10070dd0, 0x64, blit_statics_8_to_16},

	// Of 0x10070dd0 to 0x10070e34, the bytes that each of these writes.
	{"sprite_blit_alpha_8_to_16", Reg::none, 0x10070ddc, 4, blit_statics_8_to_16},
	{"sprite_blit_alpha_8_to_16", Reg::none, 0x10070dfc, 0xc, blit_statics_8_to_16},
	{"sprite_blit_alpha_8_to_16", Reg::none, 0x10070e0c, 4, blit_statics_8_to_16},
	{"sprite_blit_alpha_8_to_16", Reg::none, 0x10070e18, 8, blit_statics_8_to_16},
	{"sprite_blit_blended_8_to_16", Reg::none, 0x10070ddc, 4, blit_statics_8_to_16},
	{"sprite_blit_blended_8_to_16", Reg::none, 0x10070de8, 4, blit_statics_8_to_16},
	{"sprite_blit_blended_8_to_16", Reg::none, 0x10070dfc, 0xc, blit_statics_8_to_16},
	{"sprite_blit_blended_8_to_16", Reg::none, 0x10070e0c, 4, blit_statics_8_to_16},
	{"sprite_blit_blended_8_to_16", Reg::none, 0x10070e18, 8, blit_statics_8_to_16},
	{"sprite_blit_blended_scaled_8_to_16", Reg::none, 0x10070ddc, 8, blit_statics_8_to_16},
	{"sprite_blit_blended_scaled_8_to_16", Reg::none, 0x10070de8, 4, blit_statics_8_to_16},
	{"sprite_blit_blended_scaled_8_to_16", Reg::none, 0x10070df0, 4, blit_statics_8_to_16},
	{"sprite_blit_blended_scaled_8_to_16", Reg::none, 0x10070dfc, 0xc, blit_statics_8_to_16},
	{"sprite_blit_blended_scaled_8_to_16", Reg::none, 0x10070e0c, 8, blit_statics_8_to_16},
	{"sprite_blit_blended_scaled_8_to_16", Reg::none, 0x10070e18, 8, blit_statics_8_to_16},
	{"sprite_blit_blended_scaled_8_to_16", Reg::none, 0x10070e24, 0x10, blit_statics_8_to_16},
	{"sprite_blit_8_to_8", Reg::none, 0x10070e84, 0xc, blit_statics_8_to_8},
	{"sprite_blit_8_to_8", Reg::none, 0x10070e94, 0x1c, blit_statics_8_to_8},
	{"sprite_blit_8_to_8", Reg::none, 0x10070eb4, 4, blit_statics_8_to_8},
	{"sprite_blit_8_to_8", Reg::none, 0x10070ec0, 8, blit_statics_8_to_8},
	{"sprite_blit_8_to_8", Reg::none, 0x10070ecc, 0x10, blit_statics_8_to_8},
	{"sprite_blit_direct_8_to_8", Reg::none, 0x10070e84, 0xc, blit_statics_8_to_8},
	{"sprite_blit_direct_8_to_8", Reg::none, 0x10070e94, 0x1c, blit_statics_8_to_8},
	{"sprite_blit_direct_8_to_8", Reg::none, 0x10070eb4, 4, blit_statics_8_to_8},
	{"sprite_blit_direct_8_to_8", Reg::none, 0x10070ec0, 8, blit_statics_8_to_8},
	{"sprite_blit_direct_8_to_8", Reg::none, 0x10070ecc, 0x10, blit_statics_8_to_8},
	{"sprite_blit_keyed_8_to_8", Reg::none, 0x10070e84, 0xc, blit_statics_8_to_8},
	{"sprite_blit_keyed_8_to_8", Reg::none, 0x10070e94, 0x1c, blit_statics_8_to_8},
	{"sprite_blit_keyed_8_to_8", Reg::none, 0x10070eb4, 8, blit_statics_8_to_8},
	{"sprite_blit_keyed_8_to_8", Reg::none, 0x10070ec0, 8, blit_statics_8_to_8},
	{"sprite_blit_keyed_8_to_8", Reg::none, 0x10070ecc, 0x10, blit_statics_8_to_8},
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
	{"player_unlock_technology", Reg::none, 0x009b7550 + 0x13d8, 4,
	 "the game popup's picture, where the original leaves its own sprite on the stack that is gone as it returns "
	 "and the rewrite drops it (docs/re/departures.md, \"The game popup's picture after its caller\")"},
	{"player_choose_research", Reg::none, 0x009b7550 + 0x13d8, 4,
	 "the game popup's picture, where the original leaves its own sprite on the stack that is gone as it returns "
	 "and the rewrite drops it (docs/re/departures.md, \"The game popup's picture after its caller\")"},
	{"map_renderer_draw_changed", Reg::none, 0x10070e00, 8,
	 "jgl's blitter's statics, the last blit's destination row skip and row width (0x10070e00, 0x10070e04), which "
	 "the copy and the fog of the changed tiles' rectangle leave by its size, which the original takes leftover "
	 "stack into (docs/re/departures.md, \"The map's changed tiles' rectangle\"); on every path of jgl.dll to "
	 "each of their reads a write of them comes first (0x1000af8b and 0x1000af96, of one blit)"},
	{"jgl_surface_construct", Reg::ecx, 0x78, 4,
	 "the serial number of the palette that its DIB section's colours are from, which the original's constructor "
	 "(0x100015f0) leaves as jgl's heap gave it and the rewrite's sets to 0xffffffff, which no palette's serial "
	 "number equals, as the debug heap's 0xcdcdcdcd does not: the palette's constructor and invalidate set 0 and "
	 "its renew 1 to 0xffff (jgl/surface.cpp); its one reader is set_palette (0x10001ca0)"},
	{"civilopedia_section_construct", Reg::ecx, 0x134, 4,
	 "a head's chosen row, which the original's constructor (0x004d5c30) leaves as the heap had it and the "
	 "rewrite's sets to none, -1 (docs/re/departures.md, \"A section's head's chosen row\")"},
	{"campaign_record_read", Reg::none, 4, 4, campaign_last_error, campaign_entry_vtable},
	{"campaign_entries_reset", Reg::none, 4, 4, campaign_last_error, campaign_entry_vtable},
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

constexpr const char* luxury_vector =
	"its original calls the luxuries' list's vector methods (0x00426730, 0x00426990, 0x0041c7b0), which the build "
	"drops as inlined ([libraries.luxury_list_inlined], tools/tester/data/areas.toml) and leaves only a body that "
	"traps; the overrides suite compares it with them copied from the exe";

constexpr Apart apart_table[] = {
	{"mapped_file_close", mapped_view},
	{"luxury_list_construct", luxury_vector},
	{"luxury_list_reset", luxury_vector},
};

// Where the hand-written functions, at other depths than the originals,
// leave other pointers into the frames of their callees: each place with
// its writers and every reader after the writing call returns.
constexpr FramePlace frame_places[] = {
	{FramePlace::Kind::global, 0, 0x00cad39c, 4,
	 "window_handling, the window whose input or paint is being handled, which the input handlers, the controls' "
	 "paints and window_refresh set before they call on: nothing reads it (its 38 references in the exe are stores, "
	 "and hand-written code only writes it)"},
	{FramePlace::Kind::global, 0, 0x00cad3ac, 4,
	 "engine_input_last, the window engine_input_target (0x00608d00) found last: nothing reads it (its one "
	 "reference in the exe is that store, and no hand-written code names it)"},
	{FramePlace::Kind::global, 0, 0x00cc3efc, 4,
	 "file_browser_running, the browser that file_browser_save and _load run: nothing reads it (both references "
	 "in the exe are their stores)"},
	{FramePlace::Kind::global, 0, 0x00cadfb8, 4,
	 "list_box_drawing, the list box drawing its rows (list_box_mouse_down, tagged_list_box_add): its readers, the "
	 "row callbacks file_browser_row_icon (0x0062ac90) and file_window_row_icon (0x004a00f0), test it for null "
	 "only, and it is not null in either run"},
	{FramePlace::Kind::global, 0, 0x00cad408, 4,
	 "focus_lost, the control that last lost the focus (window_focus, window_focus_next, its only writers): "
	 "window_focus_next reads it only after its own store, and file_browser_clicked (0x0062abe0) compares it with "
	 "its browser's text field only where it was written while the browser runs (docs/re/departures.md, \"The file "
	 "browser's lost focus\"). A pointer left then into a callee's frame that is gone is below the frame that holds "
	 "the live field, so it is equal to the field in neither run"},
	{FramePlace::Kind::field, 0x00666224, 0x1c, 4,
	 "a name list's name (NameList, civ3/include/civ3/ui/name_list.h), the string the adds take, often on their "
	 "callers' stacks. Each of name_list_add's 25 calls in the exe sets it just before (0x004eb9c0's three and "
	 "main_screen_cities_popup's a city's name, the hand-written callers their argument or a local), and its reader, the "
	 "list's fill (0x0061b790, named only in the list's vtable), ran in the golden sessions only in the add "
	 "(0x00401317, 0x0040151d). A fill elsewhere would read a stale one only through, as the stack's bytes, which "
	 "the stack audit's poison runs cover (docs/re/stack.md, \"What the reads change\")"},
	{FramePlace::Kind::field, 0x006718a4, 0x1c, 4,
	 "a text list's key (the choice grid's names, civ3/ui/choice_grid.cpp: only choice_grid_construct, 0x006142d0, "
	 "names the vtable), the add's argument: its reader, the list's fill (text_list_fill_item), copies it into "
	 "the item it fills; the add of an item (0x00401bf0), whose callers, the grid's add and popup_picture_set "
	 "(0x00614dbb), set the key just before, is the fill's only caller in the golden sessions (0x00401dd7), and the "
	 "grid's reset frees the items before the next adds"},
	{FramePlace::Kind::field, 0x00666408, 0x578, 4,
	 "a game popup's script text (Popup::script_text), its caller's text that popup_read_script keeps: nothing reads "
	 "it. Hand-written code only writes it, and each of the exe's 56 recompiled reads of a field at 0x578 is of "
	 "another class's object: methods of the classes whose vtables are 0x0066ba10 (the credits), 0x0066b570 (the "
	 "main interface, MainScreen::main_gui), 0x0066c418 (the era splash), 0x0066d380, 0x0066fe08 (the wonder movie) and 0x00670390 (the "
	 "world setup), each in that vtable alone or called on its object, and the demographics, the palace view and "
	 "the victory screen"},
	{FramePlace::Kind::vector, 0, 0x00a28194, 0,
	 "the animator's animations (Animator::animations, civ3/include/civ3/ui/animator.h), up to the storage's end. "
	 "The animations of a strike are on its stack, and animator_queue_animations (0x004efb70) appends pointers to them; "
	 "those left in [first, last) are read only through, by the animator's recompiled code, as the stack's bytes, "
	 "which the stack audit's poison runs cover (docs/re/stack.md, \"What the reads change\"). Those past last, "
	 "which the strikes' clears (last set to first) leave, are read by no one before an append overwrites them: "
	 "the vectors' insert (0x0057aff0) reads only [first, last), the readers (animator_collect_units, "
	 "animator_queue_animations, animator_draw_deaths, animator_forget_unit, the hand-written animator and strikes) "
	 "stop at last, and animator_remove_animation's shift (0x004efa66) reads the slot past last only into the last one, "
	 "which its resize then drops"},
	{FramePlace::Kind::vector, 0, 0x00a281a4, 0,
	 "the animator's battle effects (Animator::battle_effects, battle_effects), up to the storage's end: pointers to the strikes' "
	 "effects on their stacks, which their clears leave past last; as its animations"},
	{FramePlace::Kind::vector, 0, 0x00a281b4, 0,
	 "the animator's battle units (Animator::battle_units, battle_units), up to the storage's end: as its animations"},
};

constexpr const char* leader_order =
	"the order that unit_ai_move_leader (0x0045fed0) passes city_order_turns (0x0045ff66, 0x004600f8) from 8 below "
	"its entry esp and never sets (docs/re/departures.md, \"The great leader's order\"). On an AI's unit the "
	"dispatcher's call of unit_ai_can_sacrifice (0x0046122c) leaves the unit's address there as the order's id and "
	"its return address, 0x00461231, as its kind, which is none of nothing, improvement and unit: the turns are more "
	"than ten, as the rewrite takes them. The call guard and the stack's other leftovers give other orders, so the "
	"original's run gets those two dwords, as the tester's leader worlds do (tools/tester/crates/gen-moves/src/"
	"unit_move.rs, LEADER_ORDER)";

constexpr const char* replay_fills =
	"the pairs that replay_draw_turn (0x0058b900) fills the city tiles' new slots with, from 0x10 and 8 below its "
	"entry esp (0x0058b9b7, 0x0058ba71), which nothing sets and which decide whether those slots count as free "
	"(docs/re/departures.md, \"The replay's new slots for founded cities\"): the original's run gets the rewrite's "
	"free slots, x and y -1, as the tester's replay worlds give them (tools/tester/crates/gen-files/src/replay.rs, "
	"DRAW_FILLS)";

constexpr FrameSet frame_set_table[] = {
	{"unit_ai_move_leader", -8, Reg::ecx, 0, leader_order},
	{"unit_ai_move_leader", -4, Reg::none, 0x00461231, leader_order},
	{"replay_draw_turn", -0x10, Reg::none, 0xffffffff, replay_fills},
	{"replay_draw_turn", -0xc, Reg::none, 0xffffffff, replay_fills},
	{"replay_draw_turn", -8, Reg::none, 0xffffffff, replay_fills},
	{"replay_draw_turn", -4, Reg::none, 0xffffffff, replay_fills},
};

} // namespace

std::span<const Known> known() { return table; }

std::span<const FrameSet> frame_sets() { return frame_set_table; }

bool known_field(const char* function, uint32_t a, const uint8_t* mem) {
	for (const Known& k : table) {
		if (!k.vtable || std::strcmp(k.function, function) != 0) continue;
		for (uint32_t i = 0; i < k.size; ++i) {
			const uint32_t into = static_cast<uint32_t>(k.offset) + i;
			uint32_t v;
			if (a < into) continue;
			std::memcpy(&v, mem + (a - into), 4);
			if (v == k.vtable) return true;
		}
	}
	return false;
}

const FramePlace* frame_place_of(uint32_t a, const uint8_t* mem) {
	const auto rd = [mem](uint32_t at) {
		uint32_t v;
		std::memcpy(&v, mem + at, 4);
		return v;
	};
	for (const FramePlace& p : frame_places) {
		switch (p.kind) {
		case FramePlace::Kind::global:
			if (a - p.at < p.size) return &p;
			break;
		case FramePlace::Kind::field:
			if (a >= p.at && rd(a - p.at) == p.vtable) return &p;
			break;
		case FramePlace::Kind::vector:
			// The header: the allocator's byte, then first, last and end.
			if (a - rd(p.at + 4) < rd(p.at + 12) - rd(p.at + 4)) return &p;
			break;
		}
	}
	return nullptr;
}

std::span<const Apart> apart() { return apart_table; }

} // namespace civ3::shadow
