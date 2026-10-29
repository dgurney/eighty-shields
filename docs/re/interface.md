# The interface in Civ3Conquests.exe

The code of the game's screens: the windows, forms and controls that every
screen is built of, and the popups and menus that the rules show. It draws
through the engine's surface (`docs/re/engine.md`, "The engine's surface")
and jgl (`docs/re/jgl.md`). #239 tracks its rewrite; this file holds what
the hand-written parts (`civ3/ui/`) do, with the evidence.

Steam's interface code is compiled without optimisation: every method keeps
its frame, and getters and setters of one field are functions of their own.
GOG's is optimised and inlines most of those. Where a callee exists in one
release only, the hand-written code does its work itself in both
(`docs/ARCHITECTURE.md`, "Hand-written functions"). Names with a class
prefix are C3X's (`docs/research/community-re.md`), as guides.

Addresses are Steam / GOG.

## The classes

All are MSVC classes, declared flat in `civ3/include/civ3/ui/`; each starts
with the one it derives from.

| Class | Size | Constructor | Header |
|---|---|---|---|
| window | 0x274 | 0x0061a5d0 / not looked for | `controls.h`, `Window` |
| form (C3X's Base_Form) | 0x574 | `popup_part_construct` 0x006180d0 / 0x00601e20 | `controls.h`, `Form` |
| control | 0x630 | `control_construct` 0x00625040 / 0x0060ad90 | `controls.h`, `Control` |
| button | 0x6d4 | `button_construct` 0x00623c40 / 0x00609f50 | `controls.h`, `Button` |
| popup (C3X's PopupForm) | 0x2134 | `popup_construct` 0x0062b5a0 / 0x0060f760 | `popup.h`, `Popup` |
| the game's popup form | 0x26b4 | | `popup.h`, `GamePopup` |
| context menu | at least 0x21a0 | | `context_menu.h`, `ContextMenu` |

The window is the base: its fields from 0x0a0 (its style, bit 2 a window
drawn in its parent), 0x130 (its parent, or null for one of its own), 0x14c
(its title, a block of the heap), 0x180 to 0x194 (its frame's sizes, from
the window's defaults at Steam 0x0074cedc) and 0x1bc to 0x1c8 (the rectangle
it covers) are the ones the hand-written code reads. The form adds the
engine's surface at 0x274, which it is drawn from: the form's width and
height are its jgl surface's (slots 0xd8 and 0xdc, 0 without one; Steam
0x0061a0d0 and 0x0061a100 through 0x00422bd0 and 0x006168a0, which GOG
inlines). The screen's are jgl's object's slots 0xa8 and 0xac, 0 without
jgl (Steam 0x00619f10 and 0x00619f40). The form's constructor writes the
fields from 0x52c to 0x570 and takes 0x56c from Steam 0x00ccebf8.

### The window's vtable

The slots the hand-written code calls, all thiscall (`Window`'s and
`popup.cpp`'s `PopupSlot`). Their purposes are named from what they are
called around, and are guesses but where said:

| Slot | Arguments | Called |
|---|---|---|
| 0x04 | (0) | to draw it: after a button is made, a popup's choices and buttons as it is shown (3 for the popup itself) |
| 0x08 | () | to hide it: a popup's buttons once made, the popup after its loop |
| 0x10 | () | when it lets go of the input it held (`input_capture`) |
| 0x58 | () | after a popup's place is set |
| 0x110 | (flags, a, 0) | the modal loop: runs until the window closes, and returns whether it was cancelled (a popup) |
| 0x124 | () | after its fonts are set |
| 0x170 | (...) | a button's reset before it is made anew; a popup's text from a script (script, key, a, b, flags, c) |
| 0x174 | () | after a popup's loop |
| 0x184 | () | a popup's readiness: 0, or an error that stops its showing |
| 0x18c, 0x190 | () | before and after a popup's window is made |
| 0x198 | (&x, &y, &toggle) | where a popup's buttons start |
| 0x19c | () | whether a popup can be shown (the game's popup form's is `popup_begin_showing`) |

## The button

`button_construct()` (thiscall, 0x00623c40 / 0x00609f50) constructs the
control, then sets the button's vtables (`button_vtable`,
`button_part_vtable`), 0x630 to 1000, 0x634 to -1, 0x638 to the name
"mouseoverleft" (`str_mouseoverleft` [guess: the sound of the mouse over
it]), 0x574, 0x578, 0x660 and 0x664 to 0, and for each of three states
0x63c to -1, 0x654 to 0 and ten colours (at 0x648 and 0x668 to 0x6c8) from
the buttons' defaults (`button_colors`, three of each of ten kinds). It
returns `this`.

`button_create(text, id, x, y, width, height, parent, toggle)` (0x00625450 /
0x0060b050, C3X's Button_initialize) calls the reset slot 0x170 first. A
null parent is error 3. A text is copied into a block of the heap (4 if the
heap has none) at 0x5f4. The window is made by `window_create` (0x00618490
/ 0x00602030; Steam through a wrapper of its own, 0x006262f0) with (x, y,
width, height, 0, 0x1000220 or with a toggle's 0x8000, parent, 0, 0); its
error is returned. Then the id is kept at 0x5e8, the surface's text styles 0
to 2 take the buttons' defaults (`button_text_colors`, `button_shadow_colors`,
`button_shadow_dx`, `button_shadow_dy`; Steam's setters 0x00611290,
0x006112d0, 0x00611320, which GOG's calls too, write the surface's four
fields of a style, `docs/re/engine.md`), its fonts the buttons' three
(`button_fonts`, through `surface_set_font`), it is drawn (slot 4 with 0) and
0 is returned. GOG's table of the text styles straddles 0x00730000, which is
why the defaults are four globals.

`button_set_tooltip(text)` (0x00625850 / 0x0060b370) frees the old tooltip
at 0x5f8 and copies `text`, or none, into a block of the heap: 0, or 4.

The control's settings at 0x5fc to 0x610 are set by Steam's setters of one
field each, which return the old value (0x006299f0, 0x00629a20, 0x00629a50,
0x00629a80, 0x006319b0, 0x00631980) and which GOG inlines; its colours by
ten setters of three fields (0x006319e0 to 0x00631be0, and 0x00629b20 for
0x698), and its pictures (0x654 to 0x65c) by 0x00629ae0. A button's text's
styles go through `button_set_text_style0`, `1` and `2` (0x006255f0 /
0x0060b1c0, 0x00625650 / 0x0060b200, 0x006256b0 / 0x0060b240), which set the
surface's palette (`surface_set_palette`) and a style, only for a button in
a parent.

## The popup

### Its fields

From its constructor and `popup_show` (`PopupLayout` lists them all):

- 0x590 to 0x5a0: the owner window it is shown in (or null) with the place
  and the two sizes (`popup_set_choice_height`, `popup_set_choice_spacing`)
  it takes there, from `popup_owner` and `popup_owner_size`; a popup whose
  owner `cursor_busy` refuses has none, and loses its flag 0x100000;
- 0x5bc: the frame it is laid out in, itself from the constructor; 0x5c0
  its result, 0x5c8 its window's title;
- 0x5dc and 0xcb0: its OK and Cancel buttons; 0x1388: eight pointers to
  the buttons of its choices, which `popup_show` makes with operator new;
- 0x13d4: its picture, a sprite (+0x18 its width, +0x1c its height);
- 0x13e8: a name list of the choices' buttons' texts; 0x1418: a name list
  of its text's lines (`popup_add_text`);
- 0x1468: its list of choices, a form with two virtual bases (vbtable at
  0x146c, entries at +4 and +8), constructed by `popup_choices_construct`
  (0x00639800 / 0x00619150) and of a kind at 0x166c (0x1468 + 0x204):
  2 a list box, 1, 4, 8 and 16 kinds of text lines; its second base's
  flags at +0x24, its lines' list at +0xc0;
- 0x1ce8 and 0x1e00: what the hook at 0x1f18 (`popup_choices_hook`) is
  called with (cdecl, (states, shown)) as the popup is shown and hidden;
- 0x1f7c its window's style (`popup_style`), 0x1f80 its flags (`Popup::Flag`);
- 0x1f8c to 0x1fd8: its place and size, its buttons' size, gap and place
  from the bottom, and where it wants to be (0x1000 centred, negative from
  the right or bottom, 0x2000 kept by `popup_set_position`);
- 0x1fe8 to 0x2034: its text's fonts and four styles; 0x2044 to 0x2088:
  its buttons' fonts, three text styles (a palette index for the colour)
  and settings; 0x2090 and 0x209c: the OK and Cancel buttons' pictures
  (all three, or their colours); 0x20a8: its buttons' colours; 0x2120 to
  0x212c: the OK and Cancel buttons' texts and tooltips, blocks of the
  heap; 0x2130: its parent window by default (`popup_parent`).

### The functions

| Function | Steam | GOG | |
|---|---|---|---|
| `get_popup_form()` | 0x004a6790 | 0x0049fc50 | the game's popup form, `popup_form` (Steam 0x009d9d48) |
| `popup_set_text_key(script, key, a, b, flags)` | 0x0047ccc0 | 0x00495840 | the text slot 0x170 with those and 0 |
| `popup_form_set_text(script, key, a, b, flags, c)` | 0x0047d220 | 0x0047a430 | the text slot with all six; GOG's is a jump to it |
| `popup_add_text(text, first)` | 0x0062ce00 | 0x00610b30 | below |
| `popup_add_choice(text, value)` | 0x00639ad0 | 0x006193a0 | on the list of choices: below |
| `popup_construct()` | 0x0062b5a0 | 0x0060f760 | below |
| `popup_show(no_run, a)` | 0x0062daf0 | 0x00611530 | below |
| `popup_begin_showing()` | 0x004a6080 | 0x0049f5c0 | the game's popup form's slot 0x19c, below |

`popup_add_text(text, first)` returns 3 for no text. A leading "^" sets the
line's alignment (the list item's 0x20): "^" alone 3, "^" before another
byte 1, "^^" 2, and the byte after it is skipped too if it is a third "^";
the text after the prefix is the line. The line goes into the text list at
0x1418, last by the name list's add (`name_list_add`, its item's text, the
alignment and 0 at the list's 0x1c to 0x24, which Steam's 0x00627360 sets
and GOG inlines), or first (`first`) by `name_list_add_first` (0x0063d480 /
0x0061b850), which adds it and rotates the list. 1 if the list took it,
else 0.

`popup_add_choice(text, value)`: a list box (kind 2) takes the row
(`list_box_add(text, value, 0)`); the kinds of text lines (1, 4, 8, 16)
take it through `choice_list_add` (0x00627020 / 0x0060c840, on the second
base) and others none, 0.

`popup_construct()` constructs the form, the member at 0x5a4
(`popup_5a4_construct`), the two buttons, the member at 0x13a8, the two name
lists (`name_list_construct`, which GOG's inlines), the list of choices and
the table at 0x1f1c; then it sets its vtables, copies its defaults (the
`popup_*` globals of `civ3/overrides.toml`; the text's margins at 0x1448
take `popup_text_margins` with its last two swapped, in both releases),
clears its member at 0x13a8 (`popup_13a8_destruct`) and, with an owner, sets
the choices' sizes and place to its owner's and the second base's flags'
bits 0 and 1. It returns `this`.

`popup_show(no_run, a)`:

1. -1 unless slot 0x19c lets it be shown. A list of choices without lines
   gets the kind -1, one whose second list holds more than one line and has
   no owner 8. Its owner, if `cursor_busy` takes it, gives the choices'
   sizes and place (as the constructor's); otherwise it has none.
2. Slot 0x184's error is returned; with `no_run` or quiet (0x8000), 0.
3. If it is its own frame: slot 0x18c, its window made by `window_create`
   in its owner or default parent, with its style and the frame's sizes in
   a local (0x800, framed without an owner unless its frame has no top,
   0x400000 with one, topmost by `window_topmost`, 0x10000 with a picture,
   0x1000 hidden or not now, 0x80000 unframed or with an owner); its text's
   four styles in white (jgl's pixel format, Steam 0x00491900) with its
   shadows, its four fonts, its title (`window_set_title`) and slot 0x190.
4. Its place, by its frame's size (the screen's in its own frame, in the
   window it is a child of, or the frame's), then slot 0x58.
5. Its list of choices of its kind (`popup_choices_set_kind`, with the
   frame and the line's place from `popup_line_x` and `popup_line_y` or
   its text style) drawn through its first base's slot 4.
6. Its buttons along their row, from a start that slot 0x198 may move: the
   OK button (id -1), the choices' buttons (ids 1 on) with the texts of the
   name list at 0x13e8, and with a Cancel button (0x40) the Cancel button
   (id -2), each made by `button_create` and styled from the popup; the OK
   and Cancel buttons' texts, where the popup has none, from
   `popup_ok_label` and `popup_cancel_label` or "OK" and "Cancel"
   (`str_ok`, `str_cancel`), freed with the flag 0x1000000.
7. The hook shown, the popup drawn with its buttons (unless 0x80000), and
   unless hidden or not now, its modal loop (slot 0x110, or its owner's)
   with `popup_running` the popup and `popup_depth` one up; then the place
   it was at (`popup_last_place`). A not-now popup's loop runs where the
   interface's 0x8c is set and no popup runs. Closed unless 0x4300: the
   depth one down (`popup_depth_reset` cleared at 0), slots 0x174 and 8 and
   the hook hidden. A list of the kind 4 gives its eight values as the
   texts' parameters 0 to 7 (`popup_choices_value`, `text_param_string`).
8. Its result: `result` (0x5c0), or where the loop cancelled it -1 with a
   Cancel button, else `popup_cancelled`.

`popup_begin_showing()` (the game's popup form's slot 0x19c, C3X's
PopupForm_impl_begin_showing_popup): in a network game whose screens are
not busy (`screens_busy`, 0x0046e420 / 0x0046bbf0, which checks the
advisors, the city screen, the Civilopedia and the other screens with
`cursor_busy`; or with the preference 0x20000000), a not-now popup (0x4000)
is not shown: its lines, a space between them and as many as 0x100 bytes
hold, go to the message log (`message_log_add(text, -1, -1)`), and 0 is
returned. Otherwise the interface's text colours are set
(`text_colors_set`), its flag 0x1000000 too, its list of choices' first
base takes a margin of 1 (`window_set_margin`) and a grey of the screen's
pixel format at +0x18c and +0x190; then with an advisor (0x2134) the
advisor's sound (0x16) and, unless it is none (6), the head at 0x2138 drawn
with its sprite (`advisor_sprites`, by the advisor, the screen player's era
and the mood at 0x26b0); else the sound 0x18 and, centred (0x2135), slot
0x184 and its place in the middle of the screen. 1.

## The context menu

The menu holds 256 items of 0x1c bytes at 0x578 (`MenuItem`: its text, the
text after a '|' [guess: its shortcut's], its id, its flags (1 used, 2 opens
another [guess], 4 a separator), the letter of its key in its text, and
0x14 and 0x18), its count at 0x2184, the widest text at 0x2188, its row
height at 0x218c, the chosen item at 0x2190, its rows at 0x2194, its owner
at 0x2198 [guess: a menu bar] and whether it is to be laid out anew at
0x219c.

`context_menu_add_item(id, text, checked, state)` (0x0063b090 / 0x00619e70):
1 if it is full or has the id already (`context_menu_find`), 3 for no text
or an id of -1, 0xc if the next slot has a text. The id is set first. The
caller's text is cut at its '|' while it is copied, and the '&' before the
key's letter taken out (a second '&' stands for itself, and one before a
space is kept); where the heap fails, the item's id becomes -1, 4 is
returned and the text stays cut. The item is used, the menu to be laid out,
its width measured (`context_menu_measure`), and its rows and count one up;
then `context_menu_check(id)` if checked, and `context_menu_set_state(id,
state)` for a state, whose results are returned.

`context_menu_add_separator(id)` (0x0063b480 / 0x0061a160) raises the count
first: past 256 it lowers it again and returns 1; an id of -1 returns 3
with the count raised. 1 if no slot has the id -1, 0xc if the slot has a
text; otherwise the slot is a used separator of the id, and 0.

`context_menu_open(x, y, flag)` (0x0063b9f0 / 0x0061a480): where it is to
be laid out, its width (the widest text, twice `menu_margin` and twice
`menu_border`, made even) and its height (its rows of the larger of its row
height and `font_14`'s line height, and twice the border) resize it where
they differ (`window_resize`). It opens to the left of `x` with its style
bit 2. Without a parent it opens just right of and below the click, on the
other side where it would leave the screen, and not off its top or left;
in a parent within the screen. `menu_hover` is cleared, it is moved there
(`window_move`), a menu without a parent takes the input
(`input_capture`) where no window holds it, and its modal loop runs with
`menu_open` the menu. Then the input is let go (with slot 0x10), it is
closed (`window_close`) and its owner, if it has one, told of the chosen
item (`menu_bar_choose(id)`) or, for one that opens another, to close its
menus (`menu_bar_close`). It returns the chosen item, or -1.

## Testing

The `overrides` suite tests every function on both releases
(`tools/recomp/tests/ui.py` makes the popups, menus and fonts;
`gen_overrides.UI_STUBS` stubs what needs the rest of the process). The
golden master's screen hashes (`tools/tests/golden.sh`, #240) check what the
screens draw.
