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
| list box (C3X's Base_List_Box) | 0x6d8 | 0x006345e0 / 0x00615ce0 | `list_box.h`, `ListBox` |
| a list box's part | 0xfc | | `list_box.h`, `ListBoxBase` |
| text field (C3X's Edit_Field [guess]) | at least 0x1970 | `text_field_init` 0x006438a0 / 0x0061faa0 | `text_field.h`, `TextField` |
| name list | 0x30 | `name_list_construct` 0x005aa820 / 0x0059cb60 | `name_list.h`, `NameList` |

The window is the base: its fields 0x0c and 0x10 (objects told that it
opened and closed, their slot 0x1c), 0x09c (`window_create`'s flags),
0x0a0 (its style: 1 open, 2 drawn in its parent, 4 made), 0x130 (its
parent, or null for one of its own), 0x134 (its list of controls, the
cursor on the one with the focus), 0x14c (its title, a block of the heap),
0x15c (a window refreshed as it opens [guess]), 0x180 to 0x194 (its frame's
sizes, from the window's defaults at Steam 0x0074cedc), 0x1ac to 0x1b8 (the
rectangle it is made with, whose size it opens at) and 0x1bc to 0x1c8 (the
rectangle it covers on the screen), 0x220 (its state: 1 while it is drawn,
2 once opened [guess]) and 0x26c and 0x270 (its scroll bars) are the ones
the hand-written code reads. The form adds the
engine's surface at 0x274, which it is drawn from: the form's width and
height are its jgl surface's (slots 0xd8 and 0xdc, 0 without one; Steam
0x0061a0d0 and 0x0061a100 through 0x00422bd0 and 0x006168a0, which GOG
inlines). The screen's are jgl's object's slots 0xa8 and 0xac, 0 without
jgl (Steam 0x00619f10 and 0x00619f40). The form's constructor writes the
fields from 0x52c to 0x570 and takes 0x56c from Steam 0x00ccebf8; 0x570 is
a hook that its refresh calls before it draws, with no `this` (Steam's
unoptimised code happens to leave the form in ecx, GOG's what
`window_shown` left there).

### The window's vtable

The slots the hand-written code calls, all thiscall (`Window`'s and
`popup.cpp`'s `PopupSlot`). Their purposes are named from what they are
called around, and are guesses but where said:

| Slot | Arguments | Called |
|---|---|---|
| 0x04 | (how) | `window_open` (below): after a button is made, a popup's choices and buttons as it is shown (3 for the popup itself) |
| 0x08 | () | `window_close`: a popup's buttons once made, the popup after its loop, the file browser's window |
| 0x10 | () | when it lets go of the input it held (`input_capture`) |
| 0x58 | () | its own drawing, by its open and refresh; after a popup's place is set |
| 0xf0 | (has) | a control's, as it takes (1) or loses (0) the focus |
| 0xf8, 0xfc | () | before it closes and opens |
| 0x110 | (flags, a, 0) | the modal loop: runs until the window closes, and returns whether it was cancelled (a popup); the file browser's window with (1, 0, 0), through Steam 0x00517950 |
| 0x114 | () | `window_end_modal`: the file browser's window as it closes |
| 0x124 | () | `window_refresh`: after its fonts are set, a list box after its rows change |
| 0x130 | (control) | `window_focus`: the file browser's text field or list box takes the focus |
| 0x170 | (...) | a button's reset before it is made anew; a popup's text from a script (script, key, a, b, flags, c) |
| 0x174 | () | after a popup's loop |
| 0x184 | () | a popup's readiness: 0, or an error that stops its showing |
| 0x18c, 0x190 | () | before and after a popup's window is made |
| 0x198 | (&x, &y, &toggle) | where a popup's buttons start |
| 0x19c | () | whether a popup can be shown (the game's popup form's is `popup_begin_showing`) |

### The window's methods

The window system keeps its state in `ui_defaults` (`controls.h`,
`window_state`): the form being refreshed (0x64), the windows that hold the
input (0x68, `input_capture`, and 0x6c), the windows under the mouse
[guess] (0x78 and 0x7c), and the modal windows' stack: its count (0x90),
its top's other value [guess] and window (0x88 and 0x8c), its windows and
other values in `modal_windows` and `modal_others`. Steam reads several of
these through getters (0x00621010, the hover; 0x00621050 clears it;
0x006202b0 lets the input go) and copies and offsets rectangles with
functions (0x00619e30, 0x00619e70, 0x00618dd0); GOG inlines them.

`window_open(how)` (slot 4, 0x0061c6a0 / 0x00605010) does nothing for a
window that is open (style 1) or not made (style 4). Otherwise: slot 0xfc,
its state's 2, the hover forgotten unless its flags have 2, the style's 1,
its register (`window_register`, unless `how` has 4), the system's update
(`windows_update`), its fit to its area's size (`window_fit(width,
height)`, unless `how` has 2), its paint (slot 0x58, unless `how` has 1),
the window at 0x15c refreshed, and the control with the focus given it
(slot 0xf0 with 1). Then the rectangle it covers, from its own corner (its
screen rectangle for a child, else its area), is invalidated in its parent
(`window_invalidate_child`) or on the screen (`window_invalidate`) and given
to jgl (slot 0x30); the hook at 0x0c is told, and a window that holds the
mouse (`window_captured`) takes it again with `window_capture_state`
(`window_capture`). The rectangle is a local whose address the callees
take: the hand-written code keeps it where GOG's frame has it, 0x10 below
the return address (Steam's is at 0x1c).

`window_close()` (slot 8, 0x0061c8a0 / 0x006051c0): slot 0xf8; the mouse's
capture released and the tooltip hidden where they are this window's
(`window_release_capture`, `tooltip_hide`); the hover forgotten where it is
on this window or one it holds (`window_contains`); the input let go where
it holds it (the first told with slot 0x10). Then, for an open window: its
style's 1 cleared, its leaving the modal stack where it is the top's (slot
0x114), the system's update, jgl's slot 0x30 with null and the hook at 0x10
told.

`window_end_modal()` (slot 0x114, 0x0061cdb0 / 0x00605500) takes the window
off the modal stack: from the top, the top's window and other value then
those below it (or none); from under the top, the entries above it moved
down; not on it, the count as it was.

`window_refresh()` (slot 0x124, 0x00618e20 / 0x006027c0, a form's; the
repo named it `message_log_refresh` before, as the message log is one
caller): nothing while it is being drawn (state 1) or where it is not shown
(`window_shown`, 0x006231a0 / 0x00609ba0: it and its parents open, which
the repo named `cursor_busy` before); otherwise the state's 1 set, the form
noted as the one being refreshed, its hook (0x570) and paint (slot 0x58)
called, the state's 1 cleared and the form copied to the screen
(`window_blit`).

`window_focus(control)` (slot 0x130, 0x0061bdd0 / 0x00604830): nothing for
no control, no controls or the one with the focus; otherwise that one is
noted (`focus_lost`) and, where the list has the control
(`control_list_has`, which moves the cursor to it), the old one told it
lost the focus (slot 0xf0 with 0, where there was one and the list has more
than one) and the new one that it has it (1).

## The name list

A list template's instance (`docs/re/exe-os.md`, 3.5), 0x30 bytes, that
the controls keep their rows and lines in, and the scenario list its files:
its first node, cursor, count and the cursor's index at 0x08 to 0x14, the
arena that its nodes and items are made in (or none) at 0x18, and the
fields its add stages for the item at 0x1c (a name), 0x20 and 0x24 (its
tag). Its nodes (0x1c bytes) are in a circle through 0x0c and 0x10, each
with an id at 0x04 and an item at 0x08; an item (0x18 bytes) has a copy of
the name at 0x04 and the staged 0x20 and 0x24. Each has a virtual base with
an arena object. Its add (`name_list_add`, 0x00401210 / 0x00401130) makes a
node of the id it is given and an item, which the list's slot 0 fills from
the staged fields (`name_list_fill_item`, 0x0063d370 / 0x0061b790: the name
copied into the arena or the heap, 4 if none is made); slot 4 frees an
item's name where there is no arena (`name_list_free_item`, 0x0063d440 /
0x0061b820).

| Function | Steam | GOG | What |
|---|---|---|---|
| `name_list_construct(complete)` | 0x005aa820 | 0x0059cb60 | empties the list; for a complete object also its vbtable and the arena object, which takes `object_arena` |
| `popup_list_destruct` | 0x00424990 | 0x004233d0 | the virtual base's destructor: the arena list's, then `object_arena` given back |
| `name_list_count` | 0x00402390 | inlined | the count |
| `name_list_seek(at)` | 0x004023a0 | 0x00401650 | the cursor at index `at`, from the end for a negative one; 0 where the list is too short |
| `name_list_next` | 0x00402460 | 0x004016c0 | the cursor on to the next node (back to index 0 past the last), its item; none for an empty list |
| `name_list_cursor_id` | 0x00402440 | inlined | the cursor's id, 0 for an empty list |
| `name_list_cursor_name` | 0x006343c0 | inlined | the cursor's name, none for an empty list |
| `name_list_next_name` | 0x006113c0 | inlined | the next node's name |
| `name_list_find_id(id)` | 0x004016c0 | inlined | the cursor on the node of an id: 1, or 0 with the cursor past the last |
| `name_list_add_named(name, id, a, tag)` | 0x00627360 | inlined | the staged fields set, then the add |
| `name_list_sort(mode)` | 0x0063d500 | 0x0061b990 | a selection sort by name (without case for mode 1, else `strcmp`) that swaps the nodes' ids (with xors) and items |

Steam's 0x004016c0 is the find of an id, GOG's the next: the two builds put
different template methods at the same address. `recomp.match` pairs Steam's
0x006343c0 with GOG's `map_largest_adjacent_sea`, which is unrelated.

## The text field

The field keeps its text in a buffer of the heap at 0x1934 (none for a
field that has none yet), the most characters it takes at 0x193c, and its
caret at 0x196c (and 0x1940 and 0x1968 [guess: the first character shown and
where the selection starts], 0 as its text is set). `text_field_set_text(text)`
(0x006478d0 / 0x006239d0) does nothing without a buffer; otherwise it cuts
the caller's string (in place, a character at a time from its end) to the
length, copies it, puts the caret at its end and redraws the field (slot
0x124). Steam's other methods, which GOG inlines: the caret at the text's
end and a redraw (0x00644710), the text (0x00644600).

A window's list of controls (at 0x134) is another list template's:
`control_list_current` (Steam 0x00623b10) is the control the cursor is on,
`control_list_has(control)` (Steam 0x00623950) whether it is in the list,
with the cursor moved to it. `surface_set_markup` (Steam 0x00646ec0) sets the
surface's markup switch (`docs/re/engine.md`), which the file browser's list
box turns off.

## The list box

A control of rows of text, each with an id, that the player picks one of,
scrolled when they do not all fit: the scenario list's box and the file
browser's (at +0x2de0) are ones. Its vbtable at 0x04 places its virtual
bases: the form it is drawn in at 0x64 and its list's part at 0x5dc, which
its owner sets up before it attaches the box (`window_set_bounds`,
`window_set_font`, `window_set_text_color` take the part): its place and
size (0x28 to 0x34), its text's indent (0x38), its columns and the rows of
each (0x58 and 0x5c, 1 for a box that scrolls down), the size it is made
with (0x60 and 0x64), its text's three fonts and styles (0x74 to 0xac, as the
surface's), its rows (a name list at 0xc0, each item's tag its height in
lines) and the selected row (0xf0, or -1). The box's own fields: its first
row shown (0x2c), how many fit (0x30), its lines (0x34), a counter that its
draw changes where the rows no longer fit as they did [guess] (0x14), and a
callback with the selected row's id (0x58). The part's vtable has three
slots; its slot 4 attaches the box.

| Function | Steam | GOG | What |
|---|---|---|---|
| `list_box_add(text, id, single)` | 0x00638bf0 | 0x00618a10 | a row: its height the lines its text wraps to (`surface_wrap`) in the part's width less the scroll bar's (`scroll_bar_width`) and the indent, 1 where nothing is left of it, added to the box's lines; 1 for a `single` one (a byte). 3 without a text |
| `list_box_find(text)` | 0x00638af0 | 0x006188c0 | the row of a text without case (`_stricmp`), or -1; the rows' cursor back where it was |
| `list_box_clear` | 0x006348a0 | 0x00615e80 | the cursor's refresh, the part reset (`list_part_reset`, 0x00626ba0 / 0x0060c100) and the box's fields from `list_box_look` and `list_box_settings` |
| `list_box_select(id)` | 0x006349d0 | 0x00615f20 | the row of an id selected, or none |
| `list_box_select_row(row, notify)` | 0x00634a40 | 0x00615fa0 | below |
| `list_box_refresh` | 0x00638d40 | 0x00618af0 | below |
| `list_box_attach(parent, x, y, flags)` | 0x00635a20 | 0x00616720 | below; the part's slot 4 (through a thunk) |
| `list_box_set_up(parent, flags)` | 0x00639620 | inlined | the attach at the part's place |
| `list_box_selected` | 0x006395e0 | inlined | the selected row |
| `list_box_selected_id`, `list_box_id_at(row)` | 0x006270a0, 0x00627120 | 0x0060c900, 0x0060c9e0 | a row's id (the rows' cursor on it), 0 for no rows |

`list_box_select_row(row, notify)`: nothing for the selected row, unless
the box's 0x10 is set (the scenario screen sets it as it selects its first
row). Otherwise the row is selected; for a row (not -1) the box scrolls by
a column's rows (1 for one column) until the row is shown, the first row 0
where all fit, and the scroll bar (across for columns, else down) moves
where it scrolled; its callback is called with the selected row's id; where
`notify` asks and it has a parent, the parent's slot 0x104 is called with
the row's id and slot 0x100 with the id and `list_box_notice`, and the
object at the parent's 0x94 told (slot 0x1c, Steam through 0x0061ffd0). The
box is redrawn (slot 0x124) either way. Both releases push the notice, then
the row as the argument of the id's lookup, then the id: slot 0x100 takes
two arguments, not three.

`list_box_refresh()` draws the box (`list_box_draw`, 0x00634d60 /
0x00616160). Where its counter changed, it attaches the box again in its
parent with its flags (an error ends it), selects its first row (or none,
where none was selected), lets the mouse go (`ReleaseCapture`) and opens
it where it was shown; otherwise it selects the selected row again. Then
the scroll bars' ranges and pages (down: the rows and a column's rows less
one; across: the columns and their count), the callback and the parent's
slot 0x104 with the selected row's id, the object at the parent's 0x94, and
a redraw where it was shown. 0.

`list_box_attach(parent, x, y, flags)` (the part's `this`): 3 without a
parent. The window's flags become `flags` without 4 and 8 and with 0x20; the
draw's result 7 asks for the box's own size (the part's size, one column of
one row), another error ends it. The part takes its place; the box scrolls
across (4, for columns) or down (8) where its lines do not fit, takes
0x100000 where the parent's flags lack 0x1000 and 0x800 with 0x40, and its
window is made (`window_create`; Steam through 0x006262f0). Then the scroll
bars' ranges, the first row shown moved down until the selected row is
shown, the scroll bar moved, the surface's text styles and fonts from the
part's, and both scroll bars at the first row (across by columns). 0.

## The file browser

Jackal's window of a folder's folders and files, with a text field and OK
and Cancel buttons, which the Save and Load screens show unless
conquests.ini has WindowsFileBox (`docs/re/exe-os.md`, 3.5;
`civ3/ui/file_browser.cpp`, `civ3/include/civ3/ui/file_browser.h`). The
browser (constructor Steam 0x0064b8d0, 0x34bc bytes) is in the file
window's form, which passes its controls' clicks on (Steam 0x004a7360).
Its fields: its flags (0x04: 1 for its icons from jackal.pcx, 4 for files
only), the folder it shows (0x34) and the one it was opened in (0x138),
the path and the name alone of the file it closed with (0x23c and 0x340),
the file it opens on (0x444, set with its folder by Steam 0x0064c740), its
extensions (0x548, up to four with their dots, Steam 0x0064c690), its start
folder (0x565, "." from its constructor, set by Steam 0x0064c880), its state
(0x66c: 100 to save, 200 to load, 300 cancelled), the window it is drawn
in (0x670), its OK and Cancel buttons (0x694 and 0xd68), its text field
(0x143c), its list box (0x2de0) and an invisible LISTBOX window that
nothing uses (0x34b8).

The original moves between folders by changing the process's current
directory: it takes a copy of it as it opens (`opened_in`), lists the
current one (`FindFirstFileA(".\*")`), looks the names it is given up
relative to it, builds a file's path from `GetCurrentDirectoryA`, and sets
the copy back as it closes. While it is open the game opens no file but the
popups' script, `jackal.txt`, which the browser reads from `opened_in`
(traced with the overrides off: moving between the Saves folders, a popup
and a load). So the hand-written browser keeps its folder to itself (#169):
`folder` stands wherever the original reads or sets the current
directory, its moves are resolved as Windows resolves a path
(`platform::path::absolute`), and the names it looks up are paths in it.
The original's own use of `folder`, a copy of the current directory taken
before each move to go back to where the move fails, has nothing left to
do; as the browser closes, `folder` is `opened_in` again.

| Function | Steam | GOG | What |
|---|---|---|---|
| `file_browser_save`, `file_browser_load` | 0x0064c160, 0x0064c420 | 0x00629210, 0x00629440 | below |
| `file_browser_list(folder)` | 0x0064c9a0 | 0x006298d0 | below |
| `file_browser_accept` | 0x0064cef0 | 0x00629ee0 | below |
| `file_browser_clicked(id)` | 0x0064d900 | 0x0062abe0 | OK (-1) accepts; Cancel (-2) sets the state 300 and ends the window's modal loop (slot 0x114, Steam 0x0064d8c0); 3 [guess: Backspace] lists the folder above (the original: `SetCurrentDirectoryA("..")` and the list of ".") |

The GOG partners were confirmed by their code: the same fields, calls and
strings, with the getters, the list box's clear and set-up, the surface's
lock and unlock and the control list's search inlined.

`file_browser_save` and `file_browser_load` return none without a window.
Otherwise they set the state, take the game's folder as `opened_in` and
`folder`, and list the start folder. Where the browser has a file to open
on, a file without an extension (no '.' after its first character) gets the
first, and one whose extension is none of the browser's is forgotten; then
where the folder has it, its row is selected (to save, also redrawn), and
where it does not, to save, it goes into the text field. The browser is
`file_browser_running` while its window's modal loop runs (slot 0x110 with
1, 0, 0), then the window closes (slot 8); the start folder becomes the
folder it was in unless it was cancelled, and the path (0x23c) is returned,
or none where it was cancelled.

`file_browser_list(folder)`: none returns 0. The folder is resolved from
the one shown, and entered where a search of it finds it and it is at most
0x102 bytes (`SetCurrentDirectoryA`'s limit); otherwise the folder shown is
listed again, and the result is 0 (and 0 without the listing where that is
gone too). The list box is emptied (its rows, selected row, first row and
lines). Of the entries, "." is left out, ".." says there is a folder above,
the other folders go into one name list (id 0) and the files of the
browser's extensions into another (id 1), both locals whose addresses the
lists' methods take. The surface's markup is turned off. Unless the browser
shows files only, ".." is its first row (id 2), and in its text field,
before the folders; the files follow, each list sorted without case. Then
the box is set up in the window (with `file_browser_settings`' flags, or
0x80060) where its surface has no pixels yet (its jgl surface's lock, slot
0x10), else unlocked (slot 0x24) and drawn anew; an error returns 1, and
otherwise the box's form opens (slot 4) and the result is returned: 1 where
it moved.

`file_browser_accept`: the name is the text field's (trimmed, its caret at
its end) where the field has the focus, the browser is loading, or the row
chosen is a file; otherwise the chosen row's, with its id. An empty name
says FILEWIN_ILLEGALCHAR. ".." is the folder above. Any other name is a
folder where `_access` finds it and a search finds a folder; else a file:
with an extension where a search finds it, without one with the first of
the browser's extensions a search finds (each tried in turn). A folder is
moved to, where the move fails the name is taken as a file's, and a browser
of files only does nothing with one. A file's path is the folder and the name (a name
with a drive as it is), its name alone the part after the last '\'. To
load, a file that is there ends the modal loop, and one that is not says
FILEWIN_LOAD; to save, one that is there asks FILEWIN_SAVEEXISTS, and the
loop ends where the player keeps it (the popup's result 0); a name with
one of `\"/[]:;=` says FILEWIN_ILLEGALCHAR, and another ends the loop. The
popups' texts are jackal.txt's (in `opened_in`), their file's name in the
text parameter. The focus goes back to the text field or the list box
(slot 0x130). The original leaves the search of an existing file that is no
folder open, and so does the hand-written one, which makes the same calls
of the platform as the original makes of Windows.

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
  owner `window_shown` refuses has none, and loses its flag 0x100000;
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
   no owner 8. Its owner, if `window_shown` takes it, gives the choices'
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
`window_shown`; or with the preference 0x20000000), a not-now popup (0x4000)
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

### A game popup on the stack

Most of the game's questions are a game popup (0x26b4 bytes) that the
function asking makes on its stack, usually 0x26c0 below its return
address. Each original inlines its constructor: `popup_construct`, the
head's (`popup_part_construct` at 0x2138), the vtables `popup_vtable` and
`popup_part_vtable` (at 0 and at 0x274, the form's surface) and
`with_advisor` (0x2134) cleared. It either calls the destructor (the head's,
then `popup_destruct`, Steam 0x00427180) or inlines it, in one of a few
ways. Every inlined destructor starts with the head's destructor, the base
vtables, `popup_base_destruct` and the table's (0x1f1c). The choices' list
(0x1468) is then destroyed by `popup_1468_destruct`, or by its members'
destructors (0x1674, 0x1bec, then 0x1674's part). The lists at 0x1418 and
0x13e8 each go through `popup_list_destruct`, through their arena part's
destructor only (`arena_list_destruct` at +0x28, which gives the object arena
back), or fully inlined (their vtables, `name_list_clear`,
`name_list_base_destruct` at +0x1c and the arena). The destructor ends with
the member at 0x13a8, the Cancel and OK buttons (each by `button_destruct`
or by its members' and base's destructors), the member at 0x5a4 and the
form's part. Hand-written code follows each original's variant with
`civ3/include/civ3/ui/game_popup.h` (`GamePopupInlines`), since the tester's
call log compares which of these functions it calls.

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

## The main screen

The main screen (C3X's Main_Screen_Form, the global `main_screen`; its view
in `main_screen.h`) is the form that shows the map and turns the player's
keys and clicks into the game's commands. The fields its hand-written
methods read: 50 messages on the map at 0x590 (C3X's MapMessage, 0x170
bytes each: shown at +0x26, being drawn [guess] at +4, when and for how
long in timeGetTime's milliseconds at +0x168 and +0x16c), the selected unit
at 0x4d74, the screen player at 0x4dbc (`screen_player` is this field), the
tiles shown at 0x4e70 to 0x4e7c, whether the cycle went round at 0x4ec0,
the mode of a command that takes a tile at 0x4ecc (and a byte at 0x4ed0
that counts as mode 5), the units' control at 0x5450 (a form, refreshed as
a unit is selected), the list of the units that cycle at 0x2e150 (C3X's
UnitIDList: its count, first and last node; a node holds an id and the next
and previous node) with the cycle's cursor at 0x2e160, the loading flag at
0x2e199, the mouse at 0x2e1b0 and the animator at 0x2e1b8 (its flags at its
0x1914). Before the screen, at `map_drag`, is the state of the mouse's drag
on the map [guess], which a right click resets. In both releases this is
the game's module, compiled with optimisation: Steam's and GOG's code is
the same but for addresses.

`main_screen_map_message(x, y, key, flag)` (0x004f6140 / 0x004ed220) plays
the sound 0x17 and shows the script's `key` at (x, y) in the first of the
50 messages that shows none, or whose time is up (unsigned, as the clock
wraps; that one hidden first), through `map_message_show` (0x004e0170 /
0x004d7810); nothing where all 50 still show one.

`main_screen_right_click_tile(x, y, sx, sy)` (0x004f3000 / 0x004ea210,
C3X's handle_right_click_on_tile; (sx, sy) the click on the screen): the
city at the tile is the player's where its owner is the screen player or
the debug bits show everything (`Game::debug_bits` 8, which a network game
clears with 4 first); the unit the screen shows there (`main_screen_unit_at`)
is known where the debug bits show everything, the player sees its tile
(its visibility bits by `tile_at`, read four times) or is in contact with
it. With Shift down (`GetAsyncKeyState(VK_SHIFT)`) on the player's city, its
production's menu (`main_screen_production_menu`); else the tile's menu
(`main_screen_open_right_click_menu`) where it has the player's city or a
known unit, and its info (`open_tile_info`, on `tile_info`) otherwise. Then
`map_drag` is reset.

`main_screen_select_unit(unit, regroup)` (0x004e4440 / 0x004dba70, C3X's
set_selected_unit) does nothing for the selected unit, or for one that moves
with others (its 0x1e8) in a network game. Otherwise the old unit's
`selected` is cleared and the new one's set; the selection's fields reset
(0x4dc0 and 0x4e84 to 0x4e90 to -1, 0x4e80 cleared, which sets
`select_redraw`); in a mode, the mode is reset, its cursor set, and the
mode's target and path redone at the tile under the mouse
(`main_screen_tile_from_point`, which writes it into the argument slot of
`unit` and the local below the return address, where both releases have
them); the units' control is refreshed unless a game is loading. Off the
screen (`main_screen_tile_on_screen` with 4 and 6), the map is centred on
it. The cycle's cursor then goes to the unit's node; with `regroup` (a byte)
its id is put in before the node of the first unit on its tile
(`unit_id_list_insert`), the cursor on the node before that one, and its
later node taken out of the list.

`main_screen_next_unit()` (0x004e4740 / 0x004dbd70, C3X's
find_next_unit_for_cycling) goes round the list once from the cursor (from
its first node where there is none, then up to its last; past the last
back to the first, which sets 0x4ec0) to the first of the screen player's
units that can move (`unit_can_move`). Outside a network game, where it
finds none or the unit is off the screen (with 5 and 7), it waits out the
map's messages that are being drawn (`pump_frame`) and, unless the debug
bits' 2 is set, has the animator wait 300 ms. Of a unit that moves with
others, the result is the last of its chain of escorts.

`main_screen_assemble_units()` (0x004e4990 / 0x004dbfc0, C3X's
assemble_selectable_units) clears every unit's 0x24c (listed), empties the
list (deleting its nodes through their slot 0) and fills it again: from the
middle of the tiles shown (its x moved onto a tile), the nearest of the
screen player's units not yet listed, then the one nearest to that, and so
on. The distance is the larger difference less half of what the smaller
adds, halves rounded toward 0; units of a type that can bombard come first
and are measured with `map_distance_x`, the others' x difference is wrapped
by hand where the map wraps. Each is marked and its id added
(`unit_id_list_append`, 0x0047d960 / 0x0047a780, which the repo named
`mp_queue_attack` before, as the network game's queue of attacks is another
such list). The cursor is cleared and 0x4ec0 with it.

`main_screen_confirm_population_unit(type, city)` (0x004e2ad0 /
0x004da120) shows the script's ABANDONBASE with the city's and the type's
names on a popup on the stack (0x26c0 below the return address in both
releases) and returns its choice; the city's production builds the unit
for 2. Its destructor is inlined, the popup's two name lists' with it.

### The keys

`main_screen_key_down(ch, key)` (0x004e8f90 / 0x004e05f0, C3X's
handle_key_down; the screen's vtable's slot at Steam .rdata 0x00688564)
takes a key's character and its virtual key, whose bits 0x10000 (Shift,
which keeps the letters upper case) and 0x20000 (Ctrl) are the modifiers.
It always returns 1. Steam's code shares the tails of its cases (one call
of `main_screen_issue_command` for most); GOG's repeats them; both read
the same and call the same. Before the keys: nothing while the city screen
is shown; the tutorial's check (`tutorial_key_check`), the game's popup
form, the tooltip hidden and the screen's timer polled
(`main_screen_timer_poll`, at 0x1c0d0); nothing once the game is quitting.
With the chat console open [guess] (`console_open`) Enter shows its line
(0x2e194), the arrows up and down move it within 0 to 10 and Escape shows
the last. In a network game the network object takes the key
(`mp_key_down`). The character is the key where that is a letter, upper
case, then lower case without Shift (with the menu bar's key reset); a key
the menu bar took (`key_swallowed`) is cleared and ends it, and
`keys_off` ends it. Shift with the drag's flag turns the drag's direction
round and shows it on the menu bar's item -2.

Then by the key: none and 0x12 nothing; Escape clears the debug bits' 1
where set and refreshes the screen, else refreshes it and the units'
control and ends the mode (`main_screen_cancel`). Enter closes the game's
popup that shows (`notice_popup`, its timer stopped and its owner closed,
its flags' 1 set), then with the debug bits' 2 or Shift selects no unit;
else zooms to the city of `zoom_city` where it is the screen player's, or
to the city under the selected unit where the player owns it or the debug
bits show everything. Backspace toggles the units' control's 0x58c
(`units_control_toggle`). F1 to F6 open the advisors (Shift+F1 is the debug
key, with the debug bits' 4, outside a network game, below), F7 a screen at Steam
0x00cca530 [guess: the info screen], F8 the victory status, F9 the palace
(unless the setup's 0x1a72), F10 the spaceship and F11 the demographics.
Delete opens the units' control or its parts. With Num Lock the arrows
move the map's middle (0x4e98) by a screen's tiles
(`main_screen_tile_size`, which writes them into two locals below the
return address); otherwise the arrows, Home, End, Page Up and Down and
the keypad's 1 to 9 move the selected unit in their direction
(`main_screen_move_unit`, 1 to 8), which ends the key where it did.

The characters, most of them the selected unit's commands
(`main_screen_issue_command(command, unit)`, whose words are those of
`docs/re/units.md`, "Commands"), many only for a unit of the terraforming
AI strategy (bit 12 of its type's `ai_strategies`) or by its class (air
2): a, A, b, B, c, C (by the tile's pollution and terrain, or with Ctrl the
Civilopedia), d, D (or the diplomacy screen), e, E (the diplomacy screen
where the player has a capital), f, F, g (with Ctrl the map's grid), G
(the revolution, with Ctrl a command), h and H (the capital centred), i,
I, j and x (with the unit, the screen's 0x4e95 set meanwhile), J and X
(the message log), l (load, by the type's capacity, with Ctrl the load of a
game), L, m, M (with Ctrl the debug bits' 1 toggled), n, N, o, p, P, q
(Ctrl: retire), Q (Ctrl+Shift: the menu), r, R, s (Ctrl: save), S, t, T,
u, U (upgrade all of the type), w, W, y, Y, z and Z (the map zoomed about
the middle of the tiles shown, the `MapZoom` preference written), $ (the
debug key's treasury: 100 more, split by the clock into its two parts),
- and _ and + and = (the scroll speed, 0 to 2), the space (the mode
ended and redone at the tile under the mouse, then the unit's command 1,
or with no unit and the debug bits' 2 the turn's end flag cleared), and
< , > . { [ } ] (the map's zoom and another pair of keys, with two flags).

`main_screen_debug_key()` (0x004ebed0 / 0x004e3680, the only part of the
keys' code that only the keys reach; the others have callers of their own:
the network game's keys, the buttons, the menu) shows a popup on the stack
(0x26c0 below the return address) of the scenario's unit types (the one
chosen last, `debug_unit_type`, selected), with the buttons that it reads
from its 0x1fd8: All (toggles `debug_unit_all`), Player
(`main_screen_choose_player`, from the screen player on) and Experience (the
four levels, `debug_unit_experience`), after each of which it shows again.
Cancelled, its destructor is called; else the screen keeps the player, type
and experience (0x4ea0 to 0x4ea8), enters the create-unit mode (12, its
cursor set where it was not in it) and targets the tile under the mouse,
and the popup's destructor is inlined with its lists' arena lists only and
its second button's destructor called.

### A click on a tile

`main_screen_perform_action(mode, x, y)` (0x004ef820 / 0x004e6db0, C3X's
perform_action_on_tile) does what the mode (0x4ecc) does at the tile that
was clicked. With a selected unit: 1 moves it there (a neighbour, by
`map_neighbor_index`, in one step: `main_screen_move_unit`; farther, its
goto: state 0x10 and the goto tile), 2, 3 and 14 its target of kind 0x11,
0x12 and 0x13 (`main_screen_unit_target`), 4 the airdrop, 6 and 7 the
bombard (with 7 a strategic one), 8 to 11 the airlift, recon, rebase and
precision strike, 15 to 17 its actions 0x1f to 0x21
(`main_screen_unit_action`), 18 and 19 the join of a unit and of an
aircraft, 22 the teleport. In a network game each of these instead sends
the host its message (`mp_send_goto`, `mp_send_battle` and the others,
which the multiplayer issue's code keeps). Without a unit: 12 creates the
debug key's unit (the debug bits' 4, no Shift or Ctrl down), 20 sets the
rally point of the city of 0x4eac (its 0x1d8 and 0x1dc, as words), 21 its
continental one (`city_mode_21`). After any of these, `select_redraw` is
set and the units' control refreshed.

### The tile's menu

`main_screen_open_right_click_menu(x, y, sx, sy)` (0x004f14e0 /
0x004e8850) fills the menu bar's context menu (`menu_bar`) with the tile's
items and runs it at (sx, sy). The item ids and their labels' offsets in
the text labels (Steam's; GOG's are 4 lower, as
`civ3/include/civ3/game/labels.h` says):

| id | label | where | what it does |
|---|---|---|---|
| 1 | 0x40c Terrain Info | always | `open_tile_info` |
| 2 | 0x284 Wake All (n units) | more than one of the player's units with orders | `main_screen_wake_all` |
| 3 | 0x288 Wake Transported(n) | more than one carried, not in an army | `main_screen_wake_transported` |
| 4 | 0x28c " Fortify All (n units)" | more than one idle | `main_screen_fortify_all` |
| 5 | 0x3ec 0x3e0 Zoom to *city* | the player's city | `city_zoom_to` |
| 6 | 0x7f4 Rename *city* | | the RENAME_CITY popup |
| 7 | 0x2c8 Aerial View | unless `game_setup_unknown_1a72` | `aerial_view_open` |
| 8 | 0x294 Disorder Report | the city's status bit 0 | `main_screen_disorder_report` |
| 9 | 0x298 Change Production | | `main_screen_production_menu` |
| 10 | 0x29c Hurry Production | | `city_hurry` |
| 11 | 0x2a4 Draft Citizen | `city_can_draft` | `city_draft` |
| 12 | 0x290 Conduct Espionage | `city_can_conduct_espionage` | `city_espionage_menu` |
| 13 | 0x2ac Contact Governor | | `governor_open`, `governor_city` set |
| 14, 15 | 0x2b0, 0x414 Set (Continental) Rally Point | | mode 20 or 21 for the city, its cursor |
| 16 | 0x2b4 Clear Rally Point | a rally point set | 0x1d8 and 0x1dc to -1 |
| 17 | 0x418 Clear Continental Rally Point | | `city_mode_21(-1, -1)` |
| 18 | 0x2b8 Abandon City | the game's flags without 0x400, and another city or a unit that can found one | CONFIRM_ABANDON_CITY, then `main_screen_abandon_city` |
| 0x13 + type | 0x2bc View Civilopedia entry for *type* | a type of a unit listed (a strategy's base type) | `civilopedia_link(type, 9)` |
| count + 0x13 + id | the unit's text | a unit there | the player's: `unit_select`, the menu again with Shift held; another's: `main_screen_other_unit` |

The units show where the debug bits' 8 is set (`game_has_debug_bit`), the
player sees the tile or is in contact with the unit; the city's items
where the city is the player's or the debug bits' 8 is set (a network game
clears 0xc first). The units are those of the tile that the screen does
not hide (`main_screen_hides_unit`), in a vector of MenuUnitItem (0xc
bytes: the unit, how deep in containers it is, whether in an army, whether
its item is coloured, whether it is idle), sorted with a bubble sort by
`menu_unit_item_before`; each item's text is `menu_unit_item_write_text`'s,
coloured (`context_menu_add_item_and_set_color`, its colour from the
screen's format, `menu_item_colors`) where its type has ability 0x0d or
the unit is a captive, disabled in an army. More than 0x2a items are split
(`context_menu_split` [guess: into columns]). The rename popup (on the
stack, `popup_at` below the return address) asks again (BADCITYNAME) for an
empty name or another city's (`_stricmp`); the name is copied as
`lstrcpynA` would (0x18 bytes) and the screen's slot 0x124 called, or in a
network game sent. In a network game the abandon tells the others first
(MP_ABANDON_CITY_TIMER, with the city's size's level).

### The tile's info

`open_tile_info(sx, sy, player)` (0x005b8f40 / 0x005aa820, on the form
`tile_info`) reads art\TileInfo.pcx into a sprite and, where the point is
on a tile (`main_screen_tile_from_point` returns 0), opens a window of 256
by 173 beside the tile (`main_screen_tile_to_point`, half a tile left and
up 9 less half its height, kept on the screen) with its close button of
the close sprites' size at the top right. Where the player explored the
tile (its 0x3c's bit) or, outside a network game, the debug bits' 4 is set:
the tile drawn by the map's grid object (slot 0x118, `map_zoomed` cleared
meanwhile), the sprite over it, its food and commerce (labels 0x528 and
0x530), its shields (0x52c), its terrain's name (or its landmark's) and
the resource the player sees (with the debug bits' 8, any); else the label
0x548. With the debug bits' 4 outside a network game, the tile's place in
the middle. Then the popups are closed, the window and its button opened
and its modal loop run.

### The unit commands

`main_screen_issue_command(command, unit)` (0x004e3430 / 0x004daa70, C3X's
issue_command) carries out a command (`docs/re/units.md`, "Commands": its
word in the top 4 bits, its bit below) for `unit`, or for none the selected
one; with neither, it returns 1 at once. In a network game a unit that
another holds (the unit list's unit of its 0x248, a field of the object at
its 0x22c) or that a battle holds at its tile (`mp_check_current_combat`)
gives 0. A command the unit cannot carry out now
(`unit_can_perform_command`) gives 0 too. Then, by the word, the command
is carried out; an unknown command of a known word gives 0, every other
case 1, and a word past the five 1 (no command of one passes the check).
The modes that take a tile (`main_screen_set_mode(mode, -1)`, 0x004e1110,
and `main_screen_set_mode_range(mode, range, x, y)`, 0x004e1010, which
sets the range around the unit's tile) are those of
`main_screen_perform_action` above. Most commands of words 3 and 4 and a
few of the others are a helper each of the screen's (thiscall, with the
unit; their names are the commands', 0x004e18f0 to 0x004e25d0 in Steam),
which checks the command again and sets the unit's orders.

- **orders**: 1 skip (`unit_skip_turn`); 2 wait (outside a network game,
  no unit selected); 4 fortify (`main_screen_fortify`); 8 disband
  (`unit_disband`, outside a network game where the player confirms it,
  `main_screen_confirm_disband`); 0x10 go-to: the path search's key
  forgotten (the trade network's 0x8 to 0x18, as its set-up leaves them),
  the screen's 0x4e84 to 0x4e90 the unit's place twice, 0x4e80 set, mode 1
  (0x12 while 0x4e95 is set, the group's move), and 0x2e1ac set where the
  unit is selected and the mode is on; 0x20 explore (orders 0x1a); 0x40
  sentry: status bit 7, then the command 4 again (through the function's
  own entry, so that a test's stub of it takes it).
- **special actions**: load (`main_screen_load`); unload
  (`unit_disembark_passengers` at its tile, then the interface refreshed
  for the screen player's unit); airlift mode 8; pillage: the tile asked
  `is_water` (its result unused), then, without a city there, an attack on
  the tile (`unit_attack_tile(x, y, 0)`) where its overlays for player 0
  have 0x1000001f; bombard: mode 6, or with the unit's ability 0x14 mode 6
  in its type's bombard range; airdrop: mode 4 in its operational range;
  build army: the army formed (`unit_form_army`) and selected for the screen
  player; hurry: `unit_hurry_production` where a city is at its tile;
  upgrade: confirmed by the screen player outside a network game
  (`main_screen_confirm_upgrade`, its NO result ends it), then
  `unit_upgrade(0)` and the new unit selected for the screen player outside
  a network game; rescue (`unit_rescue_captive`); teleport mode 0x16;
  sacrifice (`unit_sacrifice`, outside a network game where the player
  confirms it, `main_screen_confirm_sacrifice`); science age
  (`unit_start_science_age`).
- **workers' actions**: colony (`unit_build_colony`, 0x005c2030, where the
  map's `map_colony_blocked` gives 0); city: where `map_city_site_blocked`
  gives 0 and in a network game or where the unit's owner may make war on
  the tile's territory's owner (`unit_confirm_war`), the advisor closed for
  the screen player's unit and `main_screen_found_city` (0x004e2610, the
  name asked); and then, whether founded or not, for the screen player's
  unit outside a network game with the achievements on
  (`achievements_on`), a count at Steam 0x00cbecd4 one more
  (`achievement_city_tries` [guess]). The jobs: where the owner can do the
  job (`player_can_do_worker_job(job, x, y, 1)`), road (3, orders 5, the
  advisor closed for the screen player), railroad (4, 6), fortress (2, 4;
  where the unit cannot build one, a barricade, 0xc and 0xe, if it can),
  mine (0, 2), clear forest (6, 8), clear jungle (7, 9), plant forest (5,
  7), clear pollution (8, 0xa). For the road, railroad, mine and the
  clearings the screen is asked whether the unit is shown
  (`main_screen_unit_on_screen`); where it is and its animation's 0x111 is
  set, the railroad, the mine and the clearings queue an animation (0xd,
  0xe, 0x11, 0x10) facing its 0x20. Irrigate, automate, join a city, the
  airfield, radar tower, outpost and barricade are helpers.
- **air missions** and **the mix**: helpers, but the colony elsewhere
  (0x40000004), which enters the tile's mode 0x13 for the unit
  (`main_screen_job_to_tile`, 0x004eb430, which the roads to a tile's
  helpers call with 0x11 and 0x12).

`main_screen_upgrade_all_units(type)` (0x004e7290 / 0x004de8b0) takes the
game's popup form first (`get_popup_form`), then counts the screen
player's units of the type that can upgrade (`unit_can_perform_command(0x10000100)`,
by the unit list's ids) and sums their `unit_upgrade_cost`. With none, the
form shows NO_UNITS_TO_UPGRADE_ALL with the type's name; where the sum is
more than the treasury (`gold_rest` plus `gold_key`), NO_GOLD_TO_UPGRADE_ALL
with the sum (flags 0x4000 in a network game, `popup_show(0, 0)`). Else a
popup on the stack (0x26c0 below the return address, as the others) shows
UPGRADE_ALL with the name, the count and the sum; its first choice upgrades
each unit again found so (`unit_upgrade(0)`), the selected one selected
again outside a network game. Its destructor is inlined with the choices'
members, the text's list whole and the other list's arena part.

### The interface

The main screen's interface (C3X's Main_GUI; the screen's code calls it
the units' control, `MainScreen::units_control_at`, 0x5450 into the
screen; its view `MainGui` in `main_screen.h`) is a form with the unit
command buttons, the map navigator and the unit's status panel. Its fields
that the hand-written methods read: whether it opened (0x585) and a byte
before it (0x584, the panel's turn's end [guess]); its labels (29 of 0x104
bytes at 0x1294) and the commands' texts (65 at 0x4258); its buttons, of
0x6d4 bytes each: the advisors', the menu's, the map's, the Civilopedia's
(0x845c on), then the navigator's eight (0x9fac on: previous city, the
cities' mode, next city, previous unit, the units' mode, next unit, the
group's move, the like units' move); the navigator's modes (0x10638 cities,
0x10658 units) and the group's like units (0x10648); the navigator (0x10720,
whose 4 points at its 0x18 or 0x2d0) and where it is drawn (0x13f38); the
status panel's rectangle (0x13fe8); its sprites (0x2c bytes each, from
0x14130: the buttons' alpha first, the navigator's modes' pictures from 7,
the commands' three rows of 59 from 60); a timer (0x16c80); and the 42
command buttons (C3X's Command_Button, 0x6dc bytes from 0x16ce4: a button,
its command at 0x6d4 and its text's index at 0x6d8). A button's pictures
are at its 0x654 (three: normal, under the mouse, pressed, C3X's) and its
alpha at 0x660. Both releases lay it out alike.

`main_gui_set_up_command_buttons()` (0x0055bce0 / 0x00550bb0) closes all 42
(slot 8), then, for the selected unit (`main_screen_unit`), places the
commands its type has (its word of `actions`, read at the word's index)
that it can carry out now, in three rows of 14 buttons: the bottom row
from slot 0x1c with the orders (bits 1 to 0x40) and, where the preferences'
bit 0x10000000 (the game's 0x20, [guess: show all orders]) and the type's
mix bit 1 allow, the sentry's wait (0x40000001, placed without moving on);
the middle row from 0xe with the special actions, the mix's automatic
bombard (0x40000002), the workers' actions and the air missions, and with
that preference the mix's 0x40001000 and 0x40002000; the top row from 0
with the rest of the mix. Each row is first counted and centred: its
first slot (14 less the count) / 2 past the row's start, but never before
it. A command's index among all 59 (orders 0, special actions 7, workers'
actions 20, air missions 37, the mix 42 on; `main_gui_command_at(word, k)`,
0x0055ba60, gives the command of a word's k-th) gives its text (the index
plus 6) and its pictures; its tooltip is `main_gui_command_tooltip(slot)`
(0x005615c0), and the button is opened (slot 4) with its 0x630 cleared.

`main_gui_button_press(button)` (0x00563600 / 0x005577f0): below 0x2a a
command button, after the tooltip is hidden and the timer polled: its
command issued for the selected unit, or in a network game, for the
selected unit only, issued for the commands that take a tile or need no
message (the go-to, bombard, airdrop, the roads to a tile, the colony
elsewhere, the automatic bombard and air bombing, recon, rebase, rename,
go to a city, bombing, airlift, precision bombing, load), else sent
(`mp_send_unit_command(id, command)`; the disband where the player confirms
it, the city's founding `mp_send_build_city`, the wait `mp_unit_wait`).
From 0x2a, C3X's Main_GUI_Buttons: the map (the navigator toggled
[guess: its two maps], redrawn, the button's text and tooltip from the
labels 0 and 8 or 1 and 9), the diplomacy screen
(`diplomacy_form_do_diplomacy(-1, 0, -1, 1, 0, 0, 0, 0)`), the espionage
[guess] screen (`diplomacy_screen_open(-1)`), the palace (unless the
setup's 0x1a72), the victory status, the spaceship, 0x00558700
(`game_start_single`, on the interface), the menu (`map_m_key`), the
Civilopedia (MENU_Main), the advisors (opened, refreshed, the popups
closed, run modal; a key they leave at their 0x251c is posted to the
window, WM_KEYDOWN), the previous and next city (`main_screen_zoom_key(1
or 0, the cities' mode)`), the cities' mode toggled (its button's pictures
and tooltip, labels 0x16 and 0x17), the previous and next unit
(`main_screen_bracket_key`), the units' mode toggled (labels 0x12 and
0x13), and the group's move of all its units or of the like ones only
(the two buttons' pictures, then `main_screen_group_move(unit, like)`,
0x004f6200, which issues the go-to, or a rebase for an aircraft, with the
screen's 0x4e95 set). GOG's tail-jumps to three of these; the calls are the
same. Past 0x3b, nothing.

`main_gui_click_status_panel(x, y)` (0x00561b90 / 0x00555f80): below the
panel's middle, the turn's end box (0x2f by 0x1c from the panel's left at
the middle): with a unit selected, a click in it ends the turn and one
elsewhere centres the map on the unit (`main_screen_center_on`); with
none, it ends the turn where the turn waits for it (`turn_waiting`, and
with 0x584 set first where the debug bits' 2 is set, which a network game
clears with 0xc first) or in a network game. Ending the turn draws the box
pressed where the interface is open (`sprite_draw_for_hud`, sprites 41
and 44; Steam also tests a byte of its .rdata, 0x0068ac38, which is 0, and
GOG does not), selects no unit and in a network game tells the others
(`mp_send_end_turn`), else clears `turn_waiting`. Above the middle, on the
unit's picture (its icon's sprite, `unit_icon_index(type, player, 0)` of
`unit_icons`, placed by its size) or the units it carries beside it
(`unit_carried_count`, squeezed to the panel's width): the k-th of the
units on its tile that are it or in it (the tile's units walked with
`tile_units_get`, the next slot kept 4 below the return address), woken
and selected where it has moves left and is in no army, then the
interface refreshed. Its two divisions trap on a zero divisor as the
original's do.

## The map

### The map's renderer

The renderer (C3X's Map_Renderer; `map_renderer.h`) is the global object
`map_grid_object` (0x009e9da0 / 0x009c75a0) that draws the map a tile at a
time, and a tile a layer at a time, through its vtable of 73 thiscall slots
(0x00687614 / 0x0066a508; its base class's, 0x0068d900, has `_purecall`
from slot 21 to 67). Both releases lay out the slots and the object alike.
The fields its hand-written slots read: whether the grid is shown (0x2b8)
and a mode's range around a tile (0x2bc, the range at 0x2d0 around 0x2d4,
0x2d8), the two outlines' colours (0x2c0, 0x2c8), its flags (0x2dc), the
map it draws (0x2e0, the game's), the offsets of its view where the screen
wraps (0x3e9c, which the animator reads), the copies of the names of the
art files it read last, and the resources' cells (0x3eac, their shadows'
0x3eb0). Slots marked * are hand-written (`civ3/ui/map_renderer.cpp`); a
tile's place on the surface is (px, py), and `layers` holds a bit per layer
of slot 19.

| slot | Steam | GOG | C3X's name | arguments |
|---|---|---|---|---|
| 0 (0x0) | 0x00415520 | 0x00414910 |  |  |
| 1 (0x4) | 0x00415540 | 0x00414930 |  |  |
| 2 (0x8) | 0x00415560 | 0x00414940 |  |  |
| 3 (0xc) | 0x004cf6d0 | 0x004c7ac0 |  |  |
| 4 (0x10) | 0x004cf6b0 | 0x005f9930 |  |  |
| 5 (0x14) | 0x004ca9f0 | 0x004c3170 | Check dword 9AFD34 |  |
| 6 (0x18) * | 0x006047f0 | 0x005f4990 | Draw Tile Terrain | (x, y, surface, px, py, neighbours) |
| 7 (0x1c) | 0x00606f80 | 0x005f71e0 | Draw Tile City and Victory Point | (player, x, y, surface, px, py) |
| 8 (0x20) * | 0x00606120 | 0x005f6370 | Draw Tile Forests Jungles Swamp | (x, y, surface, px, py) |
| 9 (0x24) | 0x00606ef0 | 0x005f7150 | Draw Tile Resources | (player, x, y, surface, px, py) |
| 10 (0x28) * | 0x00604a40 | 0x005f4be0 | Draw Tile Mountains Hills Volcano | (x, y, surface, px, py, layers) |
| 11 (0x2c) * | 0x00605f50 | 0x005f61a0 | Draw Tile Irrigation | (player, x, y, surface, px, py) |
| 12 (0x30) | 0x006068e0 | 0x005f6b20 | Draw Tile Buildings | (player, x, y, surface, px, py) |
| 13 (0x34) | 0x00606c10 | 0x005f6e70 | Draw Tile Pollution | (player, x, y, surface, px, py) |
| 14 (0x38) | 0x00606710 | 0x005f6950 | Draw Tile Railroads | (player, x, y, surface, px, py) |
| 15 (0x3c) * | 0x00605230 | 0x005f53d0 | Draw Tile Rivers and Flood Plains | (x, y, surface, px, py, layers) |
| 16 (0x40) | 0x00606550 | 0x005f6780 | Draw Tile Roads | (player, x, y, surface, px, py) |
| 17 (0x44) | 0x00604f80 | 0x005f5110 | Draw Tile Territory | (x, y, surface, px, py) |
| 18 (0x48) | 0x00605d20 | 0x005f5f80 | Draw Tile Tnt | (x, y, surface, px, py) |
| 19 (0x4c) * | 0x00604540 | 0x005f46e0 | Draw Tile by XY and Flags | (player, px, py, surface, neighbours, x, y, layers) |
| 20 (0x50) | 0x004caa20 | 0x004c31a0 | Draw Tiles |  |
| 21 (0x54) * | 0x004caa90 | 0x004c3210 | Draw Tiles by Flags | (player, px, py, surface, rect, x, y, layers) |
| 22 (0x58) | 0x004cbf80 | 0x004c46e0 | Draw Airfield |  |
| 23 (0x5c) | 0x004cbee0 | 0x004c4640 | Draw Barbarian Camp |  |
| 24 (0x60) | 0x004cb100 | 0x004c3880 | Draw Terrain Images | (art's high bits, art's low byte, surface, px, py, neighbours, landmark) |
| 25 (0x64) | 0x004cb000 | 0x004c3780 | Draw City Image |  |
| 26 (0x68) | 0x004cbf20 | 0x004c4680 | Draw Colony |  |
| 27 (0x6c) | 0x004cb550 | 0x004c3cb0 | Draw Flood Plains | (sides, surface, px, py) |
| 28 (0x70) | 0x004cb960 | 0x004c40c0 | Draw Forests Large | (kind, picture, surface, px, py, landmark) |
| 29 (0x74) | 0x004cb9f0 | 0x004c4150 | Draw Forests Pines | (same) |
| 30 (0x78) | 0x004cba80 | 0x004c41e0 | Draw Forests Small | (same) |
| 31 (0x7c) | 0x004cbde0 | 0x004c4540 | Draw Fortress |  |
| 32 (0x80) | 0x004cbe40 | 0x004c45a0 | Draw Barricade |  |
| 33 (0x84) | 0x004cc360 | 0x004c4ac0 | Draw Resource |  |
| 34 (0x88) | 0x004cbea0 | 0x004c4600 | Draw Goody Huts |  |
| 35 (0x8c) * | 0x004cce30 | 0x004c5570 | Check Map Zoom | (surface, x, y, px, py) |
| 36 (0x90) * | 0x004cd050 | 0x004c57a0 | Check Map Zoom | (surface, x, y, px, py) |
| 37 (0x94) | 0x004cb350 | 0x004c3ab0 | Draw Hills | (kind, corners, surface, px, py, landmark) |
| 38 (0x98) | 0x004cb900 | 0x004c4060 | Draw Irrigation | (base terrain, corners, surface, px, py) |
| 39 (0x9c) | 0x004cbc00 | 0x004c4360 | Draw Grassland Jungles Large | (kind, picture, surface, px, py) |
| 40 (0xa0) | 0x004cbc50 | 0x004c43b0 | Draw Grassland Jungles Small | (same) |
| 41 (0xa4) | 0x004cbd20 | 0x004c4480 | Draw Mines |  |
| 42 (0xa8) | 0x004cb2c0 | 0x004c3a20 | Draw Mountains | (kind, corners, surface, px, py, landmark) |
| 43 (0xac) | 0x004cbb10 | 0x004c4270 | Draw Marsh Large | (kind, picture, surface, px, py) |
| 44 (0xb0) | 0x004cbb60 | 0x004c42c0 | Draw Marsg Small | (same) |
| 45 (0xb4) | 0x004cbbb0 | 0x004c4310 | Draw Volcano | (kind, corners, surface, px, py) |
| 46 (0xb8) | 0x004cc140 | 0x004c48a0 | Draw Outpost |  |
| 47 (0xbc) | 0x004cb280 | 0x004c39e0 | Draw Polar Icecaps | (picture, surface, px, py) |
| 48 (0xc0) | 0x004cbd60 | 0x004c44c0 | Draw Pollution |  |
| 49 (0xc4) | 0x004cbda0 | 0x004c4500 | Draw Craters |  |
| 50 (0xc8) | 0x004cbce0 | 0x004c4440 | Draw Railroads |  |
| 51 (0xcc) | 0x004cb590 | 0x004c3cf0 | Draw Rivers | (sides, picture, surface, px, py) |
| 52 (0xd0) | 0x004cbca0 | 0x004c4400 | Draw Roads |  |
| 53 (0xd4) | 0x004cc2b0 | 0x004c4a10 | Draw City Ruins |  |
| 54 (0xd8) | 0x004cce20 | 0x004c5560 | null | (player, surface, x, y, px, py) |
| 55 (0xdc) | 0x004cb3e0 | 0x004c3b40 | Draw Territory Border |  |
| 56 (0xe0) | 0x004cce20 | 0x004c5560 | null | (player, surface, x, y, px, py) |
| 57 (0xe4) | 0x004cc010 | 0x004c4770 | Draw Radar |  |
| 58 (0xe8) | 0x004cb620 | 0x004c3d80 | Draw LM Terrain | (terrain, surface, px, py) |
| 59 (0xec) | 0x004cb6e0 | 0x004c3e40 | Draw Tnt Row0 |  |
| 60 (0xf0) | 0x004cb8b0 | 0x004c4010 | Draw Row1 |  |
| 61 (0xf4) | 0x004cb810 | 0x004c3f70 | Draw Tnt Row2 |  |
| 62 (0xf8) | 0x004cb780 | 0x004c3ee0 | Draw Tnt Row3 |  |
| 63 (0xfc) | 0x004cb730 | 0x004c3e90 | Draw Tnt Row4 |  |
| 64 (0x100) | 0x004cb860 | 0x004c3fc0 | Draw Tnt Row5 |  |
| 65 (0x104) | 0x004cf6c0 | 0x004c7ab0 | null | (player, x, y, surface, px, py) |
| 66 (0x108) | 0x004cc270 | 0x004c49d0 | Draw Victory Point |  |
| 67 (0x10c) | 0x004cb5e0 | 0x004c3d40 |  |  |
| 68 (0x110) | 0x004cb240 | 0x004c39a0 | Toggle Grid |  |
| 69 (0x114) | 0x00604320 | 0x005f44b0 |  |  |
| 70 (0x118) | 0x00604390 | 0x005f4520 | Draw Info Dialog Tile |  |
| 71 (0x11c) | 0x004ca960 | 0x004c30e0 | Draw Tiles | (player, surface, 0) |
| 72 (0x120) * | 0x004cd2c0 | 0x004c5a10 |  | () |

Slot 19 (`map_renderer_draw_tile`) keeps the layers of the tile's parity
(the first four for an odd x + y, the rest for an even one, odd_layers and
even_layers [guess: the two halves of a tile's diamond]) and calls each
layer's slot in a fixed order: the terrain (bit 1), the mountains (0x4010),
irrigation (0x800), the rivers (0xe), the TNT (0x40), the forests (0x20), a
landmark's terrain (0x60, slot 58, where the tile is a landmark), the
territory (0x200), the roads and railroads (0x400), the buildings (0x80),
pollution (0x8000), the resources (0x1000), the city (0x2000), slot 65
(0x10000), and the units, the outlines and the fog (0x100).

Slot 21 (`map_renderer_draw_tiles`) draws around a tile on the map, or
under a rectangle of the main screen (`main_screen_tile_from_point` of its
corners, the surface clipped to it), or the tiles the screen shows: each
tile on the map, wrapped, by slot 19, with the neighbours it faces of the
tile around (the bits of its sides [guess]), or those of its sides that the
player has explored (all for no player, 0 and below; the even tiles their
own). The corners of the tiles it walks are locals of its frame that the
loop reads back on each step, so its calls go below the frame.

Slot 6 draws the terrain's art of the tile below (slot 24, with whether the
tile is a landmark) and, on a map that does not wrap north to south and has
its flag 4, the polar caps on its two top and bottom rows (slot 47, a
picture of eight by the game's generator seeded with the tile's index times
21031 plus the map's seed). Slot 8 draws a forest, jungle or marsh: the
generator seeded with the index times 1313 plus the seed, stepped four
times, chooses its picture, small where a diagonal neighbour is coast or one
of the two to the east and north is hills, a volcano or mountains, of a
kind by the base terrain (plains 1, tundra 2, grassland, marsh and volcano
0, and for the rest the original's py, which its frame holds where the
variable is unset). Slot 10 draws mountains, hills and volcanoes with their
corners joined to the high diagonal neighbours, but for a pattern of
midpoints (the k-th neighbour's midpoint with the tile: for k 1 and 2, 3x -
y divisible by 7, x + 2y by 5 or 7x + y by 11; else 3x - y or x - 2y by
5), snow-capped mountains of kind 3, else by the forests and jungles around
them, a draw breaking a tie. Slot 11 draws the irrigation the player sees,
joined the same way. Slot 15 draws the rivers of the four neighbours on the
sides that run into the tile and their flood plains (slot 27), then by
`layers` (2 where nothing on the neighbours blocks them, 4 where something
does) slot 51: a river's end (a single side) is its mouth where no
neighbour is coast, else the picture is a draw of the generator seeded
with the index of the tile above times 0x845fed plus the seed, 0 where
there are flood plains. Its west neighbour's flood plain sets its flag
again instead of the mask's bit 1, so that bit is never drawn, and its
south neighbour's test of a city or high terrain is kept in the y
parameter's slot. Slots 35 and 36 draw the grid's outline (where it is
shown, or the achievements' byte outside a network game [guess]) and a
mode's range's (where it is shown and the tile is within the range): a
diamond of four lines of the zoom's size, the upper two by the game's map's
zoom and the lower two by the renderer's.

Slot 72 (`map_renderer_load_images`, C3X's Map_Renderer_load_images) reads
the map's art: each file of the terrain's (its name in one of three tables
of names, `art_terrain_files`, `art_river_files` and `art_low_terrain_files`,
which lie apart by other distances in the two releases, or after
`art_names`) that the scenario resolves to another path than the copy of
its name the renderer kept, read with `pcx_read` into a surface on the
frame and cut into sprites run by run; the fog's pixels are then the exe's
own (`fog_pixels`, 0xa2000 bytes over the picture's), and the territory's
first two colours transparent. One file's name is compared with one copy
(0x2328) and kept in another (0x7bc, another file's), so both are read
every time. Then the resources' and their shadows' cells (49 pixels, 50
apart, as many as the shadows' picture holds) are made anew in arrays of
the heap, the old ones deleted, where the scenario has goods.

### The map's view

`main_screen_tile_to_point(x, y, &sx, &sy)` (0x004ec360 / 0x004e3b10,
C3X's Main_Screen_Form_tile_to_screen_coords): half a tile of the zoom a
step from the first tile shown, the short way round on a map that wraps,
less the middle tile's place within its half tile; the map's zoom is asked
anew for each size. `main_screen_unit_at(x, y, except)` (0x004ec6e0 /
0x004e3e90, C3X's Main_Screen_Form_find_visible_unit) gives the unit the
screen shows on a tile: a moving or fighting one, or the selected one, at
once; else of those its player sees (all with the debug bits' 8, which a
network game clears with 0xc) the best defender of each class, by
`fighter::prefer_defender` of its defence with its fortification's bonus
and hit points, the sea's on water and the land's on land.
`screen_shake()` (0x004f9740 / 0x004f0660) moves the main screen's picture
and the window's by `rand() % 4 - 2` in x and y, through their DCs
(StretchBlt), and back at the next call.

`main_screen_draw_city_hud(surface)` (0x004edeb0 / 0x004e5580, C3X's
Main_Screen_Form_draw_city_hud) draws the cities' boxes on the map, unless
the advisors are shown, on the surface (the screen's own for none) with its
clip reset and restored, the frames through the OpenGL renderer of C3X's
(`opengl_renderer`). For each city of the list whose tile the screen's
player has explored (all with the debug bits' 8) and that is on the
screen, or in the map's first column: its name, with the civ's adjective
in brackets by the preferences' 0x200000; for the player's own city (or
with the debug bits' 8, which a network game clears with 0xc) the turns it
takes to grow (from its food, surplus and the food each level takes, 9999
shown as "--" where it has no surplus or needs an aqueduct or a hospital)
and its production with the turns it takes. The box is the widest line's
width and 0xc, rounded up to even, centred on the tile, its top 7/8 of a
tile and 10 pixels below the tile's place:
the name on black, a band and the production's box below it, the size's
box of the owner's colour to the left and, where the city has a HUD icon,
its icon's box to the right, framed by four lines; the governor's settings
frame the production (0x10) and the size (1). The size is shadowed by the
preferences' 0x2000000 and coloured by its growth: white while it grows,
red where it starves, yellow where it stays. Above the box go the harbour's
and airport's icons, and the barracks' for the screen's player's cities.
Every coordinate asks the map's zoom anew, in the original's order, and the
colours ask jgl whether it draws RGB565.

### The animator

The animator (C3X's Animator, `animator.h`) is the main screen's object at
its 0x2e1b8. `animator_update()` (0x004f7be0 / 0x004eec40, C3X's
Animator_update) runs a frame: the time since the last, in seconds by
QueryPerformanceCounter and its frequency (an x87 division); nothing more
while the turn does not wait, nothing asks for a redraw, no moves are
pending and it is not running. Where the screen's middle tile moved or a
redraw is asked for, it draws the map anew (the renderer's slot 71 and its
overlays) at the middle tile and, where the view wraps, a map's width or
height back; else the changed tiles where asked. It refreshes the
interface and its map list, starts a battle and queues the units' moves on
the first of eight frames or after drawing, sets the cursor by the mode
(kept where the screen asks it to), animates the interface and the go-to
path, drops the spent timers, steps the animations and draws each on its
tile (moved with a volcano's eruption), then the effects and the map's
messages, ending those whose time is up, and shows the changed rectangle
(the whole screen after drawing, where asked or while it shakes), and keeps
the frame's count, time and rectangle.

## The city screen

The city screen (C3X's City_Form; `city_form.h`, `civ3/ui/city_form.cpp`)
is the global form `city_form` (0x0075ada0 / 0x00740a00, 0x99e0 bytes), a
window with the map of the city's tiles in its middle and its panels around
them. The fields its hand-written methods read are in `CityFormLayout` and
`CityForm`: whether it shows a city (0x19cd) and which (0x19ec, the global
`city_form_city`), what opened it (0x19e4), the controls' buttons (0x19f0
the production's, 0x20c4 the city view's, 0x2798 to 0x5090 the others,
0x42e8 the draft), the sprites its art cuts (0x5764 the background, from
0x5cb0 the commerce's and the resources' icons, 0x5d8c and 0x5db8 the
food's), the panels' boxes (0x66bc to 0x6864), the units' scroll bar
(0x68bc), the production list and queue (virtual bases at 0x7c80 and
0x8368), the mouse's state (0x96ac to 0x96c4), the unit's animation
(0x96c8) and the texts it reads from `Text\labels.txt`'s city screen
sections (0x9850 to 0x98bc).

### Its vtable

The vtable is at Steam .rdata 0x00682914, GOG 0x006658b0 (the constructors
at 0x004172b1 / 0x00416681 store it), the window's (above) with these
slots of the screen's own; both releases lay it out alike. Slots marked *
are hand-written.

| Slot | Steam | GOG | What |
|---|---|---|---|
| 0x00 | 0x00417410 | 0x004167e0 | its destructor |
| 0x58 * | 0x0041a5d0 | 0x004196f0 | `city_form_draw` (C3X's City_Form_draw) |
| 0x64 | 0x00426eb0 | 0x004257c0 |  |
| 0x6c * | 0x0041f6b0 | 0x0041e2c0 | `city_form_mouse_move` (x, y) |
| 0x74 | 0x004212d0 | 0x0041fdf0 |  |
| 0x80 | 0x00421490 | 0x0041ffb0 |  |
| 0x8c * | 0x00420b00 | 0x0041f6d0 | `city_form_key_down` (character, key) |
| 0xd4 | 0x0041c870 | 0x0041b6c0 |  |
| 0xe8 | 0x00426f20 | 0x00425830 |  |
| 0x118 | 0x00416d20 | 0x004160f0 |  |
| 0x120 | 0x004163d0 | 0x00415000 |  |
| 0x128 | 0x00416040 | 0x00414f10 | the layout of its parts, after it opens and draws the yields |
| 0x148 | 0x00420740 | 0x0041f310 |  |
| 0x170 to 0x178 | 0x004286a0, 0x00428580, 0x00428590 | 0x004270f0, 0x00427060, 0x00427070 | past the window's |

The slots' purposes come from their callers and their bodies: the draw is
the window's own drawing (0x58), which `window_refresh` runs; the newgame
session's moves over the screen reach 0x6c with the mouse's place, and its
keys (Escape closes the screen there) 0x8c, with the window's
(character, key) of the main screen's keys.

### The functions

- `city_form_show` (0x00422bf0 / 0x004216a0, C3X's City_Form_open), from
  the map's city, the advisors and the turn's messages: unless it shows a
  city, it keeps the main screen's state for its close (the message log's
  and two windows' being shown, the zoom), zooms the map out, closes the
  advisors, centres the map two tiles above the city, enables the draft
  button where the city can draft and the player controls it (or anyone
  outside a network game with the debug bits' 4), draws the citizens, steps
  the tutorial, sets the controls' buttons' pictures and sounds for the
  player's city or another's, and runs its modal loop (slot 0x110).
- `city_form_refresh` (0x0041d310 / 0x0041c0b0), from the city's rules
  (`docs/re/cities.md`) after the production changes: the production list
  filled anew, the unit's animation of its owner's era loaded where the
  city builds a unit, and the window refreshed.
- `city_form_load_art` (0x00418160 / 0x00417520), from the scenario's load
  (Steam 0x005a8270, between its progress messages, with the other screens'
  art): each picture of `Art\City Screen` that the scenario
  resolves to another path than the screen kept, read and cut into the
  sprites (`City Screen\background.pcx` whole; the icons and buttons a cell
  at a time), the controls' buttons made with their tooltips' labels, and,
  where `Text\labels.txt` resolves anew, its sections' lines (#CITY SCREEN
  labels, the city's name lines and the mouse-over regions with their sounds
  and tips) kept in blocks of the heap. The same 24 strings and calls in both
  releases pair it with GOG's.
- `city_form_draw` (slot 0x58): the background and the map with the
  yields and the border of the city's tiles (below), the citizens, the
  header (`city_form_draw_header`, 0x00419fe0 / 0x004191c0) and the
  improvements' list (`city_form_fill_improvements`, 0x00423230 /
  0x00421cb0); the culture, its owner's in the city against the next power
  of the RULE's border factor (`scenario_border_factor`, docs/re/bic.md),
  with its bar 105 pixels wide at most (an x87 division kept as a float,
  then `_ftol`'s low half), "Expand in n turns" from the culture it earns
  and "label: culture/next"; the food's turns to grow ("9999" where it waits
  for an improvement, red with the starvation text when it shrinks), the
  shields' and the food's sums, the food's icons and its stock (halved
  above a line with a granary's flag 0x200 once it holds half,
  `city_form_draw_stock`, 0x0041f3b0 / 0x0041dfd0, kind 6); the commerce
  with its corruption, and tax, science and luxury with their rates and
  icons squeezed into their boxes; the luxuries (`city_form_draw_luxuries`,
  0x0041dbf0 / 0x0041c920); the strategic resources with the owner's spare
  count plus one, or the button that lists them past 8; the units in the
  city (`city_draw_units`, 0x004c7d10 / 0x004c0750) with the scroll bar
  where they overflow; the pollution; the production's picture
  (`city_form_draw_production_art`, 0x00423e50 / 0x004228a0), its turns
  (`city_form_print_production`'s second line) and the shields' stock
  (kind 4, the cost over the owner's food cost factor, which divides). It
  draws whatever the text buffer holds on the production button's surface,
  the original's leftover.
- `city_form_print_production` (0x0041c610 / 0x0041b4c0, C3X's
  City_Form_print_production_info): the two lines of the production, its
  name and its turns; its callers pass the line's size, which it does not
  read.
- `city_form_draw_yields` (0x00422190 / 0x00420c40) and
  `city_form_draw_border` (0x00422480 / 0x00420f20): of the 21 tiles of
  the city's area that its owner has explored and owns, the yields (those
  another city works marked), and a line toward each diagonal neighbour
  outside the area that the city controls.
- `city_form_draw_improvement_icons` (0x004227a0 / 0x00421240), the
  improvements' list's callback that draws a row: the icon, then four
  groups of small icons (the gold it costs, its tourism [guess], its
  culture, the happy faces of a building of characteristic 4 that the
  government allows and is not obsolete, doubled by a wonder). The two
  releases keep its counts in different stack arguments' slots, which no
  caller reads (`dead_args`).
- `city_form_draw_food` (0x00423fa0 / 0x004229f0): the food eaten from the
  left of its box, the surplus from the right of its own, squeezed to fit.
- `city_form_mouse_move` (slot 0x6c): for the player's city (or another's
  outside a network game with the debug bits' 4), the region under the
  mouse from the screen's map of regions and the panels' boxes, the cursor
  and the sound of a new region; over the citizens, the one under it with
  its tile's yields and tip; over the units' rows, the unit's name as a tip.
  Its early returns (after the citizens' highlight, after the lists' hover)
  are the original's, which the golden master's value hashes caught.
- `city_form_key_down` (slot 0x8c): Delete, Escape and Enter, F1 to F6,
  the arrows, G (with Ctrl the grid), Q (with Shift the kept queue), H and
  the debug keys S, A and B (`docs/re/debug.md`); it reads Shift with
  `GetAsyncKeyState`, as the original does, and returns 1.

The newgame session opens the screen, changes the production and a
citizen, and battles opens it too; with the draw, the mouse's and the keys'
slots hand-written, their value and screen hashes match the original's.

## The diplomacy screen

The diplomacy screen (C3X's DiploForm; `diplomacy_form.h`,
`civ3/ui/diplomacy_form.cpp`) is the global form `diplomacy_form`, on which
the player meets another player's leader, reads its words and trades. The
fields its hand-written methods read are in `DiplomacyFormLayout`: the other
party (0xe98, a player), the meetings so far (0xe9c, which pick the AI's
line), whether it is open (0xea7) and the two meet (0xea8), its outcome
(0xeac: 1 the other takes offence, 2 to 5 the AI's answers that end in war
or peace **[guess]**, 5 the player declares war), the mode (0xed8, C3X's: 1
meeting, 2 trading, 3 the other's proposal, 4 its demand), the offers of
each side by player (C3X's TradeOfferList, at 0xf80 theirs and 0x1180
ours, 16 bytes each: a count, the first and last of 0x18-byte items of a
kind, an item and an amount), the player's choices (0x1380), the
categories of what can be traded and their items (0x139c, 0x13a0), the
leader's art (0x1bf4) and a network game's chat field (0x2070).

The 11 categories (`diplomacy_form_assemble_tradable_items`, from the
items it writes and the names C3X gives them) are the treaties (3), the
alliances and the embargoes against a third player (32 each), the maps
(2), contact with a third (32), the strategic and luxury resources (64
each), gold (2), the technologies (128), the cities (0x200, but the
capitals) and the units of the captured type in a capital (0x2000)
**[guess]**.

The player's choices (`diplomacy_form_reset_our_message_choices`) are
messages 0x35 to 0x4d (`diplomacy_form_print_message` has their texts),
by mode: meeting, 0x3f, then at peace 0x41 (a loan, where the treasury is
below 16 a city plus 1000 over the wonders with the small flag), 0x42
(the maps, where they can be traded and are worth something) and 0x47 or
0x46 (by the contact bits 0x10 and 8), at war 0x43 (with the city of the
other's that the player's units alone stand beside, on one of the player's
landmasses, else -1; the original adds each neighbour's x offset to y as
well, so the tiles it looks at lie on a diagonal through the city) and 0x44; then 0x4c at peace without an alliance and
0x4d. Trading, where the trade is open (0xeec 1): with their offers and
none of ours 0x38 and 0x39, with both and the trade asked about (0xee9)
0x35 and 0x36, else 0x3a and 0x3b where every item is of the first three
kinds; with ours alone 0x3c and 0x3d; then 0x3e. Their proposal: after an
offence 0x48 and 0x49, after message 5 0x3f and 0x40, else 0x35, 0x36 and
0x37 without an outcome; then 0x4d. Their demand: 0x4a (outcome 4) or
0x4b (5), each with 0x45 where passage can be signed, then 0x4c and 0x4d
as above. The flags at 0xefc to 0xf02 enable them; each choice is measured
in lines at the width 0x1a8.

### The functions

- `diplomacy_form_do_diplomacy` (0x0050fd30 / 0x00505f40, C3X's
  DiploForm_do_diplomacy), from the 14 places that open the screen (the
  start of a player's turn, the AI's deals, the main screen's command):
  in a network game whose diplomacy is busy (0x76743d **[guess]**) it logs
  label 0x84 ("You cannot conduct diplomacy while the game is paused.").
  An open screen with another closes first, the player asked to confirm
  a war it declared (`CONFIRMWAR`, or `CANTCONFIRMWAR` where a treaty of
  kind 4 binds). An AI asks the player for an audience
  (`CONFIRMDIPLOMACY`), queued for the network in a network game; a
  meeting the player starts with no one chosen (-1) asks
  `diplomacy_form_choose_player` after checking contact, and an AI that
  won't meet says `NODIPLOMACY`. A person in a network game gets
  `mp_send_audience`. Then contact is made (an AI with the meeting flag
  holds its meeting at once for message -1), the offers copied in (the
  treaties first), the mode set (2 with a person, 3 with offers, 4 for
  the AI's proposal, else by the lists), the leader's art loaded, and
  for message -1 the words chosen: 0x21 at war, else 0x1f with a third
  player that both are at war with and that is aggressive toward the
  player (relations 5 or 13 above 0), from one that `rand` picks
  (`docs/re/rand.md`), else 0x20. The words' message sets the outcome (2
  gives 1, 5 3, 6 2, 7 4, 8 5); an offence ends a trade of an empty side
  and counts (relations 6, sent in a network game). Then the window runs
  (virtual 0x110 with `diplomacy_form_idle`). The defeat and skirmish
  sessions open it for the AI's peace and demands.
- `diplomacy_form_print_ai_message` (0x0051aa50 / 0x00510730), from
  `diplomacy_form_set_their_message` for messages below 0x35, an 18 KB
  switch: each of the 53 messages sets its words' parameters (the leader's
  name, the formal name, the adjective and the noun of the player, the
  other or the third that the argument names; the offers by
  `diplomacy_form_param_offers` (0x00518d20 / 0x0050ea80); the other's
  best unit or label 0x320, "Troops", for a tribute; the city that the
  argument names for a border warning) and names its section of
  `Text\diplomacy.txt`, `AIFIRSTCONTACT` (0) to `AIWILLRETURNHOME`
  (0x34); 0xc, 0xd and 0x24 have one for war and one for peace, 0x2a to
  0x2c one for the other's own deed and one for a third's. Each section
  opens with `#civ`, `#power`, `#mood` and `#random` (script_line_condition
  1 to 4): its lines grouped by the other's civilization's diplomacy text
  (RACE's 0x968, or its index less one where it has none), by the players'
  0x24 **[guess: power]** (one above, one below, otherwise), by the other's
  mood toward the player (`player_mood_toward`, 0, 4 or else) and in
  groups of `#random` lines, of which the meetings so far (0xe9c), not
  `rand`, pick one. The line becomes `temp_str`; outside a network game
  the debug bits' 4 add the section's name. Steam's code copies the names
  from .rdata, GOG's writes them with immediates.
- `diplomacy_form_set_their_message` (0x0051f9b0 / 0x005161c0, C3X's
  DiploForm_set_their_message): the other's words, the AI's above, a
  person's (0x35 and over) by `diplomacy_form_print_message`, in the font
  of size 0xe; it returns the lines they wrap to at the width given.
- `diplomacy_form_close` (0x00517970 / 0x0050d830, C3X's
  DiploForm_close): the two parties' deals in progress ended (sent in a
  network game); the war the player declared declared, or, after an
  offence, its count raised and the other's roll to declare war made
  (which draws `rand` in an online game's valuation of a technology); a
  network game's chat emptied; the offers deleted unless the mode is 2;
  the window closed and the message log refreshed.
- `diplomacy_form_reset_our_message_choices` (0x0051fa50 / 0x00516260,
  C3X's DiploForm_reset_our_message_choices): the choices above, then
  against an AI with both sides filled and not yet asked the AI's answer,
  else the foreign advisor's word (`foreign_advisor_word` through
  `advisor_say`), sound 0x13 and the time; and the AI's mood.
- `diplomacy_form_draw_tradeable_items` (0x00522380 / 0x00518aa0, C3X's
  DiploForm_draw_tradeable_items): a side's list (ours for 2), its arrows
  where it scrolls, the open categories (the side's treasury beside gold)
  and an expanded one's items, offered or not, grey where they cannot be
  traded, the selected row coloured, until the list's room (less the
  chat's lines with a person in a network game) is full.
- `diplomacy_form_assemble_tradable_items` (0x00518f00 / 0x0050ec10,
  C3X's DiploForm_assemble_tradable_items): each item of the categories,
  whether each side has it and can trade it, by the players' rules; at
  war or meeting, peace alone unless the player offers it. The offers
  are checked against them (taken off where they no longer can be; peace
  that cannot be offered starts the trade over), gold beyond a treasury
  taken off, and in a hotseat game an offer unlike the deals the two keep
  clears their flags of each other (players' 0x11e4).

## The advisors

The six advisors' screens (`advisors.h`, `civ3/ui/advisors.cpp`) are forms
whose vtable slot (Steam .rdata addresses below) shows them: each reads its
labels' sections from `Text\labels.txt` where it opens, cuts its art the
first time, and announces the advisor (sound 0x15, the time it opened, and
the advisor's word by `advisor_advice` where its slot 0x170 names one of
the six). What the advisors say is the global `advisor_words` (0x00764bb0 /
0x0074a810): the kind of the foreign advisor's word (0x104), each
advisor's word (0x108, 0x100 bytes each) and how many times each spoke
(0x708) **[guess]**.

- `trade_advisor_show` (0x005bb1f0 / 0x005ac900, slot at 0x0068c988):
  `#TRADE_ADVISOR` (23 lines at 0x5b8) and `#TRADE_ADVISOR_BUTTONS` (4 at
  0x1d14), its button shown.
- `science_advisor_show` (0x005b0ef0 / 0x005a2e40, slot at 0x0068be84):
  `#SOREN_ADVISOR` and its buttons, the other players listed (0x25e0)
  with back and next buttons where more than 8 follow.
- `culture_advisor_show` (0x00503d70 / 0x004fa4f0, slot at 0x00688e34):
  its map view redrawn, `#CULTURE_ADVISOR` and its buttons, the city view's
  button (three pictures, hidden by the set-up's 0x1a72) and the culture
  meter's.
- `domestic_advisor_show` (0x0052c500 / 0x00522440, slot at 0x006894d8):
  `#DOMESTIC_ADVISOR` (55 lines), the plus and minus pictures and three
  buttons' from one picture read again each time, its parts arranged and
  five buttons shown.
- `military_advisor_show` (0x0057ae00 / 0x0056e420, slot at 0x0068b1b8):
  three arrows, `#MILITARY_ADVISOR` and its buttons, its map view; the
  player it shows kept while in the game, else the first other met (any,
  outside a network game with the debug bits' 4); its two tables of unit
  types rebuilt.
- `foreign_advisor_show` (0x0053d6b0 / 0x00533290, slot at 0x00689b9c):
  `#FOREIGN_ADVISOR` and the two lines of its buttons, the leader's
  highlight, its eight players in order (the screen's, then those met in
  the game, then the rest), its check boxes by its mode and its scroll
  bar.
- `advisor_advice` (0x0042ce80 / 0x0042b310): an advisor's word on its
  screen (0 domestic, 1 trade, 2 military, 3 foreign, 4 cultural, 5
  science): a rare quip, or its next word by its count (from 0, past 5, 6,
  4, 1, 6 and 3), whose own function picks it and draws `rand`; the
  foreign advisor's waiting word, else on its first its text of the
  player's rank (`FOREIGNADVICERANK`, the first line whose condition holds,
  through `advisors_evaluate`).
- `advisor_quip` (0x0042c4d0 / 0x0042a9b0): one time in 500 of `rand`,
  from one of eight that `rand` picks, the first quip that applies:
  `TIMESLEEP` (23 to 6 o'clock), `MYSTERIOUS`, `GOODEVIL` on a civilization
  met (from one `rand` picks), `MILITARYNUKE`, `DISORDERNEWS`, `CARROT`,
  `ADVISORANGRY`, else `ADVISORRANDDEF`.
- `foreign_advisor_word` (0x00429960 / 0x00427fc0): the foreign advisor's
  word on the diplomacy screen, of the kind at 0x104: a player not met, a
  liar or a betrayal (0), a trade route's goods (1, `rand` picking which),
  the militaries (2) and sciences (3) compared, the cultures (4), the
  other's best unit (5), its aggression (6), its culture (7, a value
  turned over and kept below three quarters), its science (8) and the
  player's best unit (9), each a `DIPLOADVICE` section.

## The front end

The front end (`front_end.h`, `civ3/ui/front_end.cpp`) is the title screen,
the main menu and the setup screens that a new game starts from.

- `game_start` (0x0055a5e0 / 0x0054f5d0), the main menu, from the start
  of the game: the volumes (`Main Volume`'s share of 127 times `Music
  Volume`'s and `SFX Volume`'s, each truncated as `_ftol`), the version
  (`%d.%02d%c` of three .rdata constants) and its remark (`REMARK` of
  `text\version.txt`), the labels; then, until a game starts or the game
  quits (`quit_game`): the title drawn (its background in the middle, the
  version and remark at the bottom left, and labels 0xac0 to 0xacc, the
  copyright, under it), and the choice: 2 (a quick start) where its
  argument says so, 8 where a network game is being joined, else the
  menu's (`main_menu_choose`, which leaves it in `main_menu_choice`; none
  or 10 quits, 1). The choice becomes the setup's top menu, the screens'
  state is reset, and the choice runs: a new game (0); the default rules
  asked first where `GrandChoice` is 0xd5b (1, `CHOOSEDEFAULT`); a quick
  start (2, the setup's seed cleared); a saved game (3); a scenario (4, 5);
  the conquests (6, `campaign_screen_show`); the hall of fame **[guess]**
  (7); a network game (8: its type asked, `MP_CHOOSE_GAMETYPE`, the
  Internet or a LAN kept as `Location`, a hotseat game 3 and an e-mail
  game 4; then the session, or the lobby and GameSpy, or a hotseat or
  e-mail game's names, the player's `Net Name` and label 0x94, "'s_Game";
  its messages `MP_GOT_KICKED`, `MP_GAME_CANCELLED`, `MP_GAME_FULL` and
  `MP_BAD_VERSION`); and the credits (9). A choice that starts a game
  leaves the menu (the music fading where the preferences' 8 has it). The
  golden master's sessions run it once each. Steam's build keeps a
  64-bit id per network slot and two flags of a game Steam started
  **[guess]**, which GOG's has not (`game/mp_setup.h`); GOG's compiler
  drops the calls of an empty function (0x004a2040) and folds a constant.
- `main_menu_new_game` (0x005599f0 / 0x0054ea40): a new game of a mode (0
  new, 1, 2 quick start, 3 scenario). Modes 0 and 1, and a scenario without
  its world (the scenario's 0x84c), run the world setup screen, and again
  each time the setup (`game_set_up`) is cancelled; the others clamp the
  setup's settings into the map's world, a random world size (5) drawn
  from `rand` (`docs/re/rand.md`). Newgame's quick start runs it, and the
  menus session's new game through the World Setup.
- `world_setup_run` (0x005ec280 / 0x005dcd50): the world setup screen's
  art, window and run, then its choices kept in the setup's settings
  (conquests.ini's `World*`): the seed's text (10 bytes) and its number,
  or a hash of a text with anything but zeroes (h * 33 + c); a random
  world size drawn from `rand`; and each choice clamped into the world.
- `world_setup_load_art` (0x005ec4a0 / 0x005dcf70): `art\worldsetup`'s
  pictures (the background, by whose size the window is put in the middle
  of the screen; the landmass and water's nine and their small buttons;
  the climate's, temperature's and age's three), its fonts and surface,
  its choices from the setup (a new game's from the last game's
  `ActualWorld*`), its Continue and Back buttons (labels 0x280, 0x410) and
  the seed's field after "Enter Seed: " (label 0x80c), 11 "W"s wide, its
  colours by jgl's pixel format (0xb4).
- `player_setup_load_art` (0x0058e700 / 0x005819d0): `art\playersetup`'s
  pictures, the Civilopedia's description box's three, its fonts and
  surfaces; its choices from the setup (the difficulty, the civilization,
  random where it is none or not playable, the aggression, the rules but
  0x20000, the turn limit and the victory conditions); its buttons
  (Continue, Back, Description, Game Limits), a scenario's human leader
  **[guess]** and turn limit, and the chosen leader animated.
- `title_load_art` (0x00555ea0 / 0x0054b180), before the menu: each
  picture whose resolved path differs from the one it last read: the
  popups' and menus' background (a surface the popups take), the title's
  background, buttons and their alpha, the OK and close buttons' states,
  the check boxes', the popups' own art and the combo boxes' top bar and
  buttons; and the controls' styles and sizes **[guess]**. The sessions
  run it twice each.

## The Civilopedia

The Civilopedia (C3X's Civilopedia_Form; `civilopedia.h`,
`civ3/ui/civilopedia.cpp`) is the global form `civilopedia`. Its entries
(an array of pointers at 0x9178, their count at 0x9070) are of 0x12c to
0x134 bytes: a vtable (8 sets it up, 0x14 leaves its page), a name (4)
and key (0x44, 0x40 bytes each), its icons' two lines (0xc4, 0x84), its
place (0x108), its kind (0x10c: 0 a concept, 4 a government, 6 a tech, 9
a unit type, 0xc a civilization, 0xd to 0xf the game concepts' pages, 0x10
the invalid entry), its record's index (0x110) and the record (0x12c).
Each kind's table at 0x3618 (all past 0xd in 0xd's) gives a record's
entry.

- `civilopedia_read` (0x004d1590 / 0x004c9930), once a session (where the
  two files, `Text\Civilopedia.txt`'s and the icons', are those read
  before, nothing): the old entries freed, the concepts' keys
  (`GAME_CONCEPTS_KEYS`), the kinds' tables made, then the entries: the
  17 sections' heads (labels 0x598 to 0x5d8 and 0x6dc), the concepts (from
  the game's own file where the scenario's has not their sections), the
  techs, buildings, goods, unit types (those that are another's share its
  entry), worker jobs and one more, terrains and those up to 17,
  governments and civilizations but the barbarians; a record with an
  empty key is the invalid entry ("INVALID", label 0x6c0). Its count is
  worked out first and assumes the game's 14 terrains. Sorted
  (`civilopedia_compare`), each kind's table filled, the icons
  (`#ICON_<key>`) read, and each entry set up.
- `civilopedia_show` (0x004d4fb0 / 0x004ccf10): its fonts, `art\civilopedia`'s
  pictures (the pages' cover-ups into globals, eight backgrounds, the
  sections' 17 bars, the arrows, the description box and the advances'
  boxes), its window in the middle of the screen, its close, up, back
  and next buttons and two scroll bars; then opened (sound 0x15) and run.
- `civilopedia_show_entry` (0x004d3c60 / 0x004cbc20): the page shown left,
  the entry made current (0 to the count, one past the last too, else
  none), a game concept's page kept; a form not shown starts its history
  and opens; one shown drops the history after its step where asked and
  adds one, then turns the page (sound 0x1a but on its first) and redraws.
- `civilopedia_open` (0x004d3e50 / 0x004cbe10, C3X's Civilopedia_open):
  the entry whose key is the one given, or none.
- `civilopedia_link` (0x004d3be0 / 0x004cbba0): a kind's record's entry,
  from its table.

## Testing

The `overrides` suite tests every function on both releases
(`tools/recomp/tests/ui.py` makes the popups, menus, fonts, name lists, text
fields, list boxes and windows, `map_view.py` the map's renderer,
surfaces, the cities' boxes' screen and the animator, `city_screen.py`
the city screen, `diplomacy_screen.py` the diplomacy screen,
`advisors.py` the advisors' forms and words, `front_end.py` the setup
screens and the Civilopedia, and `file_browser.py` the file browser, whose
current directory the stubs keep where the hand-written browser keeps its
folder;
`gen_overrides.UI_STUBS` stubs what needs the rest of the process). The
golden master's screen hashes (`tools/tests/golden.sh`, #240) check what the
screens draw. The front end's and the Civilopedia's are the menus
session's (the World and Player Setup screens, the Civilopedia, the six
advisors) and the interface session's (the Archer's entry): the
Civilopedia's whole reading of the game's files is checked there, by the
pages it draws, and its tests here take its early return (the same files
read before), as its reading of Text\Civilopedia.txt's hundreds of
concepts fills the tester's heap.
