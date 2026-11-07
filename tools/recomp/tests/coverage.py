"""The coverage floor of the overrides suite (README.md, "Coverage of the
originals"): each hand-written function's tests must reach at least FLOOR
of its original's blocks under Unicorn (report.function_coverage), or the
function fails, unless EXCEPTIONS lists the blocks that no state can reach,
with the reason: then the rest must reach the floor, and a state that
reaches a listed block fails the entry.

A function under the floor has states that miss its original's paths: a
generator that returns early, crashes or never makes the case that a path
reads, which its tests then pass without checking. The fix is the
generator's, not the list's: the list is for paths that no state of the
tester can reach (a path the game reaches only in a session the golden
master covers, an error path that no state can make), each with its
reason."""

from dataclasses import dataclass


# The share of an original's blocks that its function's states must reach.
FLOOR = 0.8


@dataclass(frozen=True)
class Unreachable:
    """The original's blocks (their game addresses, as the recompiler splits
    the function) on the paths that `reason` says no game takes."""
    blocks: tuple[int, ...]
    reason: str

_SMALL_BLOCKS = ("the runtime picks its heap at run time (__heap_select), and on the platform's Windows version it "
                 "picks the process heap: the small-block heaps' paths (__active_heap 2 and 3) never run "
                 "(docs/re/crt.md, \"The heap it chooses\")")
_INLINED_LIST = ("the build inlines the list's seek and item accessors, whose checks for a negative index, a null "
                 "node or cursor and the wrap at the count no list the game keeps takes (its nodes form a circle "
                 "and its index stays in [0, count))")

# The functions that no state can take to the floor, by name (overrides.toml):
# the paths they miss are ones no game takes, each with its reason.
_RACE_RESIZE = ("its only caller is the scenario's reset (0x00594160), which resizes every section to 0; RACE's "
                "reader inlines its own resize (docs/re/bic.md, Sections), so the new array's allocation and "
                "construction never run")
_RACE_LISTS = ("its only callers, one in each of 0x00596340 and 0x0059b4f0 (city names 0x00596362 and 0x0059b50d, "
               "military leaders 0x0059636f and 0x0059b518, scientific leaders 0x0059637c and 0x0059b523), pass a "
               "count of 0 and borrowed 1, the clean-up of a local RACE record and of the records' constructor; the "
               "readers set the lists inline, so the allocation for a count never runs")


EXCEPTIONS: dict[str, Unreachable] = {
    "surface_draw_text_centered": Unreachable(
        (0x005FF0EE, 0x005FF123, 0x005FF145),
        ("its 68 direct calls pass a text they measured first (repne scasb) and its strlen, or less (the text "
         "flows' wrapped lines, the with-font adapters' own callers' strlen): the text is never null and the count "
         "never above the text's length (the two strlen-is-less paths)")),
    "surface_draw_text_centered_at": Unreachable(
        (0x005FF30E, 0x005FF33F, 0x005FF361),
        ("its 48 direct calls pass a text they measured first (repne scasb) and its strlen, or less (the text "
         "flows' wrapped lines, the with-font adapters' own callers' strlen): the text is never null and the count "
         "never above the text's length (the two strlen-is-less paths)")),
    "surface_draw_text_right": Unreachable(
        (0x005FF48E, 0x005FF4BB, 0x005FF4DD),
        ("its 112 direct calls pass a text they measured first (repne scasb) and its strlen, or less (the text "
         "flows' wrapped lines, the with-font adapters' own callers' strlen): the text is never null and the count "
         "never above the text's length (the two strlen-is-less paths)")),
    "surface_draw_text_right_in_width": Unreachable(
        (0x005FF3CE, 0x005FF3FF, 0x005FF421),
        ("its 6 direct calls pass a text they measured first (repne scasb) and its strlen, or less (the text "
         "flows' wrapped lines, the with-font adapters' own callers' strlen): the text is never null and the count "
         "never above the text's length (the two strlen-is-less paths)")),
    "surface_draw_wrapped_text": Unreachable(
        (0x005FF66A, 0x005FF72D),
        ("its 16 direct calls and surface_draw_wrapped_text_with_font pass no line array and no count (push 0): "
         "the stores of the lines' starts and of their count never run")),
    "surface_draw_text": Unreachable(
        (0x005FEF7D, 0x005FEFA9, 0x005FEFCB),
        ("its 231 direct calls pass a text they measured first (repne scasb) and its strlen, or less: the text "
         "flows' wrapped lines and the with-font adapters, which pass their own callers' strlen; so the text is "
         "never null and the count never above the text's length (the two strlen-is-less paths)")),
    "engine_sink_network": Unreachable(
        (0x0063069A,),
        ("its manager, 0x00cccbc8, has no store but the loader's zero and no escaped address: the poll it jumps "
         "to never runs (docs/re/engine-legacy.md, Earlier network and voice managers)")),
    "progress_window_open": Unreachable(
        (0x0062CA9D,),
        ("window_set_rect, which it calls first, makes the window's surface with a jgl surface (window_create); "
         "without one the original reads the rectangle through null: no state the game makes "
         "(docs/re/engine-windows.md, The progress window)")),
    "file_window_title_load": Unreachable(
        (0x0062AE01,),
        ("its first call frees the title and clears 0x00cc3ef8, and nothing between that call and its inlined "
         "second free writes the cell (text_open and text_read_line touch only the reader): the second free "
         "always finds it null (docs/re/engine-legacy.md, Never-made DirectDraw objects)")),
    "file_browser_folder_icon_destroy": Unreachable(
        (0x00628B58,),
        ("the folder icon has one static constructor and one exit callback, which nothing else calls; its bit "
         "1 of 0x00cc3e28 is clear until that single call (docs/re/interface.md, The file browser)")),
    "file_browser_file_icon_destroy": Unreachable(
        (0x00628BB8,),
        ("the file icon has one static constructor and one exit callback, which nothing else calls; its bit "
         "2 of 0x00cc3e28 is clear until that single call (docs/re/interface.md, The file browser)")),
    "file_browser_up_icon_destroy": Unreachable(
        (0x00628C18,),
        ("the up icon has one static constructor and one exit callback, which nothing else calls; its bit "
         "4 of 0x00cc3e28 is clear until that single call (docs/re/interface.md, The file browser)")),
    "sprite_temporary_destroy": Unreachable(
        (0x005F7E4E,),
        ("the scratch surface has one static constructor and one exit callback, which nothing else calls; bit 0 "
         "of 0x00caa840, which nothing else writes, is clear until that single call "
         "(docs/re/engine-drawing.md, Engine statics)")),
    "direct_draw_shutdown": Unreachable(
        (0x0062F2FE,),
        ("no instruction writes 0x00ccca08 but this one's clear, and no code takes its address: the DirectDraw "
         "object is never made (docs/re/engine-legacy.md, Never-made DirectDraw objects)")),
    "direct_draw_release_clipper": Unreachable(
        (0x0062F339, 0x0062F343),
        ("no instruction writes 0x00ccca0c or 0x00ccca10 but the engine end's clears, and no code takes their "
         "addresses: the surface and clipper are never made (docs/re/engine-legacy.md, Never-made DirectDraw "
         "objects)")),
    "file_dialog_set_extension": Unreachable(
        (0x0062E58E, 0x0062E5A8),
        ("its two callers, the Save and Load screens (0x005925d6, 0x00592f6e), pass save_extension, a pointer to "
         "\"SAV\" that no instruction stores to or takes the address of: the extension is never null nor longer "
         "than 3 (docs/re/exe-os.md, 3.6)")),
    "file_browser_add_extension": Unreachable(
        (0x0062962F, 0x00629641, 0x00629667),
        ("its two callers, the Save and Load screens (0x005926af, 0x00593010), each add one extension, \".\" and "
         "save_extension's \"SAV\" in a buffer of their own, to the browser they have just constructed (no "
         "extensions): it never has four, nor is the extension null or longer than four bytes "
         "(docs/re/interface.md, The file browser)")),
    "timer_start_periodic": Unreachable(
        (0x00620671,),
        ("both configuring wrappers start immediately after setting a callback; "
         "the only other caller6258a1 starts the caret configured at623993. "
         "The entry has no function-pointer escape "
         "(docs/re/engine-windows.md, Timers)")),
    "timer_start_window": Unreachable(
        (0x006206F1,),
        ("the configuring wrapper sets the callback immediately before start; "
         "the only other callers60acc0/60f502 follow their own configure_method. "
         "The entry has no function-pointer escape "
         "(docs/re/engine-windows.md, Timers)")),
    "window_destruct": Unreachable(
        (0x00603D67, 0x00603D72, 0x00603D7E, 0x00603D94,
         0x00603D9D, 0x00603DB0, 0x00603DB9, 0x00603DD0),
        ("reset already closes the window and clears its control ring; late Surface "
         "timer flushes cannot refill that base Window: local caret/tooltip callbacks "
         "do not register controls, repeat's74/7c/62c callbacks remain zero and parent "
         "virtuals are base no-ops, while singleton destruction follows jgl release "
         "(docs/re/engine-windows.md, Destruction and timer reentry)")),
    "flc_player_attach": Unreachable(
        (0x005f7c35, 0x005f7c64, 0x005f7c80, 0x005f7c82, 0x005f7c95, 0x005f7cab,
         0x005f7cad, 0x005f7cb5, 0x005f7cc6, 0x005f7cea, 0x005f7d3c, 0x005f7d78, 0x005f7d85),
        "all eight direct callers pass0, or flc_open's flags&2; its four callers pass0, "
        "including404710's fresh private FLC whose constructor clears load_flags before any callback/publication. "
        "Neither address escapes to a callback/vtable (docs/re/engine-drawing.md, FLC cache flags; issue302). "
        "0x005f7d78 and 0x005f7d85, the loop's failed frame and failed decode, are reached only from it"),
    "flc_player_release": Unreachable(
        (0x005f7dad,),
        "the constructor clears cache and only Attach's nonzero-flag arm writes it; all game Attach callers "
        "supply0 (docs/re/engine-drawing.md, FLC cache flags; issue302)"),
    "sprite_draw_scaled": Unreachable(
        (0x005f8169, 0x005f8187),
        "defer_file releases the existing jgl sprite before installing its path; destruction clears the owner pointer. "
        "Capture/create also release first, and copy can only copy an already-live source with no deferred path. "
        "ScaledDraw tests the jgl pointer before the path, so its deferred-file arm cannot run "
        "(docs/re/engine-drawing.md, Deferred scaled sprites)"),
    "timer_callback_tick": Unreachable(
        (0x0062084F,),
        ("selected-timer cell0xcc37cc starts zero and its only code references are "
         "loads6207e9/620846/630650; no address escape, data pointer or containing "
         "object spans it (docs/re/engine-windows.md, Timers)")),
    "region_entry_delete": Unreachable(
        (0x0060EF78, 0x0060EF8A, 0x0060EF93),
        ("entries are constructed only by the array iterators in region_map_grow/reset; "
         "their only deleting virtual calls are the owning map's clear/grow, both passing3. "
         "The scalar-deletion arm has no instance/caller "
         "(docs/re/engine-controls.md, Hit regions)")),
    "list_set_default_text_style": Unreachable(
        (0x0060CB5D,),
        ("the sole caller0x0054ce8c passes EBP, zeroed at0x0054cc38 and never reassigned; "
         "the setter address does not escape, so its invalid style-index path cannot run "
         "(docs/re/engine-controls.md, List text styles)")),

    'sound_is_playing': Unreachable((0x005fa8e4,0x005fa8eb,0x005fa8fd,0x005fa904),
        'Wave Open callers pass only0/0x102/0x506, producing internal flags0/0x20/0x62; no writer sets timed-deferred bit0x10 (docs/re/engine-audio.md, Wave creation modes and retained ownership)'),
    'sound_play': Unreachable((0x005fa715,0x005fa73e,0x005fa74c,0x005fa760),
        'no Wave Open caller requests flag0x80, the only producer of internal timed-deferred bit0x10; the constructor clears it and no field address escapes (docs/re/engine-audio.md, Wave creation modes and retained ownership)'),
    'sound_flags': Unreachable((0x005fad93,0x005fad9a,0x005fada8,0x005fadaf),
        'Wave Open callers0/0x102/0x506 produce only internal modes0/0x20/0x62, excluding internal flags1/8/4/0x10 (docs/re/engine-audio.md, Wave creation modes and retained ownership)'),
    'sound_wave_deferred_load': Unreachable((0x005fab17,0x005fab31,0x005fab38,0x005fab3f,0x005fab46,0x005faba2),
        'explicit unit playback calls DeferredLoad after Configure saves a nonnull name; its only game creation flags0/0x102/0x506 exclude internal modes1/4/8/0x10 (docs/re/engine-audio.md, Wave creation modes and retained ownership)'),
    'sound_object_delete': Unreachable((0x005f9eb9,),
        'all callers delete an object from a successful CreateSound; failed startup owns no sounds, and shutdown deletes before clearing initialized (docs/re/engine-audio.md, Wave creation modes and retained ownership)'),
    'sound_input_device_shutdown': Unreachable((0x005f9a2a,),
        'the static wave-input manager obtains a DLL device only through SoundOpenDevice flag8, but both callers pass2; its inner stays null (docs/re/engine-audio.md, Unused legacy devices)'),
    'text_sprite_first_destroy': Unreachable((0x0061c718,),
        'the first text sprite has one CRT startup initializer and one atexit registration; its own bit1 is clear until its single destructor call (docs/re/engine-text.md, Static text sprites)'),
    'text_sprite_third_destroy': Unreachable((0x0061c778,),
        'the third text sprite has one CRT startup initializer and one atexit registration; its own bit2 is clear until its single destructor call (docs/re/engine-text.md, Static text sprites)'),
    'text_sprite_second_destroy': Unreachable((0x0061c7d8,),
        'the second text sprite has one CRT startup initializer and one atexit registration; its own bit4 is clear until its single destructor call (docs/re/engine-text.md, Static text sprites)'),
    'name_list_add_first': Unreachable((0x0061b8b0, 0x0061b8bf, 0x0061b8c3, 0x0061b8cf, 0x0061b904, 0x0061b90f, 0x0061b913, 0x0061b91f),
        'the inlined seeks by index take the loop index, 1 to count-1, and the counter modulo the count, from count down to 2: neither is negative, so the seek back from the end never runs (docs/re/engine-controls.md, The name list add at the front)'),
    'check_box_draw_row': Unreachable((0x0061e7ba, 0x0061e7d1, 0x0061e7e0, 0x0061e7e4, 0x0061e808, 0x0061e80c, 0x0061e816,
                                       0x0061e824, 0x0061e826, 0x0061e838, 0x0061eb67, 0x0061eb6b, 0x0061eb76, 0x0061eb78,
                                       0x0061eb89, 0x0061eba4, 0x0061ebb5, 0x0061ebe1, 0x0061ebfb, 0x0061ec08, 0x0061ec2a,
                                       0x0061ec34, 0x0061e93f, 0x0061ec71, 0x0061eca6),
        "a check box's rows' lines (their items' word at +8) are 0: its add (check_box_set_text, 0x0061e130) stages 0 "
        "for them, the list box's add (0x00618a10) too, and only the radio list's measure (0x0061c9b0) sets them, in "
        "the popup's choices' shared rows only where their kind is the radio list's, whose prepares empty the rows; so "
        "the rows above taller than one line and the one-line text never run. The rest are " + _INLINED_LIST
        + " (docs/re/engine-controls.md, The radio list's and the check box's drawing)"),
    'context_menu_measure': Unreachable((0x0061b1db, 0x0061b1e7, 0x0061b1f8),
        'its only caller, context_menu_add_item (0x0061a09e), passes the text it rejected at 0x00619e9e when null, and no data holds its address: the measure of every slot for no text is never asked for (docs/re/engine-controls.md, The context menu)'),
    'check_box_paint': Unreachable((0x0061f02c, 0x0061f04d),
        'the compiler tests the box (`this` less 0x20) for null before it takes its form and its surface, as for a cast of a pointer that may be null; `this` is a form at +0x20 of a box the vtable thunks reach, never at 0x20, so the box is never null (docs/re/engine-controls.md, The check box\'s form)'),
    'picker_draw_field': Unreachable((0x00621830,),
        'the compiler tests the field (the picker plus 0x215c) for null before it takes its surface, as for a cast of a pointer that may be null; the picker is an object of its own, never at -0x215c, so the field is never null (docs/re/engine-controls.md, The picker\'s methods)'),
    'engine_check_box_sprite_first_destroy': Unreachable((0x0061dd68,),
        'the first check box sprite has one CRT startup initializer and one atexit registration; its own bit1 is clear until its single destructor call (docs/re/engine-text.md, Static text sprites)'),
    'engine_check_box_sprite_second_destroy': Unreachable((0x0061ddc8,),
        'the second check box sprite has one CRT startup initializer and one atexit registration; its own bit2 is clear until its single destructor call (docs/re/engine-text.md, Static text sprites)'),
    'engine_check_box_sprite_third_destroy': Unreachable((0x0061de28,),
        'the third check box sprite has one CRT startup initializer and one atexit registration; its own bit4 is clear until its single destructor call (docs/re/engine-text.md, Static text sprites)'),
    'feedback_initialize': Unreachable((0x0060baee,0x0060bb2a,0x0060bb47,0x0060bb51,0x0060bb53,0x0060bb80,0x0060bb96),
        'platform::feedback::create_device always returns null; project starts zero, its only nonzero writer0x60bb53 is behind that capability test, and its cell does not escape (docs/re/engine-audio.md, Optional IFC force feedback)'),
    'feedback_shutdown': Unreachable((0x0060bcda,0x0060bd01),
        'IFC factory returns null, so both device and project remain zero; shutdown only clears them (docs/re/engine-audio.md, Optional IFC force feedback)'),
    'play_named_sound': Unreachable((0x0060bd29,0x0060bd47),
        'the IFC project remains zero because the fixed platform factory returns null; its cell never escapes (docs/re/engine-audio.md, Optional IFC force feedback)'),
    'feedback_stop': Unreachable((0x0060bd69,0x0060bd7e),
        'the IFC project remains zero because the fixed platform factory returns null; its cell never escapes (docs/re/engine-audio.md, Optional IFC force feedback)'),
    'sound_set_type': Unreachable((0x005fa013,0x005fa022,0x005fa04f,0x005fa05e,0x005fa067),
        'Wave constructor0x5fa5c0 passes1 and AMB constructor0x5fba60 passes5; the only other caller is VoiceRx constructor0x5fbb90, behind the permanently-zero legacy voice manager. No sound invokes SetType virtually (docs/re/engine-audio.md, Unused legacy devices)'),
    'sound_mixer_disabled': Unreachable((0x005f9509,),
        'the direct preferences calls pass channels0/1. Play and stream Play first require channel<16; Wave construction/removal uses16 and MixerAdd is the sole live-channel writer, with callers0/1 (docs/re/engine-audio.md, Channels and proxies)'),
    'sound_mixer_paused': Unreachable((0x005f9539,),
        'the direct preferences calls pass channels0/1. Play and stream Play first require channel<16; Wave construction/removal uses16 and MixerAdd is the sole live-channel writer, with callers0/1 (docs/re/engine-audio.md, Channels and proxies)'),
    'sound_mixer_unpause': Unreachable((0x005f9459,),
        'the direct preferences calls pass channels0/1. Play and stream Play first require channel<16; Wave construction/removal uses16 and MixerAdd is the sole live-channel writer, with callers0/1 (docs/re/engine-audio.md, Channels and proxies)'),
    'sound_timer_initialize': Unreachable((0x005f9e59,),
        'its only caller0x5f9c60 runs after successful open_library; that success requires a nonzero module and every exported ordinal (docs/re/engine-audio.md, Channels and proxies)'),
    'sound_version': Unreachable((0x005f9e79,),
        'its only caller0x5f9dd4 runs after a nonnull LoadLibrary and all eleven nonnull ordinals; the module cannot be unloaded during this synchronous loader (docs/re/engine-audio.md, Channels and proxies)'),
    'sound_library_load': Unreachable((0x005f9d9f,0x005f9de5,0x005f9dfc),
        'the shared module loader resolves the linked sound.dll and all its eleven ordinals; that interface has fixed version0x05000d01 (docs/re/engine-audio.md, Channels and proxies)'),
    'sound_set_pan': Unreachable((0x005fa599,0x005fa5a5),
        'the sole direct caller0x4d7f11 passes rand()%127-63 (rand returns0..32767). Other stored pan values start at0 and pass through this setter, and no other proxy SetPan virtual slot is invoked (docs/re/engine-audio.md, Channels and proxies)'),

    "palette_list_destruct": Unreachable(
        (0x005FC2EB, 0x005FC2F4, 0x005FC30C, 0x005FC319, 0x005FC326, 0x005FC335, 0x005FC343),
        ("the derived destructor clears head/count at0x005fc2b9 before entering its base destructor; "
         "if head started null it remains null. The base clear loop therefore never runs "
         "(docs/re/engine-drawing.md, Palettes and their list)")),
    "surface_pixel_address": Unreachable(
        (0x00600B47, 0x00600B66, 0x00600B97, 0x00600BD3, 0x00600C01, 0x00600C32, 0x00600C63),
        ("its only caller surface_get_pixel(0x00600340) rejects an absent surface and negative coordinates "
         "before0x0060038b; jgl geometry/lock getters do not remove the surface. Its address does not escape, "
         "so all null-surface getter fallbacks are unreachable (docs/re/engine-drawing.md, Surfaces)")),
    "font_create": Unreachable(
        (0x0062B66C,),
        ("its remaining caller fonts_initialize(0x0062b920) passes the nonnull Times New Roman static "
         "name; font_table_create's only caller always supplies a file, so its system-font branch cannot "
         "call this with a null name (docs/re/engine-drawing.md, Fonts)")),
    "font_create_file": Unreachable(
        (0x0062B6FD,),
        ("its only caller font_table_create(0x0062bbb0) receives the nonnull LSANS.TTF/Lucida Sans "
         "constants from0x0054d3e0, so neither null argument can occur (docs/re/engine-drawing.md, Fonts)")),
    "font_table_create": Unreachable(
        (0x0062BBD4, 0x0062BC98),
        ("its only direct caller 0x0054d3e0 passes nonnull LSANS.TTF/Lucida Sans and sizes6..42 step1; "
         "the function address does not escape, so neither zero-step nor system-font creation runs "
         "(docs/re/engine-drawing.md, Fonts)")),

    "opengl_init": Unreachable(
        (0x0062B271, 0x0062B290, 0x0062B2D4, 0x0062B319, 0x0062B332,
         0x0062B357, 0x0062B35B, 0x0062B369, 0x0062B36D, 0x0062B374, 0x0062B382, 0x0062B386),
        ("the shared graphics backend always chooses/sets the format of a valid 16-bit top-down DIB and "
         "binds the context it just created; GetDC does not remove its surface, so the later null-surface "
         "fallbacks cannot run; GetVersionExA reports NT and the constructor sets the NT projection flag, "
         "so the Win9x projection cannot run (docs/re/engine-drawing.md, Line contexts)")),

    "text_param_int": Unreachable(
        (0x0061C58B,),
        ("all direct callers pass slots 0 through 14; register-passed slots trace to constants 0 or 1, "
         "and the function address does not escape (docs/re/engine-text.md, Integer setter slot bound)")),

    "engine_poll_movies": Unreachable(
        (0x0063A5AC,),
        ("the AVI list count at 0x00ccd788 starts zero, has no writer or escaped address, and "
         "is read only by this poller; its neighboring GameSpy storage belongs to the removed SDK "
         "(docs/re/engine-legacy.md, AVI polling)")),

    "fighter_missile_bombard": Unreachable(
        (0x004A2C42, 0x004A2C4E, 0x004A2C61, 0x004A2C6E, 0x004A2C97, 0x004A2C9C, 0x004A2C9F,
         0x004A2CA6, 0x004A2CB7, 0x004A2CBC, 0x004A2CC4, 0x004A2CD0, 0x004A2CE0, 0x004A2CEA,
         0x004A2CF1, 0x004A2D6A, 0x004A2D6E, 0x004A2DCA, 0x004A2DCE, 0x004A2DDA, 0x004A2DE2,
         0x004A2E40, 0x004A2E51, 0x004A2E62),
        ("the branch at 0x004a2c3a requires fighter_odds (0x004a0ed0, called at 0x004a2be6) to "
         "return 0; every non-trapping return of fighter_odds clamps its result to 1..1023 "
         "(0x004a11c6..0x004a11df), so this duplicate death/animation path runs in no game")),
    "prefs_read_int": Unreachable(
        (0x00585B56, 0x00585B61, 0x00585B6B),
        ("its flag to take the default without asking the file is 0 at all 68 of its call sites: the "
         "paths with it set run in no game")),
    "prefs_read_string": Unreachable(
        (0x00585A39, 0x00585A43, 0x00585A4D),
        ("its flag to take the default without asking the file is 0 at all 20 of its call sites "
         "(0x005501b6 and 0x00592f20 push it after xor eax, eax): the paths with it set run in "
         "no game")),
    "prefs_read_setup": Unreachable(
        (0x00585C1F, 0x00585C2A, 0x00585C34, 0x00585CBD, 0x00585CC8, 0x00585CD2, 0x00585D5B, 0x00585D66,
         0x00585D70, 0x00585EE8, 0x00585EF3, 0x00585EFD, 0x00585F9B, 0x00585FA6, 0x00585FB0, 0x00586048,
         0x00586053, 0x0058605D, 0x005860E9, 0x005860F4, 0x005860FE, 0x00586187, 0x00586192, 0x0058619C,
         0x00586225, 0x00586230, 0x0058623A, 0x005862C3, 0x005862CE, 0x005862D8, 0x00586361, 0x0058636C,
         0x00586376, 0x005863FF, 0x0058640A, 0x00586414, 0x0058649D, 0x005864A8, 0x005864B2, 0x0058653B,
         0x00586546, 0x00586550, 0x005865DC, 0x005865E7, 0x005865F1, 0x0058667D, 0x00586688, 0x00586692,
         0x0058671E, 0x00586729, 0x00586733, 0x00586890, 0x0058689B, 0x005868A5, 0x0058693A, 0x00586945,
         0x0058694F, 0x005869D8, 0x005869E3, 0x005869ED, 0x00586B9E, 0x00586BA3, 0x00586BAD),
        ("every call (0x00471024, 0x004868c8, 0x004c8db4, 0x0054f64b, 0x0054f76c) passes reset 0: "
         "the defaults' paths of a reset run in no game")),
    "fflush": Unreachable(
        (0x0064C53D,),
        ("its one caller is the BIQ writer (0x00597745 in 0x00597070), which passes the stream it opened, having "
         "returned where the open failed (0x005970b2, its test of fopen's result), so the flush of every stream for "
         "none (_flsall) runs in no game")),
    "map_reset_terrain": Unreachable(
        (0x005EB457, 0x005EB45F, 0x005EB466, 0x005EB475, 0x005EB484, 0x005EB493, 0x005EB497, 0x005EB49E,
         0x005EB4A5, 0x005EB4AC, 0x005EB4B3, 0x005EB4BA, 0x005EB4BF, 0x005EB4F6, 0x005EB507, 0x005EB534),
        ("its one caller is the map's generation (0x005eb58a), which passes ocean (13) and no renumbering: it is "
         "slot 0x78 of the map's vtable and its base's (0x00670120, 0x006707d0) and no function's address else, "
         "and of the code's 45 calls through a slot 0x78 every other one is a tile's or another class's, so the "
         "other terrains (14 to 23's jump table) and the renumbering run in no game (docs/re/map.md, "
         "reset_terrain)")),
    "unit_read": Unreachable(
        (0x005CD0D1, 0x005CD0D5, 0x005CD0D9, 0x005CD0E1, 0x005CD0E9, 0x005CD0F0),
        ("the load reads each UNIT record into a new unit (docs/re/units.md, the UNIT record), whose "
         "escorters are the ten free slots its constructor gives: the loop that lets go of the units "
         "they list (0x005cd0d1) runs in no game")),
    "biq_leader_set_start_unit_count": Unreachable(
        (0x005E4AE5, 0x005E4AFD, 0x005E4B00),
        ("its four calls (the destructor's at 0x0040357e, and 0x00599ed0) pass 0, and no table holds its address: "
         "the allocation of a count's starting units runs in no game (the reader allocates them itself)")),
    "biq_leader_set_start_tech_count": Unreachable(
        (0x005E4A05, 0x005E4A1D),
        ("its two calls (the destructor's at 0x00403575, and 0x00599ec5) pass 0, and no table holds its address: "
         "the allocation of a count's starting techs runs in no game (the reader allocates them itself)")),
    "player_add_airbase": Unreachable(
        (0x00566DB7, 0x00566DBB, 0x00566DC3, 0x00566DCB, 0x00566DD2, 0x00566DD9, 0x00566DEF, 0x00566DF8,
         0x00566E08, 0x00566E11, 0x00566E1D, 0x00566E27, 0x00566E34, 0x00566E4B, 0x00566E55, 0x00566E6A,
         0x00566E70, 0x00566E74, 0x00566E7B, 0x00566E81, 0x00566EA9, 0x00566EAF, 0x00566EB6, 0x00566ECD,
         0x00566ED1, 0x00566EF6, 0x00566EFB, 0x00566F01, 0x00566F08, 0x00566F0F, 0x00566F17, 0x00566F28,
         0x00566FC5, 0x00566FD8, 0x00567005),
        ("both of its callers (0x005b37b8, 0x005d254f) pass -1 for a new airbase: the paths for "
         "an airbase of a given id run in no game; nor does operator new's null result, after "
         "which it returns 0 (out of memory)")),
    "player_add_radar_tower": Unreachable(
        (0x005670E7, 0x005670EB, 0x005670F3, 0x005670FB, 0x00567106, 0x0056711C, 0x00567125, 0x00567135,
         0x0056713E, 0x0056714A, 0x00567154, 0x00567161, 0x00567178, 0x00567182, 0x00567197, 0x0056719D,
         0x005671A1, 0x005671A8, 0x005671AE, 0x005671D6, 0x005671DC, 0x005671E3, 0x005671FA, 0x005671FE,
         0x00567223, 0x00567228, 0x0056722E, 0x00567235, 0x0056723C, 0x00567244, 0x00567255, 0x005672F2,
         0x00567305),
        ("both of its callers (0x005b3866, 0x005d258a) pass -1 for a new radar tower: the paths of the id list's "
         "insertion at a given id run in no game; nor does operator new's null result (out of memory)")),
    "player_add_outpost": Unreachable(
        (0x00567404, 0x00567408, 0x00567410, 0x00567418, 0x00567423, 0x00567439, 0x00567442, 0x00567452,
         0x0056745B, 0x00567467, 0x00567471, 0x0056747E, 0x00567495, 0x0056749F, 0x005674B4, 0x005674BA,
         0x005674BE, 0x005674C5, 0x005674CB, 0x005674F3, 0x005674F9, 0x00567500, 0x00567517, 0x0056751B,
         0x00567540, 0x00567545, 0x0056754B, 0x00567552, 0x00567559, 0x00567561, 0x00567572, 0x0056760F,
         0x00567622),
        ("both of its callers (0x005b3916, 0x005d25c5) pass -1 for a new outpost: the paths of the id list's "
         "insertion at a given id run in no game; nor does operator new's null result (out of memory)")),
    "_findclose": Unreachable(
        (0x0064C282,),
        ("its one caller (0x00593ac0) closes the search that _findfirst returned, which it compared with -1: "
         "FindClose's failure, and the error it sets, run in no game")),
    "list_part_prepare": Unreachable(
        (0x0060C3C3, 0x0060C3CC, 0x0060C3E4, 0x0060C3F3, 0x0060C400, 0x0060C40E, 0x0060C41C, 0x0060C420,
         0x0060C43C, 0x0060C445, 0x0060C45D, 0x0060C46A, 0x0060C477, 0x0060C486, 0x0060C494),
        ("the name list's clear is inlined three times: the first (0x0060c31d) leaves the first node null "
         "(0x0060c389), and nothing between it and the second (0x0060c3be) or the third (0x0060c437) adds a "
         "row (arena_resize touches only the arena), so their loops over the rows never run")),
    "scroll_bar_thumb_rect": Unreachable(
        (0x0060E157, 0x0060E173, 0x0060E195, 0x0060E1EA, 0x0060E261, 0x0060E277, 0x0060E295, 0x0060E2BB,
         0x0060E2DB, 0x0060E301, 0x0060E32C, 0x0060E352, 0x0060E375, 0x0060E3A3, 0x0060E3BC, 0x0060E3D2,
         0x0060E3F0, 0x0060E41A, 0x0060E43A, 0x0060E460, 0x0060E48B, 0x0060E4B5, 0x0060E4D5, 0x0060E4FB),
        ("its bar's jgl surface (+0x278) is the one window_create gives it (0x0060cf89), and only a made bar gets input or draws (a failed creation returns before it opens, 0x0060cf90): the paths of no surface run in no game")),
    "choice_grid_construct": Unreachable(
        (0x00614304,),
        ("its one caller, popup_choices_construct, makes it a part of the choices and passes 0 for a "
         "complete object (0x0061920e): the construction of its virtual bases runs in no game")),
    "popup_15e8_destruct": Unreachable(
        (0x006146E0, 0x006146EB, 0x006146EC, 0x00614704, 0x00614714, 0x00614721, 0x0061472F, 0x00614745, 0x00614746),
        ("the reset it calls first (0x006146b7) clears the pictures' list (0x00614816), so the list's own "
         "destructor's inlined clear finds no node")),
    "popup_picture_set": Unreachable(
        (0x00614DC4, 0x00614E02),
        ("the lists' adds fail only when operator new finds no memory (out of memory), which no game reaches "
         "(as button_create's)")),
    "popup_draw_text": Unreachable(
        (0x00613C66, 0x00613C6A, 0x00613C78, 0x00613C80, 0x00613C87, 0x00613C91, 0x00613C93, 0x00613CC1,
         0x00613CD4, 0x00613D1E, 0x00613D2C, 0x00613D36, 0x00613D38, 0x00613D42, 0x00613D56, 0x00613D60,
         0x00613D62, 0x00613D6C, 0x00613D73, 0x00613D81, 0x00613D89, 0x00613D9D, 0x00613DAB, 0x00613DB3,
         0x00613E4D, 0x00613E8B),
        ("the popup's +0x13e0 and +0x13e4 (the tiled sprite and the centred one) come only from popup_13dc's "
         "second and third words, which no code writes (the constructor 0x0060fa74 and the reset 0x00610421 "
         "only read them); its draw hook (+0x2040) only from the constructor's and the reset's 0 (0x0060fc32, "
         "0x00610332); its frame is itself or the script reader's non-null frame (0x00610ed0); and its window, "
         "which popup_show makes before it calls this slot, has its jgl surface (surface_init fails otherwise, "
         "and popup_show returns its error, 0x006021b4)")),
    "button_create": Unreachable(
        (0x0060B066, 0x0060B098),
        ("every caller makes the button in its window, its parent (the 8707 recorded calls all give "
         "one): the null parent's error 3 runs in no game (docs/re/interface.md, button_create); nor does the failed "
         "allocation of its text's copy, error 4 (out of memory)")),
    "_sopen": Unreachable(
        (0x00654F4D, 0x00654FC5, 0x00654FCE, 0x00654FD7, 0x00655020, 0x00655028, 0x00655030, 0x00655034,
         0x0065504E, 0x00655057, 0x0065507A, 0x00655081, 0x00655090, 0x00655096, 0x006550A2, 0x0065510E,
         0x0065511C, 0x00655127),
        ("its one caller (_openfile, 0x00651c44, fopen's) passes the sharing _SH_DENYNO (0x40), the "
         "permission 0x1a4 and the open flags of the game's fopen modes (r, rt, rb, a, a+ and wb: 0, 0x4000, "
         "0x8000, 0x109, 0x10a and 0x8301, so no _O_NOINHERIT, _O_TEMPORARY, _O_SHORT_LIVED, _O_SEQUENTIAL or "
         "_O_RANDOM), with _fmode and _umaskval 0: the C "
         "runtime's paths of the other sharings, permissions and flags run in no game; and a file CreateFileA "
         "opened is a disk file to the platform's GetFileType (hle/src/k32_file.cpp), so its unknown, "
         "character and pipe types never come back")),
    "unit_type_has_ability": Unreachable(
        (0x005E4F0E,),
        ("every caller asks for an ability below 31: the constants of its 150-odd calls and of "
         "the unit's has_ability (0x005bc8b0), which passes its own on, and the general tile "
         "search's filter, its object's +0x18 (0x00a46958), which only the object's static "
         "initialiser sets, to 0 (0x0052bdd1): the path of an ability from 32 runs in no game")),
    "scenario_resize_civilizations": Unreachable(
        (0x0059C1A4, 0x0059C1CC, 0x0059C1E7),
        (_RACE_RESIZE)),
    "biq_civilization_set_city_names": Unreachable(
        (0x005E5DDF, 0x005E5DE7, 0x005E5E04),
        (_RACE_LISTS)),
    "biq_civilization_set_military_leaders": Unreachable(
        (0x005E5E3F, 0x005E5E47, 0x005E5E61),
        (_RACE_LISTS)),
    "biq_civilization_set_scientific_leaders": Unreachable(
        (0x005E5EA5, 0x005E5EAD, 0x005E5ECA),
        (_RACE_LISTS)),
    "_set_osfhnd": Unreachable(
        (0x006522F1, 0x006522F6, 0x006522F9, 0x006522FC, 0x00652301, 0x00652306, 0x00652309),
        ("its mirroring of handles 0 to 2 to SetStdHandle is a console program's only (__app_type "
         "1); the game is a GUI program (docs/re/crt.md, \"Not used, or not by the game\")")),
    "_free_osfhnd": Unreachable(
        (0x0065236F, 0x00652375, 0x00652378, 0x0065237B, 0x00652380, 0x00652385, 0x00652388),
        ("its clearing of handles 0 to 2 with SetStdHandle is a console program's only (__app_type "
         "1); the game is a GUI program (docs/re/crt.md, \"Not used, or not by the game\")")),
    "sprintf": Unreachable(
        (0x0064A571,),
        ("the string's count starts at 0x7FFFFFFF: _flsbuf runs only after 2 GiB of output")),
    "realloc": Unreachable(
        (0x0064B555, 0x0064B561, 0x0064B57E, 0x0064B586, 0x0064B595, 0x0064B59A, 0x0064B5A8, 0x0064B5B3,
         0x0064B5B5, 0x0064B5D2, 0x0064B5D7, 0x0064B5DB, 0x0064B5E1, 0x0064B5FF, 0x0064B60A, 0x0064B60C,
         0x0064B622, 0x0064B630, 0x0064B634, 0x0064B637, 0x0064B652, 0x0064B65D, 0x0064B669, 0x0064B678,
         0x0064B697, 0x0064B69C, 0x0064B6A0, 0x0064B6A8, 0x0064B6AB, 0x0064B6AE, 0x0064B6BA, 0x0064B6E7,
         0x0064B6EF, 0x0064B708, 0x0064B710, 0x0064B71E, 0x0064B72B, 0x0064B72D, 0x0064B748, 0x0064B74B,
         0x0064B751, 0x0064B767, 0x0064B774, 0x0064B776, 0x0064B791, 0x0064B7A4, 0x0064B7AD, 0x0064B7B4,
         0x0064B7BC, 0x0064B7CB, 0x0064B7E9),
        _SMALL_BLOCKS + ("; and the size-0 blocks before HeapAlloc and HeapReAlloc are dead, as realloc "
         "frees and returns at a size of 0 on entry")),
    "free": Unreachable(
        (0x00649EF6, 0x00649F10, 0x00649F19, 0x00649F36, 0x00649F5D, 0x00649F6C, 0x00649F79, 0x00649F7B),
        _SMALL_BLOCKS),
    "_msize": Unreachable(
        (0x0064F71D, 0x0064F73A, 0x0064F745, 0x0064F748, 0x0064F768, 0x0064F791, 0x0064F79C, 0x0064F79F,
         0x0064F7AC),
        _SMALL_BLOCKS),
    "calloc": Unreachable(
        (0x00653893, 0x0065389E, 0x006538C1, 0x006538D9, 0x006538E1, 0x0065390D, 0x0065390E),
        _SMALL_BLOCKS),
    "_heap_init": Unreachable(
        (0x0064E3F4, 0x0064E406, 0x0064E40B, 0x0064E40F),
        _SMALL_BLOCKS),
    "name_list_sort": Unreachable(
        (0x0061B9B9, 0x0061B9C4, 0x0061B9C8, 0x0061B9D4, 0x0061B9FE, 0x0061BA3B, 0x0061BA55, 0x0061BA5C,
         0x0061BAA5, 0x0061BABF, 0x0061BAC6, 0x0061BAED),
        _INLINED_LIST),
    "list_box_find": Unreachable(
        (0x00618958, 0x0061895F, 0x006189BE, 0x006189C9, 0x006189CD, 0x006189D9),
        _INLINED_LIST + ("; a negative saved index is restored only if the cursor's index was negative, "
         "which the constructor and the seeks never leave")),
    "biq_civilization_base_construct": Unreachable(
        (0x005E5D00, 0x005E5D05, 0x005E5D1E, 0x005E5D23, 0x005E5D3F, 0x005E5D44),
        (
        "the inlined setters free the three name lists only if they are set, and the constructor has just cleared "
        "them")),
    "player_base_construct": Unreachable(
        (0x00558EC3, 0x00558ED8, 0x00558EF5, 0x00558F0A),
        (
        "the loops that free the nodes of the lists at +0x1cd0 and +0x1ed0 run on lists the constructor has just "
        "made empty")),
    "scenario_record_write": Unreachable(
        (0x0059A428,),
        ("dataio_write fails only on an empty block, and set_block has just set a "
         "fixed block")),
    "int_list_reset": Unreachable(
        (0x005E4B50, 0x005E4B51, 0x005E4B5F),
        ("an inlined erase copies the empty range [end, end): its copy loop never runs")),
    "terrain_construct": Unreachable(
        (0x005E8B76, 0x005E8B7A),
        ("the inlined array reset frees its buffer only if it is set, and the "
         "constructor has just cleared it")),
    "noise_map_at": Unreachable(
        (0x005E2245, 0x005E2250),
        ("the clamps of the interpolated value below 0 and above 255: the bilinear weights "
         "of a map's tile keep it in 0..255")),
    "map_make_regions": Unreachable(
        (0x005EDF65, 0x005EDF79, 0x005EDF7B, 0x005EDF7F, 0x005EDF92, 0x005EDFEA, 0x005EE005, 0x005EE056,
         0x005EE05E, 0x005EE06E, 0x005EE073, 0x005EE097, 0x005EE09B, 0x005EE0A5, 0x005EE0AF, 0x005EE0B1,
         0x005EE0B3, 0x005EE0C0, 0x005EE0C4, 0x005EE0CE, 0x005EE0D8, 0x005EE0DA, 0x005EE0DC, 0x005EE0ED,
         0x005EE0F5, 0x005EE0F9, 0x005EE101, 0x005EE13F, 0x005EE162, 0x005EE17F, 0x005EE181, 0x005EE1B0,
         0x005EE1C3, 0x005EE1CF, 0x005EE1E1, 0x005EE235, 0x005EE250, 0x005EE29F, 0x005EE2A7, 0x005EE2B7,
         0x005EE2BC, 0x005EE2EF, 0x005EE2F3, 0x005EE2FD, 0x005EE307, 0x005EE309, 0x005EE30B, 0x005EE317,
         0x005EE31B, 0x005EE325, 0x005EE32F, 0x005EE331, 0x005EE333, 0x005EE344, 0x005EE34C, 0x005EE350,
         0x005EE358, 0x005EE397, 0x005EE3BA, 0x005EE3D7, 0x005EE3DF, 0x005EE3F2, 0x005EE3F4, 0x005EE428),
        ("joining a neighbour's region needs a landmass with 0xffff regions or more, which no map "
         "holds (the function counts only regions with tiles)")),
    "campaign_record_reload": Unreachable(
        (0x004A9618, 0x004A9622),
        "the truncation to 10 entries runs on a vector that has just been emptied"),
    "replay_construct": Unreachable(
        (0x0058B1CE,),
        ("the null result of operator new, after which the original writes through it (a state the "
         "original does not run to its end)")),
}


def exceptions() -> dict[str, Unreachable]:
    """EXCEPTIONS, by function."""
    return dict(EXCEPTIONS)


def share(reached: int, blocks: set[int], missed: set[int], entry: Unreachable) -> float:
    """The share of a function's blocks but those `entry` excuses that its
    states reach (`reached` of `blocks`, all but `missed`)."""
    excused = set(entry.blocks) & blocks
    rest = len(blocks) - len(excused)
    return (reached - len(excused - missed)) / rest if rest else 1.0


from .coverage_windows import EXCEPTIONS as _WINDOW_EXCEPTIONS  # noqa: E402
EXCEPTIONS |= _WINDOW_EXCEPTIONS
from .coverage_controls import EXCEPTIONS as _CONTROL_EXCEPTIONS  # noqa: E402
EXCEPTIONS |= _CONTROL_EXCEPTIONS
