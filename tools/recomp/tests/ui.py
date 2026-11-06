"""The interface's objects, for the overrides suite's states (gen_overrides.py;
civ3/ui/, docs/re/interface.md): popups with their text's list and their
list of choices.

Kinds (README.md, "overrides"):

- popup-texts: a popup (ecx) of random bytes, as far as its text's list
  (0x1448 bytes), whose list (at 0x1418) is a name list as its constructor
  leaves it, empty or with a few lines, as the scenario list's are
  (scenario_list.constructed, nodes), with the name lists' vtable of
  copies (the global name_list_vtable's slist-vtable);
- popup-choices: a popup's list of choices (popup_choices, ecx): random
  bytes, its vbtable, the class's (CHOICES_VBTABLE), whose third entry
  gives its second virtual base inside it, and its kind at 0x204: each kind that popup_add_choice tells apart and a
  few that it takes none of;
- popup-object: a popup (ecx) of random bytes, as its constructor finds
  the memory, whose list of choices has a vbtable as popup-choices', which
  the members' constructors (stubs) would have set;
- context-menu: a context menu (ecx) of random bytes but its vtable (its
  modal loop menu_run, which chooses an item from the queue, and its
  release of the input), its jgl surface (none now and then) with its
  width and height from the queue, its style, parent and owner, null or
  not, and its items: none, a few, all but one or all of its 256 slots
  used, each with a short text, a distinct id and its flags, the rest free
  (an id of -1) but in an edge state where none is, its counts, sizes and
  whether it is to be laid out anew;
- popup-show: a popup (ecx) as it is shown: random bytes but its vtable
  (callbacks at the slots popup_show calls), its OK and Cancel buttons'
  vtables, its jgl surface, its frame (itself, or a form with its jgl
  surface, style and rectangle), its choices' buttons of an earlier
  showing (with vtables of callbacks), its fonts and its buttons' (the font
  table's, font), its owner (none, or an object whose modal loop is a
  callback), its flags, its picture and the OK and Cancel buttons' (none,
  or sprites with their sizes, all three or some), its texts and
  tooltips (none, or strings of the heap), its choices' list (its kind, the
  counts of its lines and buttons, its two virtual bases, the first's
  vtable a callback's), the hook of its choices (none, or a callback), and
  its list of the choices' buttons' names (none to three, scenario_list's);
- game-popup: the game's popup form (ecx): random bytes but its vtable's
  slot 0x184 (a callback), its flags (not now or not), its texts' list
  (none to three lines, scenario_list's), its choices' list's first base
  inside it, whether it has an advisor and is centred, its advisor (0 to
  5, or 6 for none) and mood (0 to 3), and its head's vtable's slots 4
  and 0x128 (callbacks);
- name-list: a name list (ecx) as the controls keep theirs: none to six
  nodes (scenario_list's) of names that sort in any order, some equal
  but for their case, its cursor anywhere on them, its staged name none or
  a string and its arena none;
- name-list-memory: a name list's memory before its constructor: random
  bytes but its vbtable, which a derived class's constructor sets before
  it calls the list's without its complete flag;
- text-field: a text field (ecx) of random bytes but its vtable's redraw
  (a callback), its buffer (none, or 0x40 bytes holding a string) and its
  length, from none to more than the buffer's strings; text-field-made,
  the same with its buffer always, as a field that is shown has one;
- control-list: a window's list of controls (ecx): none to three nodes in
  a circle, whose controls are 0x11 on, its cursor on any of them;
- list-box: a list box (ecx) as the game makes one, random bytes but its
  vbtable, which places its form at 0x64 and its list's part at 0x5dc; the
  form's vtable's redraw (a callback), flags, parent (none, or
  list-box-parent's) and its surface's lines; the part's place, size and
  text's indent, its columns and their rows (at least one), its fonts (the
  font table's, the first always) and its rows, none to six of distinct ids
  and name-list's names, one or two lines high, its selected row any of
  them, none or past the last; the box's selecting, layout, first row
  shown, rows shown (at least one), lines and callback (none, or a
  callback); list-box-base, its list's part, the attach's `this`;
- list-box-parent: a list box's parent, as its callers always give one:
  random bytes but its vtable (callbacks at the slots a selection tells), its
  flags (with and without the bit that the attach reads) and what it holds
  at 0x94 (none, or an object whose vtable's slot 0x1c is a callback);
- list-box-text: a text that a list box's rows may have: none, one of
  their names, one in another case, or none of theirs;
- window: a form (ecx) as the game makes one, random bytes but its vtable
  (callbacks at the slots its methods call), the hooks told of its open and
  close and the window refreshed as it opens (none, or objects whose
  slots are callbacks), its style (made and not open, open, or any) and
  state, its rectangles, its draw hook (none, or a callback) and its
  controls (none to three, objects whose slot 0xf0 is a callback, in a
  circle, its cursor on any); and the window system's globals on it now
  and then: the capture, the tooltip, the input, the hover, and the modal
  windows' stack (none to four, the window anywhere or nowhere on it);
- window-control: a control that the window last made may focus: one of
  its controls, one that is not (an object as its controls are), or none;
- main-screen: the main screen (ecx), random bytes but its 50 map messages:
  none, some or all shown, each with when it was shown and for how long
  (none, a while, half the clock or all of it), its player (0 to 2), and
  at 0x5000 the unit that the stub of main_screen_unit_at gives: none, or
  one at 0x5004 (its place on or off a small map);
- main-screen-units: a main screen as main-screen's (ecx) over a world of
  units: the unit list (up to eight units of random bytes, of the first
  three players, mostly on a small map, of types that can bombard or not,
  some moving with others, escorting units of lower ids, some listed for
  the cycle already, one selected), the scenario's unit types, and the
  screen's list of selectable units (none to all of the units' ids, and
  ids of no unit) with its cursor on any node or none, its tiles shown,
  its selection's fields, mode and mouse, and its units' control (a
  vtable of callbacks); main-screen-unit, one of its units, its selected
  one or none;
- main-screen-keys: a main screen as main-screen's (ecx) for its keys: its
  vtable's and its units' control's refresh, the control's parts' open
  (callbacks), whether the control opened, its scroll speed (one past each
  end now and then), console line, mode, middle tile and turn's end flag,
  and its selected unit: none, or the unit of a command world
  (unit_commands.py's command-unit, which a global of the entry makes); the
  first result of the queue mostly 0, the city screen's not being shown;
  the city of its modes of a city one the world's city list has;
  main-screen-menu, one for the tile's menu: main_screen_unit_at's unit
  mostly the world's, the scenario's unit types the world's (named, some
  a strategy of another), the menu's list of units empty, and the menu
  bar's context menu empty, whose stubs keep the ids of the items added
  and choose one of them, or none, as the menu's choice;
- main-gui: the main screen's interface (ecx, C3X's Main_GUI): random
  bytes but its vtable's refresh (a callback); its buttons' vtables (their
  open, close and refresh callbacks) and tooltips (none, or a string of the
  heap), the 42 command buttons' with a command each that the check knows
  and a text of the 65; its labels and command texts short strings; its
  navigator's points at either of its two places, its modes 0 or 1, and
  whether it is open and its turn's end shown; and its status panel, a
  rectangle at the bottom right of the screen as the game lays it out, a
  small one now and then; gui-button, a button it takes: one of the 42
  command buttons mostly (the last among them), or one of its own (0x2a to
  0x3b);
  gui-x and gui-y, a click about its status panel: on its edges and boxes'
  edges, inside, or outside, on the screen; gui-unit (a global), the
  selected unit: the command world's unit mostly, or none; gui-icons (a
  global), the units' icons, eight sprites of their sizes, which
  unit_icon_index's stub picks from;
- tile-info: the tile's info form (ecx), random bytes but its vtable's
  open and modal loop and its close button's vtable's open and close
  (callbacks), the world map's vtable's slot 0x28 and the map grid
  object's slot 0x118 (callbacks);
  label-table (a global): the text labels' table, every entry a short
  string of its own (its offset); text-buffer (a global, in place, after
  a label-table): the text buffer holding the labels' text; short-names (a
  global): a table of records whose names, wherever they start, are short
  strings (the terrains' and the goods');
- key-code: a key as the window system gives it: a letter, Enter, Escape,
  Backspace, Delete, Alt's 0x12, none, an F key, an arrow or the keypad's
  key, the space or another, with or without Shift's 0x10000 and Ctrl's
  0x20000; key-char, its character where the key is no letter: one the
  keys tell apart, or another;
- name-item: an item of a name list, its name none or a string of the heap;
- button-tooltip: a button (ecx) of random bytes but its tooltip, none or
  a string of the heap, which the setter frees;
- ui-font (a global): a font of the font table, as the start-up sets
  the globals that hold one;
- menu-text: an item's text, written to, with or without a '|' and an '&'
  (before a space, another '&' or a letter, its key), or none.
"""

from __future__ import annotations

import random
import struct

from .state import choice_bytes
from . import advisors, city_screen, diplomacy_screen, front_end, map_view, scenario_list, unit_commands
from .harness import DATA, Sparse

M32 = 0xFFFFFFFF
POPUP_SIZE = 0x2134
TEXTS = 0x1418
CHOICES = 0x1468
# The text labels the label table has, as far as the bombard's message
# (0xd88) and beyond.
LABELS = 0x400
# The mark of a state whose world sets the text buffer (text-buffer), in a
# tester's dword of the data region.
TEXT_BUFFER_MARK, TEXT_BUFFER_MAGIC = DATA + 0x120, 0x46554254
# The engine's text buffer (text_buffer), its start at 8 and its size at 0x10.
TEXT_BUFFER_SIZE = 0x24
CHOICES_SIZE = 0x880
# The choices' list's vbtable, as its constructor sets it (0x00671a9c):
# its virtual bases' offsets from the vbtable's place, +4; and all five of
# the class's, by where in the list each is.
CHOICES_VBTABLE = (-4, 0x208, 0x780)
CHOICES_VBTABLES = {0x4: CHOICES_VBTABLE, 0x60: (0, 0x1AC, 0x724), 0x84: (0, 0x188, 0x700), 0xA0: (0, 0x16C, 0x6E4),
                    0x17C: (0, 0x90, 0x608)}
CHOICES_FIRST, CHOICES_SECOND = (4 + v for v in CHOICES_VBTABLE[1:])
# The kinds of the choices' list: its list box (2), the four of text lines,
# and others, which take no choice.
CHOICE_KINDS = (2, 1, 4, 8, 16, 0, 3, 17, 0x80000001)

MENU_SIZE = 0x21A0
MENU_ITEMS, MENU_ITEM_SIZE, MENU_CAPACITY = 0x578, 0x1C, 0x100
# The menus' edge states: their used slots, and whether a slot has the id
# -1, which a separator needs.
MENU_EDGES = ((0, True), (1, True), (5, True), (255, True), (256, True), (3, False))
MENU_TEXTS = (b"Plain", b"&File", b"Save|Ctrl+S", b"a&&b", b"x& y", b"|after", b"bar|", b"Ex&it|Alt+Q", b"&")

# The flags of a shown popup's edge states: none, quiet, a Cancel button,
# hidden, no OK, its buttons hidden, not now, without its hook, and a mix.
SHOW_FLAGS = (0, 0x8000, 0x40, 0x100, 0x10000, 0x80000, 0x4000, 0x400040, 0x1A00840)
# Its vtable's slots that popup_show calls, with the callbacks' arguments.
SHOW_SLOTS = {0x4: "thiscall1", 0x8: "thiscall0", 0x58: "thiscall0", 0x110: "window_run", 0x124: "thiscall0",
              0x170: "thiscall0", 0x174: "thiscall0", 0x184: "thiscall0_ok", 0x18C: "thiscall0", 0x190: "thiscall0",
              0x198: "thiscall3", 0x19C: "popup_can_show"}

# A line of a popup's text as the game's scripts give them: plain, or
# after the marks of a new paragraph (^), of an indented one (^^) or of a
# centred one (^^^), or the mark alone.
POPUP_LINES = (b"Some text", b"^A new paragraph", b"^^Indented", b"^^^Centred", b"^", b"^^", b"")
KINDS = {"popup-texts": 3, "popup-choices": len(CHOICE_KINDS), "popup-object": 1, "context-menu": len(MENU_EDGES),
         "menu-text": len(MENU_TEXTS) + 1, "popup-show": len(SHOW_FLAGS), "ui-font": 1,
         "button-tooltip": 2, "game-popup": 4, "name-list": 5, "name-item": 2,
         "name-list-memory": 1, "text-field": 3, "control-list": 4,
         "text-field-made": 2, "list-box": 4, "list-box-base": 4, "list-box-parent": 1, "list-box-text": 5,
         "window": 3, "window-control": 3, "main-screen": 3, "main-screen-units": 3, "main-screen-unit": 3,
         "main-screen-keys": 2, "main-screen-menu": 2, "main-gui": 3, "gui-button": 4,
         "gui-x": 5, "gui-y": 5, "gui-unit": 2, "gui-icons": 1, "key-code": 8, "key-char": 4, "tile-info": 1, "label-table": 1, "text-buffer": 1,
         "short-names": 1, "popup-line": len(POPUP_LINES) + 1, "debug-unit-types": 1, "debug-experience": 1}
ORDER = ["popup-texts", "popup-choices", "popup-object", "context-menu", "menu-text", "popup-show", "ui-font", "button-tooltip", "game-popup", "name-list", "name-item", "name-list-memory", "text-field",
         "control-list", "text-field-made", "list-box", "list-box-base", "list-box-parent", "list-box-text",
         "window", "window-control", "main-screen", "main-screen-units", "main-screen-unit", "main-screen-keys",
         "main-screen-menu", "main-gui", "gui-button", "gui-x", "gui-y", "gui-unit", "gui-icons", "key-code", "key-char", "tile-info", "label-table", "text-buffer", "short-names", "popup-line",
         "debug-unit-types", "debug-experience"]
GUESTS = {"context-menu": (("menu_run", None), ("thiscall0", None)),
          "game-popup": (("thiscall0", None), ("thiscall1", None)),
          "text-field": (("thiscall0", None),), "text-field-made": (("thiscall0", None),),
          "list-box": (("thiscall0", None), ("thiscall1", None), ("thiscall2", None), ("cdecl1", None)),
          "list-box-base": (("thiscall0", None), ("thiscall1", None), ("thiscall2", None), ("cdecl1", None)),
          "list-box-parent": (("thiscall0", None), ("thiscall1", None), ("thiscall2", None)),
          "window": (("thiscall0", None), ("thiscall1", None), ("cdecl0", None)),
          "window-control": (("thiscall1", None),),
          "main-screen-units": (("thiscall0", None), ("thiscall1", None)),
          "main-screen-keys": (("thiscall0", None), ("thiscall1", None), ("popup_text", None), ("thiscall3", None)),
          "main-screen-menu": (("thiscall0", None), ("thiscall1", None), ("popup_text", None), ("thiscall3", None)),
          "main-gui": unit_commands.GUESTS["command-unit"] +
                      (("thiscall0", None), ("thiscall1", None), ("thiscall3", None)),
          "tile-info": (("thiscall0", None), ("thiscall1", None), ("thiscall3", None), ("thiscall6", None)),
          "popup-show": (("thiscall0", None), ("thiscall0_ok", None), ("thiscall1", None), ("thiscall3", None),
                         ("cdecl2", None), ("popup_can_show", None))}
# And the map's view's (map_view.py).
KINDS |= map_view.KINDS
ORDER += map_view.ORDER
GUESTS |= map_view.GUESTS
# And the city screen's (city_screen.py).
KINDS |= city_screen.KINDS
ORDER += city_screen.ORDER
GUESTS |= city_screen.GUESTS
# And the advisors' (advisors.py).
KINDS |= advisors.KINDS
ORDER += advisors.ORDER
GUESTS |= advisors.GUESTS
# And the diplomacy screen's (diplomacy_screen.py).
KINDS |= diplomacy_screen.KINDS
ORDER += diplomacy_screen.ORDER
GUESTS |= diplomacy_screen.GUESTS
# And the front end's (front_end.py).
KINDS |= front_end.KINDS
ORDER += front_end.ORDER
GUESTS |= front_end.GUESTS
from . import engine_drawing_helpers
KINDS |= engine_drawing_helpers.KINDS
ORDER += engine_drawing_helpers.ORDER
GUESTS |= engine_drawing_helpers.GUESTS
from . import engine_surface_text
KINDS |= engine_surface_text.KINDS
ORDER += engine_surface_text.ORDER
GUESTS |= engine_surface_text.GUESTS
from . import engine_list_box
KINDS |= engine_list_box.KINDS
ORDER += engine_list_box.ORDER
GUESTS |= engine_list_box.GUESTS
from . import engine_check_box
KINDS |= engine_check_box.KINDS
ORDER += engine_check_box.ORDER
GUESTS |= engine_check_box.GUESTS
from . import engine_menus
KINDS |= engine_menus.KINDS
ORDER += engine_menus.ORDER
GUESTS |= engine_menus.GUESTS
from . import engine_choice_draw
KINDS |= engine_choice_draw.KINDS
ORDER += engine_choice_draw.ORDER
GUESTS |= engine_choice_draw.GUESTS
from . import engine_list_box_draw
KINDS |= engine_list_box_draw.KINDS
ORDER += engine_list_box_draw.ORDER
GUESTS |= engine_list_box_draw.GUESTS
from . import engine_list_controls
KINDS |= engine_list_controls.KINDS
ORDER += engine_list_controls.ORDER
GUESTS |= engine_list_controls.GUESTS
from . import engine_control_parts
KINDS |= engine_control_parts.KINDS
ORDER += engine_control_parts.ORDER
GUESTS |= engine_control_parts.GUESTS
from . import engine_text_fields
KINDS |= engine_text_fields.KINDS
ORDER += engine_text_fields.ORDER
GUESTS |= engine_text_fields.GUESTS
from . import engine_controls
KINDS |= engine_controls.KINDS
ORDER += engine_controls.ORDER
GUESTS |= engine_controls.GUESTS
from . import engine_windows
KINDS |= engine_windows.KINDS
ORDER += engine_windows.ORDER
GUESTS |= engine_windows.GUESTS
from . import engine_window_parts
KINDS |= engine_window_parts.KINDS
ORDER += engine_window_parts.ORDER
GUESTS |= engine_window_parts.GUESTS
from . import engine_legacy
KINDS |= engine_legacy.KINDS
ORDER += engine_legacy.ORDER
GUESTS |= engine_legacy.GUESTS
from . import engine_leftovers
KINDS |= engine_leftovers.KINDS
ORDER += engine_leftovers.ORDER
GUESTS |= engine_leftovers.GUESTS
from . import engine_window_drawing
KINDS |= engine_window_drawing.KINDS
ORDER += engine_window_drawing.ORDER
GUESTS |= engine_window_drawing.GUESTS
from . import engine_window_pointer
KINDS |= engine_window_pointer.KINDS
ORDER += engine_window_pointer.ORDER
GUESTS |= engine_window_pointer.GUESTS
from . import engine_window_create
KINDS |= engine_window_create.KINDS
# A form being made comes before the kinds of window_reset's world, which
# read what it leaves in the context.
ORDER[ORDER.index("window-lifetime"):ORDER.index("window-lifetime")] = engine_window_create.ORDER
GUESTS |= engine_window_create.GUESTS
from . import drawing
KINDS |= drawing.KINDS
ORDER += drawing.ORDER
GUESTS |= drawing.GUESTS
from . import engine_movies
KINDS |= engine_movies.KINDS
ORDER += engine_movies.ORDER
GUESTS |= engine_movies.GUESTS
from . import engine_lines
KINDS |= engine_lines.KINDS
ORDER += engine_lines.ORDER
GUESTS |= engine_lines.GUESTS
from . import engine_picker
KINDS |= engine_picker.KINDS
ORDER += engine_picker.ORDER
GUESTS |= engine_picker.GUESTS
from . import engine_edit_field
KINDS |= engine_edit_field.KINDS
ORDER += engine_edit_field.ORDER
GUESTS |= engine_edit_field.GUESTS
from . import engine_edit_field_input
KINDS |= engine_edit_field_input.KINDS
ORDER += engine_edit_field_input.ORDER
GUESTS |= engine_edit_field_input.GUESTS
from . import engine_check_box_form
KINDS |= engine_check_box_form.KINDS
ORDER += engine_check_box_form.ORDER
GUESTS |= engine_check_box_form.GUESTS
from . import engine_drop_list
KINDS |= engine_drop_list.KINDS
ORDER += engine_drop_list.ORDER
GUESTS |= engine_drop_list.GUESTS
from . import engine_picker_shown
from . import engine_text_field_group
KINDS |= engine_text_field_group.KINDS
ORDER += engine_text_field_group.ORDER
GUESTS |= engine_text_field_group.GUESTS
KINDS |= engine_picker_shown.KINDS
ORDER += engine_picker_shown.ORDER
GUESTS |= engine_picker_shown.GUESTS
from . import engine_fonts
KINDS |= engine_fonts.KINDS
ORDER += engine_fonts.ORDER
GUESTS |= engine_fonts.GUESTS
from . import engine_audio
KINDS |= engine_audio.KINDS
ORDER += engine_audio.ORDER
GUESTS |= engine_audio.GUESTS
from . import engine_audio_policy
KINDS |= engine_audio_policy.KINDS
ORDER += engine_audio_policy.ORDER
GUESTS |= engine_audio_policy.GUESTS
from . import engine_text
KINDS |= engine_text.KINDS
ORDER += engine_text.ORDER
GUESTS |= engine_text.GUESTS
# A jgl surface's width and height (its slots 0xd8 and 0xdc), which the
# interface's surfaces read, in every world that has one.
for _kind in GUESTS:
    GUESTS[_kind] += (("surface_width", None), ("surface_height", None), ("surface_color_key", None),
                      ("window_run", None), ("unit_count_2c", None))
# The kinds whose lists the name lists' copies are in.
COPYING = {"popup-texts", "name-list", "list-box", "list-box-base"}


def d(v: int) -> bytes:
    return struct.pack("<I", v & M32)


def choices_vbtable(lay, st) -> int:
    """The choices' list's vbtable (CHOICES_VBTABLE): a class's bases are
    where its layout has them, and other bases' fields would overlap its
    own."""
    t = lay.place(12, 0)
    st.write(t, b"".join(d(v) for v in CHOICES_VBTABLE))
    return t


def texts(rng: random.Random, lay, st, places: dict[str, int], edge: int | None) -> int:
    b = scenario_list.constructed(rng, places)
    n = [0, 1, 3][edge] if edge is not None else rng.choice((0, 1, 2, 3, 4))
    names = [choice_bytes(rng, "<B", b"abcXYZ ^", rng.randrange(1, 9)) for _ in range(n)]
    scenario_list.nodes(rng, lay, st, places, [(k, name, 0) for k, name in enumerate(names)], b)
    a = lay.place(TEXTS + scenario_list.LIST_SIZE, 0)
    st.write(a + TEXTS, bytes(b))
    return a


def choices(rng: random.Random, lay, st, edge: int | None) -> int:
    a = lay.place(CHOICES_SIZE, 0)
    st.write(a + 4, d(choices_vbtable(lay, st)))
    kind = CHOICE_KINDS[edge] if edge is not None else rng.choice(CHOICE_KINDS)
    st.write(a + 0x204, d(kind))
    return a


def popup(rng: random.Random, lay, st) -> int:
    # A popup before its constructor runs: one of the game's static ones,
    # of the loader's zeros (the constructors set some bits of words they
    # keep the rest of).
    a = lay.place(POPUP_SIZE, 0)
    st.write_zeros(a, POPUP_SIZE)
    st.write(a + CHOICES + 4, d(choices_vbtable(lay, st)))
    return a


def menu(rng: random.Random, lay, st, edge: int | None, guests: dict[str, int]) -> int:
    used, free = MENU_EDGES[edge] if edge is not None else (rng.choice((0, 1, 2, 3, 8, 40)), rng.random() < 0.95)
    a = lay.place(MENU_SIZE, 0)
    obj = Sparse(MENU_SIZE)
    obj[0:4] = d(vtable_of(lay, st, {0x10: "thiscall0", 0x110: "menu_run"}, guests))
    surface = 0
    if rng.random() < 0.9:
        sv = vtable_of(lay, st, {0xD8: "surface_width", 0xDC: "surface_height"}, guests)
        surface = lay.place(8, 0)
        st.write(surface, d(sv))
    obj[0x278:0x27C] = d(surface)
    obj[0x130:0x134] = d(0 if rng.random() < 0.5 else rng.getrandbits(32) | 1)
    obj[0x574:0x578] = d(rng.choice((0, 2, 0xFFFFFFFD, 0xFFFFFFFF)))
    texts = [lay.place(8, 0) for _ in range(min(used, 8))]
    for t in texts:
        st.write(t, choice_bytes(rng, "<B", b"abcXYZ", 7) + b"\0")
    for k in range(MENU_CAPACITY):
        at = MENU_ITEMS + MENU_ITEM_SIZE * k
        if k < used:
            item = d(texts[k % len(texts)]) + d(rng.choice((0, rng.getrandbits(32)))) + d(k + 1) \
                + d(rng.choice((1, 3, 5, 7)))
        else:
            # A random word between the text and the id, set so that they
            # are one write.
            item = d(0) + d(rng.getrandbits(32)) + d(-1 if free and (k == used or rng.random() < 0.9) else k + 0x1000) \
                + d(0)
        obj[at:at + len(item)] = item
    obj[0x2184:0x2188] = d(used)
    obj[0x2188:0x218C] = d(rng.choice((0, 1, 40, 41, 300)))
    obj[0x218C:0x2190] = d(rng.choice((0, 8, 20)))
    obj[0x2194:0x2198] = d(rng.choice((used, 0, used + 1)))
    obj[0x2198:0x219C] = d(0 if rng.random() < 0.4 else rng.getrandbits(32) | 1)
    obj[0x219C] = rng.choice((0, 1))
    st.write(a, obj)
    return a


def menu_text(rng: random.Random, lay, st, edge: int | None) -> int:
    e = edge if edge is not None else rng.randrange(len(MENU_TEXTS) + 1)
    if e == len(MENU_TEXTS):
        return 0
    s = MENU_TEXTS[e]
    a = lay.place(len(s) + 1, rng.randrange(4))
    st.write(a, s + b"\0")
    return a


def vtable_of(lay, st, slots: dict[int, str], guests: dict[str, int]) -> int:
    """A vtable whose `slots` are those callbacks, the driver's random words
    elsewhere."""
    t = lay.place(max(slots) + 4, 0)
    table = Sparse(max(slots) + 4)
    for at, g in slots.items():
        table[at:at + 4] = d(guests[g])
    st.write(t, table)
    return t


def font(rng: random.Random, lay, st, guests: dict[str, int] | None = None) -> int:
    """A font of the font table (font_table_get), as far as the interface
    reads it: its jgl font at +4 (a font object of 0x24 bytes, docs/re/jgl.md,
    2.7, which jgl clears where it destroys one, so none now and then), and
    the metrics jgl writes into it, the ascent at +8, the height at +0xc and
    the descent at +0x10 (the line height the ascent and descent, or the
    height where the ascent is negative). With the drawing world's guests,
    its jgl font has the vtable that measures text (slot 0x10), which the
    text drawing reads (font_text_width_n)."""
    jgl_font = lay.place(0x24, 0)
    if guests and "drawing_font_measure" in guests:
        from . import drawing
        st.write(jgl_font, d(drawing.table(lay, st, guests, {0x10: "drawing_font_measure"})))
    ascent = rng.choice((rng.randrange(6, 34), -1))
    a = lay.place(0x14, 0)
    st.write(a + 4, d(jgl_font if rng.random() < 0.9 else 0) + d(ascent) + d(rng.randrange(6, 43))
             + d(rng.randrange(1, 9)))
    return a


def sprite(rng: random.Random, lay, st) -> int:
    """A sprite, a picture of a popup or a button, as far as the interface
    reads it: its width at +0x18 and its height at +0x1c."""
    a = lay.place(0x20, 0)
    st.write(a + 0x18, d(rng.randrange(1, 200)) + d(rng.randrange(1, 100)))
    return a


def button_settings(rng: random.Random) -> bytes:
    """A button's settings (controls.h, 0x5fc to 0x610: a byte's worth,
    then five words), which each return the old value as they are set."""
    return d(rng.randrange(2)) + b"".join(d(rng.choice((0, 0, 1, 2, 3))) for _ in range(5))


def maybe(rng: random.Random, chance: float, make) -> int:
    """None, or what `make` makes."""
    return make() if rng.random() < chance else 0


def show(rng: random.Random, lay, st, edge: int | None, places: dict[str, int], guests: dict[str, int]) -> int:
    a = lay.place(POPUP_SIZE, 0)
    obj = Sparse(POPUP_SIZE)
    obj[0:4] = d(vtable_of(lay, st, SHOW_SLOTS, guests))
    button_slots = {0x4: "thiscall1", 0x8: "thiscall0", 0x124: "thiscall0", 0x170: "thiscall0"}
    # Its two buttons (0x6d4 bytes each), and their settings (controls.h,
    # 0x5fc to 0x610), which the showing swaps for its own.
    for at in (0x5DC, 0xCB0):
        obj[at:at + 4] = d(vtable_of(lay, st, button_slots, guests))
        obj[at + 0x130:at + 0x134] = d(rng.choice((0, rng.getrandbits(32) | 1)))
        obj[at + 0x5FC:at + 0x614] = button_settings(rng)
    def jgl_surface() -> int:
        sv = vtable_of(lay, st, {0xD8: "surface_width", 0xDC: "surface_height"}, guests)
        surface = lay.place(8, 0)
        st.write(surface, d(sv) + d(0))
        return surface if rng.random() < 0.9 else 0

    obj[0x278:0x27C] = d(jgl_surface())
    obj[0x0A0:0x0A4] = d(rng.choice((0, 2, rng.getrandbits(32))))
    if rng.random() < 0.3:
        owner = lay.place(0x20, 0)
        st.write(owner, d(vtable_of(lay, st, {0x110: "window_run"}, guests)))
    else:
        owner = 0
    obj[0x590:0x594] = d(owner)
    # The owner's rectangle (0x594: x, y, width, height), the defaults'
    # with their owner.
    obj[0x594:0x5A4] = (d(rng.randrange(0, 200)) + d(rng.randrange(0, 200)) + d(rng.choice((640, 824)))
                        + d(rng.choice((480, 568)))) if owner else bytes(16)
    # Its frame: itself, or another form it is drawn in, with its jgl
    # surface, style and rectangle.
    if rng.random() < 0.85:
        frame = a
    else:
        frame = lay.place(0x274 + 0x2B8, 0)
        st.write(frame + 0x278, d(jgl_surface()))
        st.write(frame + 0x0A0, d(rng.choice((0, 2))))
        fx, fy = rng.randrange(0, 400), rng.randrange(0, 300)
        st.write(frame + 0x1BC, d(fx) + d(fy) + d(fx + rng.choice((400, 600))) + d(fy + rng.choice((300, 450))))
    obj[0x5BC:0x5C0] = d(frame)
    # Where it is on the screen (0x1bc, its window's place).
    # Where it is on the screen (0x1bc, its window's rectangle: left, top,
    # right and bottom), which the showing sizes its lines by.
    x, y = rng.randrange(0, 600), rng.randrange(0, 400)
    obj[0x1BC:0x1CC] = d(x) + d(y) + d(x + rng.choice((200, 320, 424))) + d(y + rng.choice((100, 180, 360)))
    # The choice its window's run leaves (0x5c0), which the showing returns:
    # the run's stub chooses none, so as a run ends, by a choice or none.
    obj[0x5C0:0x5C4] = d(rng.choice((-1, 0, 0, 1, 2)))
    # The frame's sizes from the window's defaults (controls.h: its width,
    # top and bottom at 0x180, its margin at 0x194), which the showing lays
    # its lines out by.
    for at in (a,) if frame == a else (a, frame):
        sizes = d(rng.choice((0, 2, 4))) + d(rng.choice((0, 16, 24))) + d(rng.choice((0, 2, 4)))
        margin = d(rng.choice((0, 4, 8)))
        if at == a:
            obj[0x180:0x18C] = sizes
            obj[0x194:0x198] = margin
        else:
            st.write(at + 0x180, sizes)
            st.write(at + 0x194, margin)
    # The buttons of its choices of an earlier showing, which a showing
    # that makes none draws: buttons whose vtables' slots are callbacks.
    for k in range(8):
        btn = Sparse(0x6D4)
        btn[0:4] = d(vtable_of(lay, st, {0x4: "thiscall1", 0x8: "thiscall0"}, guests))
        btn[0x5FC:0x614] = button_settings(rng)
        at = lay.place(len(btn), 0)
        st.write(at, btn)
        obj[0x1388 + 4 * k:0x138C + 4 * k] = d(at)
    obj[0x5C8:0x5CC] = d(0)
    flags = SHOW_FLAGS[edge] if edge is not None else rng.getrandbits(32) & rng.choice((0x1FF0FFF, 0x4140, 0))
    obj[0x1F80:0x1F84] = d(flags)
    obj[0x13D4:0x13D8] = d(maybe(rng, 0.3, lambda: sprite(rng, lay, st)))
    for at in (0x2090, 0x209C):
        whole = rng.random() < 0.3
        for k in range(3):
            obj[at + 4 * k:at + 4 * k + 4] = d(maybe(rng, 1.0 if whole else 0.2, lambda: sprite(rng, lay, st)))
    for at in (0x2120, 0x2124, 0x2128, 0x212C):
        text = 0
        if rng.random() < 0.3:
            text = lay.place(6, 0)
            st.write(text, b"Abcde\0")
        obj[at:at + 4] = d(text)
    # Its fonts and its buttons', as the start-up sets them: the font
    # table's, the first of each always (surface_set_font takes none for an
    # error), the others now and then none.
    for at in (0x1FE8, 0x1FEC, 0x1FF0, 0x1FF4, 0x2044, 0x2048, 0x204C):
        first = at in (0x1FE8, 0x2044)
        obj[at:at + 4] = d(maybe(rng, 1.0 if first else 0.8, lambda: font(rng, lay, st, guests)))
    for at in range(0x1F88, 0x1FD0, 4):
        obj[at:at + 4] = d(rng.choice((0, 1, 2, 30, -5)))
    # Its texts' shadows (popup.h, 0x2008): four colours and their offsets,
    # as the start-up's style sets them, and the three words after them.
    for k in range(4):
        obj[0x2008 + 4 * k:0x200C + 4 * k] = d(rng.choice((0, 0x7FFF, 0x2108, rng.getrandbits(15))))
        obj[0x2018 + 4 * k:0x201C + 4 * k] = d(rng.choice((0, 1, 2, -1)))
        obj[0x2028 + 4 * k:0x202C + 4 * k] = d(rng.choice((0, 1, 2, -1)))
    for k in range(3):
        obj[0x2038 + 4 * k:0x203C + 4 * k] = d(rng.choice((0, 0, 1)))
    # Its text's styles' colours (0x1ff8), the words after where it wants
    # to be (0x1fd8 to 0x1fe8) and its flags' neighbour (0x1f84), from the
    # defaults; its buttons' text colours (palette indexes, 0x2050) and
    # their shadows' colours and offsets (0x2054 to 0x2078).
    obj[0x1F84:0x1F88] = d(rng.choice((0, 0, 1)))
    obj[0x1FD8:0x1FE8] = b"".join(d(rng.choice((0, 0, 1, 4))) for _ in range(4))
    for k in range(4):
        obj[0x1FF8 + 4 * k:0x1FFC + 4 * k] = d(rng.choice((0, 0x7FFF, 0x2108, rng.getrandbits(15))))
    obj[0x2050:0x2054] = choice_bytes(rng, "<B", (0, 15, 72, 255), 3) + b"\0"
    for k in range(3):
        obj[0x2054 + 4 * k:0x2058 + 4 * k] = d(rng.choice((0, 0x7FFF, 0x2108, rng.getrandbits(15))))
        obj[0x2060 + 4 * k:0x2064 + 4 * k] = d(rng.choice((0, 1, 2, -1)))
        obj[0x206C + 4 * k:0x2070 + 4 * k] = d(rng.choice((0, 1, 2, -1)))
    # Its buttons' colours (0x20a8: ten of three each, popup_button_colors).
    for k in range(30):
        obj[0x20A8 + 4 * k:0x20AC + 4 * k] = d(rng.choice((0, 0x7FFF, 0x2108, rng.getrandbits(15))))
    obj[0x1FD0:0x1FD4] = d(rng.choice((0x1000, -40, 0, 70)))
    obj[0x1FD4:0x1FD8] = d(rng.choice((0x1000, -40, 0, 70)))
    obj[0x1464:0x1468] = d(rng.choice((-1, 0, 3)))
    # The choices' list: its kind, and its bases, the first with a vtable
    # whose slot 4 is a callback, the second with its lines' count.
    obj[0x1468 + 0x204:0x1468 + 0x208] = d(rng.choice(CHOICE_KINDS + (-1,)))
    obj[0x146C:0x1470] = d(choices_vbtable(lay, st))
    first, second = CHOICES + CHOICES_FIRST, CHOICES + CHOICES_SECOND
    obj[first:first + 4] = d(vtable_of(lay, st, {0x4: "thiscall1"}, guests))
    obj[second + 0xD0:second + 0xD4] = d(rng.choice((0, 1, 3)))
    # The second base's window flags (0x24), whose first bit the showing
    # sets or clears.
    obj[second + 0x24:second + 0x28] = d(rng.choice((0, 1)))
    obj[0x1468 + 0xA0 + 0x88:0x1468 + 0xA0 + 0x8C] = d(rng.choice((0, 1, 2)))
    obj[0x1F18:0x1F1C] = d(guests["cdecl2"] if rng.random() < 0.5 else 0)
    # Its window's style, from popup_style, which the game only ever sets
    # to 0; the settings its buttons get (popup.h, 0x2078 and 0x207c to
    # 0x208c); and its parent by default (0x2130, popup_parent's), which it
    # is shown in where it has no owner: none, or a window.
    obj[0x1F7C:0x1F80] = d(0)
    obj[0x2078:0x2090] = button_settings(rng)
    parent = 0
    if rng.random() < 0.5:
        parent = lay.place(0x20, 0)
        st.write(parent, d(vtable_of(lay, st, {0x110: "window_run"}, guests)))
    obj[0x2130:0x2134] = d(parent)
    b = scenario_list.constructed(rng, places)
    n = rng.choice((0, 0, 1, 2, 3))
    scenario_list.nodes(rng, lay, st, places, [(k, b"Choice", 0) for k in range(n)], b)
    obj[0x13E8:0x13E8 + scenario_list.LIST_SIZE] = b
    # The choices added (0x1384), which each one's adding (0x0062cf10)
    # counts from the constructor's 0.
    obj[0x1384:0x1388] = d(n)
    st.write(a, obj)
    return a


def game_popup(rng: random.Random, lay, st, edge: int | None, places: dict[str, int], guests: dict[str, int]) -> int:
    a = lay.place(0x26B4, 0)
    obj = Sparse(0x26B4)
    obj[0:4] = d(vtable_of(lay, st, {0x184: "thiscall0"}, guests))
    # The edge states: not now, or with an advisor, centred, or neither.
    e = edge if edge is not None else rng.randrange(4)
    obj[0x1F80:0x1F84] = d((0x4000 if e == 0 else 0) | rng.getrandbits(32) & 0x00FF3FFF)
    b = scenario_list.constructed(rng, places)
    n = rng.choice((0, 1, 2, 3))
    scenario_list.nodes(rng, lay, st, places, [(k, b"Line of text", 0) for k in range(n)], b)
    obj[0x1418:0x1418 + scenario_list.LIST_SIZE] = b
    obj[0x146C:0x1470] = d(choices_vbtable(lay, st))
    obj[0x2134] = 1 if e == 1 else 0 if e else rng.randrange(2)
    obj[0x2135] = 1 if e == 2 else 0 if e else rng.randrange(2)
    obj[0x2138:0x213C] = d(vtable_of(lay, st, {0x4: "thiscall1", 0x128: "thiscall0"}, guests))
    obj[0x26AC:0x26B0] = d(rng.randrange(7))
    obj[0x26B0:0x26B4] = d(rng.randrange(4))
    # Its size (popup.h, 0x1f94), which the showing centres it by.
    obj[0x1F94:0x1F9C] = d(rng.choice((300, 400, 512))) + d(rng.choice((120, 200, 300)))
    st.write(a, obj)
    # The players' eras, whose art the popup's background is of, where
    # nothing else sets them.
    from . import invariants
    if "players" in places:
        mem = invariants.Memory(st.writes)
        for k in range(invariants.PLAYERS):
            at = places["players"] + invariants.PLAYER_SIZE * k + 0xF4
            if mem.read(at, 4) is None:
                st.write(at, d(rng.randrange(4)))
    return a


# Names that sort in every order, some equal but for their case.
LIST_NAMES = (b"apple", b"Apple", b"banana", b"Zebra", b"zebra", b"cherry", b"_under", b"\xe9t\xe9")


def name_list(rng: random.Random, lay, st, edge: int | None, places: dict[str, int]) -> int:
    n = [0, 1, 2, 5, 6][edge] if edge is not None else rng.randrange(7)
    b = scenario_list.constructed(rng, places)
    scenario_list.nodes(rng, lay, st, places, [(k, rng.choice(LIST_NAMES), 0) for k in range(n)], b,
                        rng.randrange(n) if n else None)
    # An empty list's cursor is none, as its constructor leaves it
    # (0x005aa820): with a cursor and no first node, the next name is read
    # through a null item. (A clear leaves its last node's next there, but
    # the game asks no name of a list it emptied.)
    if not n:
        b[scenario_list.L_CURSOR:scenario_list.L_CURSOR + 4] = d(0)
    staged = 0
    if rng.random() < 0.7:
        staged = lay.place(8, 0)
        st.write(staged, b"Staged\0")
    b[0x1C:0x20] = d(staged)
    # Its arena (0x18), which its names are copied into where it has one
    # (a list made in an arena, as the game's object_arena lists are): of a
    # buffer of the state, some of it used; else none, the heap's.
    arena = 0
    if rng.random() < 0.3:
        from .gen_overrides import ARENA_BUFFER, ARENA_BYTES, ARENA_FLAGS, ARENA_FREE, ARENA_NEXT, ARENA_SIZE
        size = 0x400
        # Room for the names (the game's arenas are made for their lists;
        # one too full to take a name ends the game, out of memory).
        used = rng.choice((0, 0x40, 0x200))
        buffer = lay.place(size, 0)
        obj = bytearray(ARENA_SIZE)
        obj[ARENA_FLAGS] = rng.choice((0, 1))
        for off, v in ((ARENA_BUFFER, buffer), (ARENA_NEXT, buffer + used), (ARENA_BYTES, size),
                       (ARENA_FREE, size - used)):
            obj[off:off + 4] = d(v)
        arena = lay.place(ARENA_SIZE, 0)
        st.write(arena, bytes(obj))
    b[0x18:0x1C] = d(arena)
    a = lay.place(len(b), 0)
    st.write(a, bytes(b))
    return a


# The list box's class: its size and its virtual bases' places.
LIST_BOX_SIZE, LIST_BOX_FORM, LIST_BOX_BASE = 0x6D8, 0x64, 0x5DC
# The names its two calls look for, a found file's cFileName, never none
# (0x0062934a, 0x0062957a).
LIST_BOX_TEXTS = (b"apple", b"APPLE", b"Cherry", b"missing", b"")


def list_box_parent(rng: random.Random, lay, st, guests: dict[str, int]) -> int:
    a = lay.place(0x100, 0)
    obj = Sparse(0x100)
    obj[0:4] = d(vtable_of(lay, st, {0x100: "thiscall2", 0x104: "thiscall1"}, guests))

    def holder() -> int:
        h = lay.place(4, 0)
        st.write(h, d(vtable_of(lay, st, {0x1C: "thiscall0"}, guests)))
        return h
    obj[0x94:0x98] = d(maybe(rng, 0.7, holder))
    obj[0x9C:0xA0] = d(rng.choice((0, 0x1000, 0x1234, rng.getrandbits(32))))
    st.write(a, obj)
    return a


def list_box(rng: random.Random, lay, st, edge: int | None, places: dict[str, int], guests: dict[str, int]) -> int:
    a = lay.place(LIST_BOX_SIZE, 0)
    st.write(a, list_box_bytes(rng, lay, st, edge, places, guests))
    return a


def list_box_bytes(rng: random.Random, lay, st, edge: int | None, places: dict[str, int], guests: dict[str, int],
                   rows: list[tuple[int, bytes, int]] | None = None, slots: dict[int, str] | None = None) -> Sparse:
    """A list box's bytes, wherever it is (list-box's): its rows (id, name,
    lines) are `rows` where given, and its form's vtable has `slots` too."""
    obj = Sparse(LIST_BOX_SIZE)
    t = lay.place(12, 0)
    st.write(t, d(-4) + d(LIST_BOX_FORM - 4) + d(LIST_BOX_BASE - 4))
    obj[4:8] = d(t)
    ids: list[int] = []
    if rows is None:
        n = [0, 1, 3, 6][edge] if edge is not None else rng.randrange(7)
        ids = rng.sample((0, 1, 2, 3, 5, 7, 9), n)
    else:
        n = len(rows)
    w = LIST_BOX_FORM
    obj[w:w + 4] = d(vtable_of(lay, st, {0x124: "thiscall0"} | (slots or {}), guests))
    obj[w + 0x9C:w + 0xA0] = d(rng.choice((0, 4, 8, 0x20, 0x24, 0x28, 0x1000)))
    obj[w + 0x130:w + 0x134] = d(maybe(rng, 0.8, lambda: list_box_parent(rng, lay, st, guests)))
    obj[w + 0x274 + 0x1C:w + 0x274 + 0x20] = d(rng.randrange(1, 4))
    p = LIST_BOX_BASE
    columns = rng.choice((1, 1, 2, 3))
    # Its height a few rows' at least: the attach divides by the rows that
    # fit a fixed one.
    for at, v in ((0x28, rng.randrange(0, 200)), (0x2C, rng.randrange(0, 200)),
                  (0x30, rng.choice((0, 16, 40, 200, 400))), (0x34, rng.randrange(100, 400)),
                  (0x38, rng.choice((0, 8, 24, 300))), (0x58, columns), (0x5C, rng.randrange(1, 5)),
                  (0x60, rng.randrange(16, 400)), (0x64, rng.randrange(16, 400))):
        obj[p + at:p + at + 4] = d(v)
    for k in range(3):
        obj[p + 0x74 + 4 * k:p + 0x78 + 4 * k] = d(font(rng, lay, st, guests) if k == 0 else maybe(rng, 0.8, lambda: font(rng, lay, st, guests)))
    # The text's styles, which its surface takes: the defaults'
    # (list_color_defaults: colours 0 and -1, no shadows, offsets 1) or a
    # screen's RGB colours (bit 31) and shadows.
    for k in range(3):
        rgb = lambda: 0x80000000 | rng.randrange(0x10000)
        obj[p + 0x80 + 4 * k:p + 0x84 + 4 * k] = d((0 if k == 0 else -1) if rng.random() < 0.6 else rgb())
        obj[p + 0x8C + 4 * k:p + 0x90 + 4 * k] = d(-1 if rng.random() < 0.7 else rgb())
        obj[p + 0x98 + 4 * k:p + 0x9C + 4 * k] = d(1)
        obj[p + 0xA4 + 4 * k:p + 0xA8 + 4 * k] = d(1)
    b = scenario_list.constructed(rng, places)
    if rows is None:
        rows = [(i, rng.choice(LIST_NAMES), rng.randrange(1, 3)) for i in ids]
    scenario_list.nodes(rng, lay, st, places, rows, b)
    b[0x18:0x1C] = d(0)
    obj[p + 0xC0:p + 0xF0] = b
    obj[p + 0xF0:p + 0xF4] = d(rng.choice([-1] + list(range(n + 1))))
    # What its measure (list_box_draw) reads as the part's reset and its
    # owners leave it: its look (3 once its bounds are set), its margins
    # and gap, a row's height of its own (-1, or the scenario screen's
    # 0x1e), its columns (the reset's one) and a column's most rows (the
    # reset's 0x12, or fewer), and the box's chosen row's frame (the
    # clear's 2, the scenario screen's 0).
    obj[p + 0x24:p + 0x28] = d(rng.choice((3, 3, 0, 1, 2)))
    for at, v in ((0x3C, rng.choice((0, 0, 4))), (0x40, rng.choice((0, 0, 3))), (0x44, rng.randrange(0, 6)),
                  (0x48, rng.choice((6, 6, 0, 2))), (0x4C, rng.choice((-1, -1, 0x1E))),
                  (0x50, rng.choice((1, 1, 1, 2, 3))), (0x54, rng.choice((0x12, rng.randrange(1, 9))))):
        obj[p + at:p + at + 4] = d(v)
    # Its text styles, the reset's (the part's image defaults) or an
    # owner's colour.
    for k in range(3):
        for at, v in ((0x80, rng.choice(((0, -1, -1)[k], 0x80000000))), (0x8C, -1), (0x98, 1), (0xA4, 1)):
            obj[p + at + 4 * k:p + at + 4 * k + 4] = d(v)
    obj[0x40:0x44] = d(rng.choice((2, 2, 0)))
    obj[0x10:0x14] = d(rng.randrange(2))
    obj[0x14:0x18] = d(rng.randrange(4))
    obj[0x2C:0x30] = d(rng.randrange(n + 1))
    obj[0x30:0x34] = d(rng.randrange(1, 5))
    # Its lines, its rows' added up.
    obj[0x34:0x38] = d(sum(lines for _, _, lines in rows))
    obj[0x58:0x5C] = d(maybe(rng, 0.6, lambda: guests["cdecl1"]))
    return obj


WINDOW_SIZE = 0x574
# The controls of the window that was made last, for window-control.
_window_controls: list[int] = []


def control(rng: random.Random, lay, st, guests: dict[str, int]) -> int:
    a = lay.place(4, 0)
    st.write(a, d(vtable_of(lay, st, {0xF0: "thiscall1"}, guests)))
    return a


def window(rng: random.Random, lay, st, edge: int | None, places: dict[str, int], guests: dict[str, int]) -> int:
    a = lay.place(WINDOW_SIZE, 0)
    obj = Sparse(WINDOW_SIZE)
    obj[0:4] = d(vtable_of(lay, st, {0x10: "thiscall0", 0x58: "thiscall0", 0xF8: "thiscall0", 0xFC: "thiscall0",
                                     0x114: "thiscall0", 0x124: "thiscall0"}, guests))

    def hook(slot: int) -> int:
        h = lay.place(4, 0)
        st.write(h, d(vtable_of(lay, st, {slot: "thiscall0"}, guests)))
        return h
    obj[0x0C:0x10] = d(maybe(rng, 0.6, lambda: hook(0x1C)))
    obj[0x10:0x14] = d(maybe(rng, 0.6, lambda: hook(0x1C)))
    obj[0x9C:0xA0] = d(rng.choice((0, 2, rng.getrandbits(32))))
    bits = [4, 1, None][edge] if edge is not None else rng.choice((4, 5, 6, 7, None))
    obj[0xA0:0xA4] = d(rng.getrandbits(32) & ~7 | (rng.randrange(8) if bits is None else bits))
    obj[0x15C:0x160] = d(maybe(rng, 0.5, lambda: hook(0x124)))
    for at in range(0x1AC, 0x1CC, 4):
        obj[at:at + 4] = d(rng.randrange(-100, 900))
    obj[0x220:0x224] = d(rng.getrandbits(32) & ~3 | rng.randrange(4))
    obj[0x570:0x574] = d(maybe(rng, 0.5, lambda: guests["cdecl0"]))
    n = rng.randrange(4)
    controls = [control(rng, lay, st, guests) for _ in range(n)]
    nodes = [lay.place(0x10, 0) for _ in range(n)]
    for k, node in enumerate(nodes):
        st.write(node, d(rng.getrandbits(32)) + d(controls[k]) + d(rng.getrandbits(32)) + d(nodes[(k + 1) % n]))
    k = rng.randrange(n) if n else 0
    obj[0x134:0x148] = (d(rng.getrandbits(32)) + d(nodes[0] if n else 0) + d(nodes[k] if n else rng.getrandbits(32))
                        + d(n) + d(k))
    st.write(a, obj)
    _window_controls[:] = controls
    # The window system's state, on this window now and then.
    other = lambda: rng.choice((0, 0, rng.getrandbits(32) & ~3))
    st.write(places["window_captured"], d(a if rng.random() < 0.3 else other()))
    st.write(places["tooltip_owner"], d(a if rng.random() < 0.3 else other()))
    for off in (0x68, 0x6C, 0x78, 0x7C):
        st.write(places["ui_defaults"] + off, d(a if rng.random() < 0.3 else other()))
    count = rng.randrange(5)
    stack = [rng.getrandbits(32) & ~3 for _ in range(count)]
    if count and rng.random() < 0.7:
        stack[rng.choice((count - 1, rng.randrange(count)))] = a
    st.write(places["modal_windows"], b"".join(d(w) for w in stack) + bytes(0x20 - 4 * count))
    st.write(places["modal_others"], rng.randbytes(0x10))
    st.write(places["ui_defaults"] + 0x88, d(rng.getrandbits(32)))
    st.write(places["ui_defaults"] + 0x8C, d(stack[-1] if count else 0))
    st.write(places["ui_defaults"] + 0x90, d(count))
    return a


MAIN_SCREEN_SIZE = 0x2FAD0


def main_screen(rng: random.Random, lay, st, edge: int | None, ctx: dict | None = None) -> int:
    # Random bytes but the fields below: the driver's fill's, as the
    # object is too large to write whole into every state.
    a = lay.place(MAIN_SCREEN_SIZE, 0)
    main_screen_view(rng, st, a, (ctx or {}).get("world-map"))
    # Whether J or X is issuing its command and with Ctrl (0x4e95, set and
    # cleared by the keys), the units' control's toggle that Backspace flips
    # (0x59dc), and the mouse's place on the screen (0x2e1b0).
    st.write(a + 0x4E95, bytes([rng.randrange(2), rng.randrange(2)]))
    # The animator's flags (0x2facc, its 0x1914's copy): 1 while it waits.
    st.write(a + 0x2FACC, d(rng.choice((0, 0, 1))))
    st.write(a + 0x59DC, d(rng.randrange(2)))
    st.write(a + 0x2E1B0, d(rng.randrange(1024)) + d(rng.randrange(768)))
    shown = [0.0, 1.0, 0.7][edge] if edge is not None else rng.random()
    for k in range(50):
        m = a + 0x590 + 0x170 * k
        st.write(m + 0x26, bytes([1 if rng.random() < shown else 0]))
        st.write(m + 0x168, d(rng.getrandbits(32)) + d(rng.choice((0, 3000, 0x80000000, M32))))
    st.write(a + 0x4DBC, d(rng.randrange(3)))
    # The unit that main_screen_unit_at's stub gives, at 0x5000: none, or
    # one of random bytes but its place (x at 0x24, y at 0x28) at 0x5004.
    st.write(a + 0x5000, d(a + 0x5004 if rng.random() < 0.5 else 0))
    st.write(a + 0x5028, d(rng.choice((-1, 0, 1, 5, 9))) + d(rng.choice((-1, 0, 1, 5, 9))))
    return a


# The map's view on the main screen (main_screen.h): the tiles shown
# (0x4e70, x then y, from the least to the greatest) and the pixel the view
# is scrolled to (0x4e98), as its scroll (0x004e80e0) leaves them, and the
# map's area of the screen, the whole 1024x768 one.
VIEW_TILES, VIEW_CENTER, VIEW_W, VIEW_H = 0x4E70, 0x4E98, 1024, 768


def main_screen_view(rng: random.Random, st, a: int, m: dict | None):
    """The view of a main screen at `a` centred on a tile of the map `m` (or
    of a map of the standard size where the state has none yet), at the
    zoom of the game's start (tiles of 128x64, steps of half a tile)."""
    width, height = (m["width"], m["height"]) if m else (100, 100)
    tx, ty = rng.randrange(width), rng.randrange(height)
    if (tx ^ ty) & 1:
        tx = tx - 1 if tx & 1 else tx + 1
    px = (tx + 1) * 64 - VIEW_W // 2
    py = (ty + 1) * 32 - VIEW_H // 2
    # Scrolled within the map where it does not wrap, by the scroll's clamp.
    flags = m["flags"] if m else 1
    span_x, span_y = width * 64 - VIEW_W, height * 32 - VIEW_H
    if not flags & 1:
        px = px if 64 <= px <= span_x else (64 if px < 64 or span_x < 64 else span_x)
    elif px < 0:
        px += width * 64
    if not flags & 2:
        py = py if 32 <= py <= span_y else (32 if py < 32 or span_y < 32 else span_y)
    elif py < 0:
        py += height * 32
    st.write(a + VIEW_TILES, d(px // 64 - 1) + d((px + VIEW_W) // 64 + 1) + d(py // 32 - 1) + d((py + VIEW_H) // 32 + 1))
    st.write(a + VIEW_CENTER, d(px) + d(py))


UNIT_SIZE, UNIT_ITEM, UNIT_TYPE_SIZE = 0x270, 0x1C, 0x138
# The units of the main screen that was made last, for main-screen-unit.
_screen_units: list[int] = []


def main_screen_units(rng: random.Random, lay, st, edge: int | None, places: dict[str, int],
                      guests: dict[str, int], ctx: dict | None = None) -> int:
    a = main_screen(rng, lay, st, None, ctx)
    n = [0, 1, 8][edge] if edge is not None else rng.randrange(9)
    at_types = lay.place(UNIT_TYPE_SIZE * 3, 0)
    for t in range(3):
        st.write(at_types + UNIT_TYPE_SIZE * t + 0x48, d(rng.choice((0, 0, 1, 3))))
    st.write(places["scenario_unit_types"], d(at_types))
    units = []
    # The units in the list (a slot of an item), which escort only each other.
    listed = [i for i in range(n) if rng.random() < 0.95]
    for i in range(n):
        u = Sparse(UNIT_SIZE)
        for at, v in ((0x20, i), (0x24, rng.choice((0, 1, 2, 5, 9, -1))), (0x28, rng.choice((0, 1, 3, 5, 9))),
                      (0x34, rng.randrange(3)), (0x40, rng.randrange(3)),
                      (0x1C4, rng.choice([-1, -1] + [j for j in listed if j < i] if i in listed else [-1]))):
            u[at:at + 4] = d(v)
        u[0x5C] = 0
        u[0x1E8] = rng.choice((0, 0, 1))
        u[0x24C] = rng.choice((0, 0, 1))
        units.append(lay.place(UNIT_SIZE, 0))
        st.write(units[-1], u)
    slots = bytearray()
    for i in range(n + 2):
        item = units[i] + UNIT_ITEM if i in listed else 0
        slots += struct.pack("<iI", -1, item)
    at_slots = lay.place(len(slots), 0)
    st.write(at_slots, bytes(slots))
    st.write(places["unit_list"] + 0x04, d(at_slots))
    st.write(places["unit_list"] + 0x10, d(n - 1 if rng.random() < 0.9 else n + 1))
    _screen_units[:] = units
    # The screen's list of selectable units: ids of its units, and now and
    # then of none; nodes whose slot 0 (their deleting destructor) is a
    # callback.
    ids = [i for i in range(n) if rng.random() < 0.8] + ([n + 1] if rng.random() < 0.2 else [])
    rng.shuffle(ids)
    node_vtable = vtable_of(lay, st, {0: "thiscall1"}, guests)
    nodes = [lay.place(0x10, 0) for _ in ids]
    for k, (node, i) in enumerate(zip(nodes, ids)):
        st.write(node, d(node_vtable) + d(i) + d(nodes[k + 1] if k + 1 < len(nodes) else 0)
                 + d(nodes[k - 1] if k else 0))
    st.write(a + 0x2E150, d(rng.getrandbits(32)) + d(len(nodes)) + d(nodes[0] if nodes else 0)
             + d(nodes[-1] if nodes else 0) + d(rng.choice(nodes + [0]) if nodes else 0))
    current = rng.choice(units + [0]) if units else 0
    if current:
        st.write(current + 0x5C, b"\1")
    st.write(a + 0x4D74, d(current))
    st.write(a + 0x4E70, b"".join(d(v) for v in (rng.randrange(0, 4), rng.randrange(4, 12), rng.randrange(0, 4),
                                                  rng.randrange(4, 12))))
    st.write(a + 0x4E80, bytes([rng.randrange(2)]))
    st.write(a + 0x4E94, bytes([rng.randrange(2)]))
    st.write(a + 0x4ECC, d(rng.choice((0, 0, 1, 0x7F00))) + bytes([rng.choice((0, 0, 1))]))
    st.write(a + 0x5450, d(vtable_of(lay, st, {0x124: "thiscall0"}, guests)))
    st.write(a + 0x2E199, bytes([rng.choice((0, 0, 1))]))
    st.write(a + 0x2E1B0, d(rng.randrange(1024)) + d(rng.randrange(768)))
    for k in range(50):
        st.write(a + 0x590 + 0x170 * k + 4, b"\0")
    return a


KEY_CODES = ([0x0D, 0x1B, 0x08, 0x2E, 0x12, 0], list(range(0x70, 0x7B)), list(range(0x21, 0x29)) + list(range(0x61, 0x6A)),
             [0x20, 0xBC, 0xBE], list(range(0x41, 0x5B)))
KEY_CHARS = b" ,.<>[]{}-_+=$" + bytes(range(0x61, 0x7B))


def main_screen_keys(rng: random.Random, lay, st, edge: int | None, guests: dict[str, int], ctx: dict | None,
                     places: dict[str, int]) -> int:
    a = main_screen(rng, lay, st, None, ctx)
    # The map's renderer (map_grid_object, a global object), whose redraw of
    # the whole map (its slot 0x110) a key asks for.
    st.write(places["map_grid_object"], d(vtable_of(lay, st, {0x110: "thiscall0"}, guests)))
    # The flak units' vector (a std::vector of unit ids, which an air
    # action's flight over a tile resizes): empty, as each flight leaves it,
    # with its storage or none yet.
    first = lay.place(0x10, 0) if rng.random() < 0.7 else 0
    st.write(places["flak_units"] + 4, d(first) + d(first) + d(first + 0x10 if first else 0))
    st.write(a, d(vtable_of(lay, st, {0x124: "thiscall0"}, guests)))
    control = a + 0x5450
    st.write(control, d(vtable_of(lay, st, {0x124: "thiscall0"}, guests)))
    for part in (0x98D8, 0x8B30, 0x845C):
        st.write(control + part, d(vtable_of(lay, st, {0x4: "thiscall1"}, guests)))
    st.write(a + 0x59D5, bytes([rng.randrange(2)]))
    st.write(a + 0x4DB8, d(rng.choice((-1, 0, 1, 2, 3))))
    st.write(a + 0x2E194, d(rng.randrange(11)))
    st.write(a + 0x2E198, bytes([rng.randrange(2)]))
    st.write(a + 0x4ECC, d(rng.choice((0, 0, 1, 0x7F00))) + bytes([rng.choice((0, 0, 1))]))
    st.write(a + 0x4E98, d(rng.randrange(20)) + d(rng.randrange(20)))
    # The flag that selecting a unit clears (main_screen.h, unknown_4e80),
    # which a key's path reads.
    st.write(a + 0x4E80, bytes([rng.randrange(2)]))
    st.write(a + 0x2E150, bytes(0x14))
    unit = (ctx or {}).get("query", {}).get("unit", 0)
    # The unit's vtable: its AI's liking of a telepad (0x2c, as the commands'
    # world has it) and its teleport by a pad (0x50), which an action
    # calls, callbacks.
    if unit:
        st.write(unit, d(vtable_of(lay, st, {0x2C: "unit_count_2c", 0x50: "thiscall3"}, guests)))
    rules = (ctx or {}).get("unit-rules")
    # A bombard's odds divide by the bombarder's strength plus the city's
    # defence, the RULE's citizen or building bonus times its tiles' bonuses
    # (docs/re/combat.md, "Bombardment"): a rules file whose bombarding unit
    # has no strength and whose city no defence is one in which the game
    # cannot bombard a city. Where the unit's type has none, the city's
    # defence is the standard rules' (16, docs/re/bic.md).
    if unit and rules:
        from . import invariants, unit_queries
        mem = invariants.Memory(st.writes)
        kind = mem.s32(unit + unit_queries.UNIT["type"])
        if kind is not None and 0 <= kind < rules["n"] and \
                not mem.s32(rules["types"] + UNIT_TYPE_SIZE * kind + unit_queries.TYPE["bombard_strength"]):
            for name in ("scenario_citizen_defence_bonus", "scenario_building_defence_bonus"):
                if name in places:
                    st.write(places[name], d(16))
    # The unit that a player's new unit's stub gives (city_turn.SPAWNED_UNIT,
    # an upgrade's or a rescued captive's): of a type of a units' world.
    if rules:
        from . import city_turn, unit_queries
        spawned = Sparse(unit_queries.FULL_UNIT_SIZE)
        from . import world
        world.unit_init(spawned)
        spawned[0x38D] = 0
        spawned.pack_into("<i", unit_queries.UNIT["type"], rng.randrange(rules["n"]))
        spawned.pack_into("<i", unit_queries.UNIT["owner"], rng.randrange(4))
        at = lay.place(len(spawned), 0)
        st.write(at, spawned)
        st.write(city_turn.SPAWNED_UNIT, d(at))
    # The game's popup (get_popup_form's stub's), in which a command asks
    # (its text, 0x170, and its showing's slot, 0x184).
    from . import city_turn as turn
    form = game_popup(rng, lay, st, None, places, guests)
    st.write(form, d(vtable_of(lay, st, {0x170: "popup_text", 0x184: "thiscall0"}, guests)))
    st.write(turn.POPUP_FORM, d(form))
    # The city screen not shown (window_shown's first result), most of the
    # time, where the key would end.
    if ctx is not None and rng.random() < 0.85:
        ctx["first-results"] = [0]
    # The city of the modes of a city: one the city list has.
    listed = (ctx or {}).get("city-query", {}).get("listed")
    if listed:
        st.write(a + 0x4EAC, d(rng.choice(listed)))
    keep = [True, False][edge] if edge is not None else rng.random() < 0.85
    st.write(a + 0x4D74, d(unit if keep else 0))
    # The menu bar of the main screen, with the game's menu's items.
    if "menu_bar" in places:
        menu_bar(rng, lay, st, places, rng.randrange(1, 13))
    for k in range(50):
        st.write(a + 0x590 + 0x170 * k + 4, b"\0")
    return a


MENU_ITEMS, MENU_ITEM, MENU_COUNT = 0x578, 0x1C, 0x2184


def menu_bar(rng: random.Random, lay, st, places: dict[str, int], n: int):
    """The menu bar's context menu (context_menu.h) with `n` items, as its
    adds leave them: each a text of the heap, an id of its own (the drag's
    item -2 among them now and then) and flags, the free slots after them
    without a text and of id -1, as the menu's clear leaves them."""
    ids = rng.sample(range(0x100, 0x200), n)
    if n and rng.random() < 0.5:
        ids[rng.randrange(n)] = -2
    items = bytearray()
    for k in range(0x100):
        if k < n:
            text = lay.place(8, 0)
            st.write(text, b"Item%02x\0" % k)
            items += struct.pack("<IIiIIii", text, 0, ids[k], rng.choice((0, 0, 1, 2)), 0, 0, 0)
        else:
            items += struct.pack("<IIiIIii", 0, 0, -1, 0, 0, 0, 0)
    st.write(places["menu_bar"] + MENU_ITEMS, bytes(items))
    st.write(places["menu_bar"] + MENU_COUNT, d(n))


def main_screen_menu(rng: random.Random, lay, st, edge: int | None, guests: dict[str, int], ctx: dict,
                     places: dict[str, int]) -> int:
    """The main screen of a units' world (main-screen-keys) whose tile's
    unit (main_screen_unit_at's) is the world's unit, mostly; the scenario's
    unit types the world's (named, some a strategy of another); the menu's
    list of units empty; and the menu bar's context menu empty, which the
    stubs of its adding fill and of its open choose from."""
    a = main_screen_keys(rng, lay, st, edge, guests, ctx, places)
    q, n = ctx["query"], ctx["unit-rules"]["n"]
    st.write(a + 0x5000, d(q["unit"] if rng.random() < 0.9 else 0))
    st.write(places["scenario_unit_type_count"], d(n))
    # Each type its own, or a strategy of another (base_type), and a name.
    types = ctx["unit-rules"]["types"]
    for t in range(n):
        st.write(types + UNIT_TYPE_SIZE * t + 8, b"Type%d\0" % t)
        st.write(types + UNIT_TYPE_SIZE * t + 0xA0, d(-1 if rng.random() < 0.8 else rng.randrange(n)))
    st.write(places["menu_unit_items"], bytes(0x10))
    # The menu empty, as its clear leaves it, for the stubs to add to.
    menu_bar(rng, lay, st, places, 0)
    # The units' own names (unit.h, 0x74), which the menu sorts them by:
    # empty, as their init leaves them, or one the player gave.
    from . import invariants
    mem = invariants.Memory(st.writes)
    for u in {q["unit"], *q.get("stack", ()), *q.get("near", ())}:
        if u and mem.read(u + 0x74, 1) is None:
            st.write(u + 0x74, rng.choice((b"\0", b"\0", b"Explorer\0")))
    # The world's cities are records of the few fields the units' queries
    # read (player_queries.CITY_SIZE); the menu of a city's tile reads its
    # rally point too (city.h, 0x1d8 and 0x1dc), which it offers to clear:
    # each city whole, its owner kept, and its rally point -1, as a new city
    # has and an improvement's order leaves, or a tile of the map.
    from . import player_queries as pq
    lst = places.get("city_list")
    slots = lst and mem.read(lst + pq.CITY_LIST_SLOTS, 4)
    last = lst and mem.read(lst + pq.CITY_LIST_LAST, 4)
    if slots and last:
        slots = int.from_bytes(slots, "little")
        for k in range(int.from_bytes(last, "little", signed=True) + 1):
            item = mem.read(slots + 8 * k + 4, 4)
            owner = item and mem.read(int.from_bytes(item, "little") - pq.CITY_ITEM + pq.CITY_OWNER, 1)
            if owner is None:
                continue
            city = Sparse(CITY_SIZE)
            city[pq.CITY_OWNER] = owner[0]
            # Its slot (0x20), place (0x24), status (0x30: disorder,
            # celebration) and name (0x1e0), which the menu's lines show.
            city[0x20:0x28] = d(k) + struct.pack("<hh", rng.randrange(8), rng.randrange(8))
            city[0x30:0x34] = d(rng.choice((0, 0, 0, 1, 2)) | rng.choice((0, 0, 0x100, 0x10000)))
            city[0x1E0:0x1E0 + 24] = (b"City %d" % k).ljust(24, b"\0")
            at = (-1, -1) if rng.random() < 0.6 else (rng.randrange(8), rng.randrange(8))
            city[0x1D8:0x1E0] = d(at[0]) + d(at[1])
            c = lay.place(CITY_SIZE, 0)
            st.write(c, city)
            st.write(slots + 8 * k + 4, d(c + pq.CITY_ITEM))
    return a


CITY_SIZE = 0x544  # city.h

GUI_SIZE = 0x16CE4 + 42 * 0x6DC
GUI_COMMANDS, GUI_TEXTS, GUI_LABELS = 0x16CE4, 0x4258, 0x1294
GUI_BUTTONS = [0x845C + 0x6D4 * k for k in range(12)]
COMMAND_BUTTON_SIZE = 0x6DC
# The status panel's rectangles: the game's at 1024 by 768 and another,
# and a small one.
GUI_STATUS = ((700, 560, 1024, 768), (690, 600, 1000, 740), (0, 0, 40, 30))
GUI_SCREEN = (1024, 768)


def button_at(rng: random.Random, lay, st, a: int, guests: dict[str, int]):
    """A button's vtable (open, close and refresh callbacks) and tooltip,
    none or a string of the heap, which the setter frees."""
    st.write(a, d(vtable_of(lay, st, {0x4: "thiscall1", 0x8: "thiscall0", 0x124: "thiscall0"}, guests)))
    tip = 0
    if rng.random() < 0.5:
        tip = lay.place(8, 0)
        st.write(tip, b"Tooltip\0")
    st.write(a + 0x5F8, d(tip))


def main_gui(rng: random.Random, lay, st, edge: int | None, guests: dict[str, int], ctx: dict | None,
             places: dict[str, int]) -> int:
    # The advisors (a global object, its vtable its first word), whose run
    # (slot 0x110) a button opens.
    st.write(places["advisors"], d(vtable_of(lay, st, {0x110: "window_run"}, guests)))
    a = lay.place(GUI_SIZE, 0)
    st.write(a, d(vtable_of(lay, st, {0x124: "thiscall0"}, guests)))
    for b in GUI_BUTTONS:
        button_at(rng, lay, st, a + b, guests)
    for k in range(42):
        b = a + GUI_COMMANDS + COMMAND_BUTTON_SIZE * k
        button_at(rng, lay, st, b, guests)
        st.write(b + 0x6D4, d(rng.choice(unit_commands.COMMANDS)) + d(rng.randrange(65)))
    for k in range(29):
        st.write(a + GUI_LABELS + 0x104 * k, b"Label %d\0" % k)
    for k in range(65):
        st.write(a + GUI_TEXTS + 0x104 * k, b"Command %d\0" % k)
    nav = a + 0x10720
    st.write(nav + 4, d(nav + rng.choice((0x18, 0x2D0))))
    for at in (0x10638, 0x10648, 0x10658):
        st.write(a + at, d(rng.randrange(2)))
    st.write(a + 0x584, bytes([rng.randrange(2), rng.randrange(2)]))
    rect = GUI_STATUS[edge] if edge is not None else rng.choice(GUI_STATUS[:2] * 4 + GUI_STATUS[2:])
    st.write(a + 0x13FE8, b"".join(d(v) for v in rect))
    if ctx is not None:
        ctx["gui"] = rect
    return a


def gui_point(rng: random.Random, ctx: dict | None, axis: int, edge: int | None) -> int:
    """A click's x (axis 0) or y about the status panel: its edges and its
    boxes' (the turn's end at its left, 0x2f by 0x1c, from its middle; the
    units' picture 0x1b in), inside, outside, or anywhere."""
    if not ctx or "gui" not in ctx:
        raise RuntimeError("a gui-x or gui-y needs a main-gui before it")
    left, top, right, bottom = ctx["gui"]
    if ctx.get("function") == "main_gui_click_status_panel" and rng.random() < 0.5:
        # Click the unit picture as well as the panel's unrelated boxes.
        # All generated icons are 32..64 pixels high, so the middle of the
        # smallest one's visible band also lies inside each larger one.
        v = left + 0x1B + rng.randrange(32) if axis == 0 else top + (bottom - top) // 4 - 0x14 - 4
        return min(max(v, 0), GUI_SCREEN[axis] - 1)
    lo, hi = (left, right) if axis == 0 else (top, bottom)
    middle = (bottom - top) // 2 + top
    edges = [left, left + 0x2F, left + 0x30, left + 0x1B, right - 0x1B] if axis == 0 else \
        [middle, middle + 1, middle + 0x1C, middle + 0x1D, top + (bottom - top) // 4 - 0x14]
    e = edge if edge is not None else rng.choices(range(5), (3, 6, 1, 1, 1))[0]
    v = [rng.choice(edges) + rng.choice((-1, 0, 0, 1)), rng.randrange(lo, hi + 1), lo - rng.randrange(1, 50),
         hi + rng.randrange(1, 50), rng.randrange(GUI_SCREEN[axis])][e]
    # A click is on the screen (1024 by 768, as GUI_STATUS's).
    return min(max(v, 0), GUI_SCREEN[axis] - 1)


def map_cities(rng: random.Random, lay, st, places: dict[str, int], ctx: dict, x: int, y: int):
    """Put a listed city on an on-map lookup's tile, as founding does."""
    from . import gen_overrides, unit_queries, world
    m = ctx["world-map"]
    if not 0 <= x < m["width"] or not 0 <= y < m["height"] or (x + y) & 1 or rng.random() < 0.3:
        return
    slots = unit_queries.read32(st, places["city_list"] + 4)
    last = unit_queries.read32(st, places["city_list"] + 0x10)
    if last == M32:
        return
    cities = [i for i in range(gen_overrides.ID_SLOTS) if i <= last and
              unit_queries.read32(st, slots + 8 * i + 4)]
    if not cities:
        return
    cid = rng.choice(cities)
    item = unit_queries.read32(st, slots + 8 * cid + 4)
    st.write(item - gen_overrides.ID_LIST_ITEM + 0x24, struct.pack("<HH", x, y))
    owner_at = item - gen_overrides.ID_LIST_ITEM + 0x28
    owner = next(data[owner_at - at] for at, data in reversed(st.writes) if at <= owner_at < at + len(data))
    index = (m["width"] // 2) * y + x // 2
    data = world.world_tile(rng, m["vtable"])
    flags = world.TILE.get(data, "flags", 1)
    world.TILE.set(data, "flags", flags & ~0xFF00 | 2 << 12 | 2 << 8, 1)
    tile = lay.place(len(data), 0)
    st.write(tile, data)
    m["tiles"][index] = tile
    st.write(m["array"] + 4 * index, d(tile))
    st.write(tile + world.TILE.offset("city"), struct.pack("<h", cid))
    st.write(tile + world.TILE.offset("territory"), bytes([owner]))
    st.write(tile + 0x21, bytes([owner]))


def value(rng: random.Random, lay, st, base: str, edge: int | None, places: dict[str, int],
          guests: dict[str, int], ctx: dict | None = None) -> int:
    """A value of one of KINDS."""
    # The interface allocates its popups' texts, strings and objects
    # unchecked (operator new): the game would crash on a failed
    # allocation.
    if ctx is not None:
        ctx["allocations-hold"] = True
    if base == "popup-texts":
        return texts(rng, lay, st, places, edge)
    if base == "popup-choices":
        return choices(rng, lay, st, edge)
    if base == "popup-object":
        return popup(rng, lay, st)
    if base == "context-menu":
        return menu(rng, lay, st, edge, guests)
    if base == "menu-text":
        return menu_text(rng, lay, st, edge)
    if base == "popup-show":
        return show(rng, lay, st, edge, places, guests)
    if base == "ui-font":
        return font(rng, lay, st, guests)
    if base == "name-list":
        return name_list(rng, lay, st, edge, places)
    if base in ("list-box", "list-box-base"):
        return list_box(rng, lay, st, edge, places, guests) + (LIST_BOX_BASE if base == "list-box-base" else 0)
    if base == "window":
        return window(rng, lay, st, edge, places, guests)
    if base in map_view.KINDS:
        return map_view.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in city_screen.KINDS:
        return city_screen.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in advisors.KINDS:
        return advisors.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in diplomacy_screen.KINDS:
        return diplomacy_screen.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in front_end.KINDS:
        return front_end.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_drawing_helpers.KINDS:
        return engine_drawing_helpers.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_surface_text.KINDS:
        return engine_surface_text.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_list_box.KINDS:
        return engine_list_box.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_check_box.KINDS:
        return engine_check_box.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_choice_draw.KINDS:
        return engine_choice_draw.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_list_box_draw.KINDS:
        return engine_list_box_draw.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_menus.KINDS:
        return engine_menus.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_list_controls.KINDS:
        return engine_list_controls.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_control_parts.KINDS:
        return engine_control_parts.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_text_fields.KINDS:
        return engine_text_fields.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_controls.KINDS:
        return engine_controls.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_windows.KINDS:
        return engine_windows.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_window_parts.KINDS:
        return engine_window_parts.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_legacy.KINDS:
        return engine_legacy.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_leftovers.KINDS:
        return engine_leftovers.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_window_drawing.KINDS:
        return engine_window_drawing.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_window_pointer.KINDS:
        return engine_window_pointer.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_window_create.KINDS:
        return engine_window_create.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in drawing.KINDS:
        return drawing.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_movies.KINDS:
        return engine_movies.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_lines.KINDS:
        return engine_lines.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_picker.KINDS:
        return engine_picker.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_edit_field.KINDS:
        return engine_edit_field.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_edit_field_input.KINDS:
        return engine_edit_field_input.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_check_box_form.KINDS:
        return engine_check_box_form.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_text_field_group.KINDS:
        return engine_text_field_group.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_picker_shown.KINDS:
        return engine_picker_shown.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_drop_list.KINDS:
        return engine_drop_list.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_fonts.KINDS:
        return engine_fonts.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_audio.KINDS:
        return engine_audio.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_audio_policy.KINDS:
        return engine_audio_policy.value(rng, lay, st, base, edge, places, guests, ctx)
    if base in engine_text.KINDS:
        return engine_text.value(rng, lay, st, base, edge, places, guests, ctx)
    if base == "main-screen":
        return main_screen(rng, lay, st, edge, ctx)
    if base == "main-screen-keys":
        return main_screen_keys(rng, lay, st, edge, guests, ctx, places)
    if base == "main-screen-menu":
        return main_screen_menu(rng, lay, st, edge, guests, ctx, places)
    if base == "main-gui":
        return main_gui(rng, lay, st, edge, guests, ctx, places)
    if base == "debug-unit-types":
        # The scenario's unit types (PRTO), three, as their reader leaves
        # real scenarios' (rules.unit_type).
        from . import ranges, rules, world
        records = [rules.unit_type(rng, lay, st, None) for _ in range(3)]
        size = world.UNIT_TYPE.size
        a = lay.place(size * len(records), 0)
        st.write(a, b"".join(bytes(r) for r in records))
        for k, r in enumerate(records):
            for at in (world.UNIT_TYPE_LISTS[0], world.UNIT_TYPE_LISTS[2]):
                if r.unpack_from("<I", at + world.INT_LIST.offset("first"))[0]:
                    ranges.reached(st, a + size * k + at + world.INT_LIST.offset("first"),
                                   "a telepad list the PRTO reader allocated for a count the file gives "
                                   "(bic.md, PRTO), which the teleport reads (docs/re/units.md)")
        return a
    if base == "debug-experience":
        # The scenario's experience levels (EXPR, 0x2c bytes, its name at 4),
        # as many as the debug menu lists at most, each its name.
        size, name_at, n = 0x2C, 4, 4
        data = Sparse(size * n)
        for k in range(n):
            data[size * k + name_at:size * k + name_at + 32] = (b"Level %d" % k).ljust(32, b"\0")
        a = lay.place(len(data), 0)
        st.write(a, data)
        return a
    if base == "gui-button":
        e = edge if edge is not None else rng.choices(range(4), (12, 6, 1, 1))[0]
        # The buttons pass their own ids, never a negative one, which the
        # original would take for a command button before the first.
        return [rng.randrange(42), rng.randrange(0x2A, 0x3C), 0x3B, 41][e]
    if base in ("gui-x", "gui-y"):
        return gui_point(rng, ctx, 0 if base == "gui-x" else 1, edge)
    if base == "gui-unit":
        unit = (ctx or {}).get("query", {}).get("unit", 0)
        return unit if (edge if edge is not None else int(rng.random() < 0.85)) else 0
    if base == "gui-icons":
        # Eight sprites, of which unit_icon_index's stub gives one: their
        # widths at 0x18 and heights at 0x1c, never 0 (the icons' art cuts
        # them at their size, which the panel's click divides by).
        a = lay.place(8 * 0x2C, 0)
        for k in range(8):
            st.write(a + 0x2C * k + 0x18, d(rng.choice((32, 40, 48, 64))) + d(rng.choice((32, 40, 48, 64))))
        return a
    if base == "tile-info":
        a = lay.place(0xC74, 0)
        st.write(a, d(vtable_of(lay, st, {0x4: "thiscall1", 0x110: "window_run"}, guests)))
        st.write(a + 0x5A0, d(vtable_of(lay, st, {0x4: "thiscall1", 0x8: "thiscall0"}, guests)))
        # The map's vtable, whose slot 0x28 the box asks [guess: whether the
        # map is zoomed out]: the map world leaves it random bytes.
        if ctx is not None:
            ctx.setdefault("map-words", {})[0] = vtable_of(lay, st, {0x28: "thiscall0"}, guests)
        # The map's grid object, a global object whose vtable's slot 0x118
        # draws the tile.
        st.write(places["map_grid_object"], d(vtable_of(lay, st, {0x118: "thiscall6"}, guests)))
        return a
    if base == "popup-line":
        e = edge if edge is not None else rng.randrange(len(POPUP_LINES) + 1)
        if e == len(POPUP_LINES):
            return 0
        a = lay.place(len(POPUP_LINES[e]) + 1, rng.randrange(4))
        st.write(a, POPUP_LINES[e] + b"\0")
        return a
    if base == "short-names":
        a = lay.place(0x1000, 0)
        st.write(a, (b"Name\0" * 0x334)[:0x1000])
        return a
    if base == "label-table":
        # Each label its own text, its offset in the table.
        labels = lay.place(8 * LABELS, 0)
        st.write(labels, b"".join(b"L%03x:\0\0" % (4 * k) for k in range(LABELS)))
        a = lay.place(4 * LABELS, 0)
        st.write(a, b"".join(d(labels + 8 * k) for k in range(LABELS)))
        if ctx is not None:
            ctx["text-labels"] = (labels, 8 * LABELS)
        return a
    if base == "text-buffer":
        # The labels' text is the text buffer's, whose check of a label's
        # pointer keeps it within (text_buffer_check_ptr).
        if not ctx or "text-labels" not in ctx:
            raise RuntimeError("a text-buffer global needs a label-table before it")
        start, size = ctx["text-labels"]
        # Marked as a world's buffer, which text_buffer_check_ptr's stub
        # checks labels against (gen_overrides.TEXT_BUFFER_MARK).
        st.write(TEXT_BUFFER_MARK, d(TEXT_BUFFER_MAGIC))
        buf = Sparse(TEXT_BUFFER_SIZE)
        buf[8:12] = d(start)
        buf[0x10:0x14] = d(size)
        return buf
    if base == "key-code":
        # Letters half the time, as most keys are.
        group = KEY_CODES[edge % len(KEY_CODES) if edge is not None else
                          rng.choice((0, 1, 2, 3, 4, 4, 4, 4))]
        mods = rng.choice((0, 0, 0x10000, 0x20000, 0x30000))
        return rng.choice(group) | mods
    if base == "key-char":
        e = edge if edge is not None else rng.randrange(4)
        return rng.randrange(256) if not e else rng.choice(KEY_CHARS[:14] if e > 1 else KEY_CHARS)
    if base == "main-screen-units":
        return main_screen_units(rng, lay, st, edge, places, guests, ctx)
    if base == "main-screen-unit":
        e = edge if edge is not None else rng.randrange(3)
        if e == 1 or not _screen_units:
            return 0
        return rng.choice(_screen_units)
    if base == "window-control":
        e = edge if edge is not None else rng.randrange(3)
        if e == 0 and _window_controls:
            return rng.choice(_window_controls)
        return control(rng, lay, st, guests) if e < 2 else 0
    if base == "list-box-parent":
        # A list box always has its window, as the callers attach it.
        return list_box_parent(rng, lay, st, guests)
    if base == "list-box-text":
        text = LIST_BOX_TEXTS[edge if edge is not None else rng.randrange(len(LIST_BOX_TEXTS))]
        a = lay.place(len(text) + 1, 0)
        st.write(a, text + b"\0")
        return a
    if base in ("text-field", "text-field-made"):
        a = lay.place(0x1970, 0)
        st.write(a, d(vtable_of(lay, st, {0x124: "thiscall0"}, guests)))
        e = edge if edge is not None else rng.randrange(3)
        if base == "text-field-made":
            e += 1
        buffer = 0
        if e:
            buffer = lay.place(0x40, 0)
            st.write(buffer, b"Old text\0")
        st.write(a + 0x1934, d(buffer))
        st.write(a + 0x193C, d(rng.choice((0, 1, 4, 12, 0x3F))))
        return a
    if base == "control-list":
        n = edge if edge is not None else rng.randrange(4)
        nodes = [lay.place(0x10, 0) for _ in range(n)]
        for k, node in enumerate(nodes):
            st.write(node, d(rng.getrandbits(32)) + d(0x11 + k) + d(rng.getrandbits(32)) + d(nodes[(k + 1) % n]))
        a = lay.place(0x14, 0)
        k = rng.randrange(n) if n else 0
        st.write(a, d(rng.getrandbits(32)) + d(nodes[0] if n else 0) + d(nodes[k] if n else rng.getrandbits(32))
                 + d(n) + d(k))
        return a
    if base == "name-list-memory":
        a = lay.place(0x30, 0)
        st.write(a + 4, d(places["name_list_vbtable"]))
        return a
    if base == "name-item":
        a = lay.place(0x18, 0)
        name = 0
        if (edge if edge is not None else rng.randrange(2)):
            name = lay.place(6, 0)
            st.write(name, b"Name!\0")
        st.write(a, d(places["name_item_vbtable"]) + d(name))
        st.write(a + 0x10, d(places["name_item_vtable"]) + d(0))
        return a
    if base == "game-popup":
        return game_popup(rng, lay, st, edge, places, guests)
    if base == "button-tooltip":
        a = lay.place(0x6D4, 0)
        tip = 0
        if (edge if edge is not None else rng.randrange(2)):
            tip = lay.place(8, 0)
            st.write(tip, b"Tooltip\0")
        st.write(a + 0x5F8, d(tip))
        return a
    raise RuntimeError(base)
