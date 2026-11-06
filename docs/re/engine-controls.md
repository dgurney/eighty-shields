# Engine controls

## Hit regions

The engine's `table` is a map of rectangular hit regions. Surface links
and dropdown arrows, and the controls' tooltips, use the same object.
`civ3/include/civ3/ui/regions.h` declares its layout.

An entry is 0x20 bytes: its vtable, its RECT at +4 (left, top, right,
bottom), detail at +0x14, id at +0x18 and owned tooltip string at +0x1c.
The map is 0x60 bytes, with an embedded timer at +0x20, entries at +0x50,
capacity at +0x54, count at +0x58 and hover delay at +0x5c (1000 ms).
The array grows by ten entries. Entries can overlap.

| Address | Function | Behavior |
|---|---|---|
| 0x0060edb0 | `rect_contains` | signed coordinates, left/top inclusive and right/bottom exclusive |
| 0x0060f240 | `region_map_at` | last matching entry's index, with optional id and detail outputs; -1 without a hit |
| 0x0060f2d0 | `region_map_at_rect` | the same query, with an optional copy of the matching RECT |

An unsuccessful query leaves all outputs alone. A successful one writes
the id, then the detail, then the rectangle's four dwords in order. The
overrides worlds cover empty tables, overlaps, earlier entries behind
later misses, all four rectangle boundaries and absent output pointers.

The array owns each tooltip string. Its allocation has a count word before
the first record; the vector deleting destructor uses that count and
destroys records backwards. Growth runs only when append has filled the
capacity. It allocates ten more records, copies the rectangles, ids and
string pointers, then deletes the old array with 0x00cadbec set. That
flag makes record destruction keep the strings, transferring ownership to
the new records. A normal clear frees them.

region_map_reset receives 16 at 0x00504a07, 80 at 0x005fff4b,
and 10 at 0x005fff9b and 0x00610794. The call at 0x00614ade
passes the positive popup choice count read from its owner without a further
cap. popup_show skips the choice control for a zero count, so that caller
supplies positive counts. These constants are samples rather than a capacity bound.
Constructor/reset worlds have complete timers; initialization follows a
constructor or a clear, with no remaining array. Grow worlds have a full
array, including the initial empty capacity of zero.

## List text styles

The list part's three styles hold font pointers, color, shadow color and
shadow offsets. The font setters retain the primary font when its underlying
font is absent, but always replace the other two pointers after accepting a
nonnull primary argument.

The direct text-style setters receive one-pixel shadow offsets and shadow
color -1. Their colors are the fixed theme choices made at their call sites:
the primary color is 0x80000000 or the two outcomes of 0x0059d37e's mask/add,
the selected color also has the two outcomes at 0x0041cf29, and the alternate
color is 0x80000000. No code immediate or non-code pointer stores an address
of these setters, so there is no additional virtual caller.

The default-style setter at 0x0060cb50 has one caller, 0x0054ce8c.
It passes (0x80000000, -1, 0, 1, 0): ESI is reset at 0x0054ce11, EDI at
0x0054cc8c, and EBP is zeroed at 0x0054cc38 and never reassigned. The setter's
address does not escape either. Thus its invalid-index block 0x0060cb5d is
unreachable. The source retains its indexing, including the accepted index
three crossing the three-element arrays, without generating a state no
caller supplies.

The id search leaves the list cursor at the matched row or, on a miss,
back at the first node with index equal to count. The selecting variant
copies that index to selected; it does not substitute -1 for a miss.

## Region and scrollbar input histories

Region entries are constructed only through the vector constructors in
region_map_grow and region_map_reset. The entry constructor and deleting
destructor have no direct callers; the constructor address is passed to
those two iterators. The entries remain owned by their map. Its clear and
grow are the deleting virtual consumers, both passing three: destroy the
array and free its count-prefixed allocation. Scalar and nonfreeing
deleting-destructor flags are not generated.

region_map_at_rect has eight direct callers in the pointer dispatch methods
0x00605890 through 0x00605e40. Each passes three stack-local output addresses.
Those addresses do not escape, so its fixture always supplies all outputs.
The older index-only query does have callers passing null outputs.

Captured pointer messages continue outside their owner window. The pointer
dispatchers translate coordinates to the client and do not clamp them.
Text markup similarly supplies computed pen positions and rectangle
differences without clipping or a minimum-size check. Empty text labels
and rectangles therefore remain valid region dimensions.

Markup region ids are hypertext_count minus one, added only while the
counter is below forty. A LINK increments it; DROPLINK can use the initial
zero and produce id minus one. Detail is zero for those links and zero or
one for dropdown arrow/label regions. The tests use those producer values,
rather than arbitrary identifier words.

The scrollbar button-size tests sample ten and twenty, the normal metric
sizes supplied through scroll_bar_create's min(width,height). These samples
are not an asserted upper bound on that API. Position tests include values
outside zero through127: preferences forwards signed INI volume values
without clamping, leaving the scrollbar setter to clamp them. Empty list
range updates pass zero and count minus one.

## The list part

The list part's constructor (`0x0060bda0`) makes its arena, its rows (a
complete name list, whose virtual base takes `object_arena` and clears it)
and sets its defaults from two tables: `list_part_image_defaults`
(0x00730094, 0x48 bytes of initialised data, two words of which the
startup changes: 0x007300a4 by `ui_styles_init` and the flags at 0x007300d8,
bit 2, by 0x0056c211) and `list_part_live_defaults` (0x00cad4b8, zero until
`control_set_default_fonts` and `ui_styles_init` fill its fonts and colours).
The reset (`list_part_reset`) clears the rows, frees the arena's buffer,
forgets the owner's arena and sets the defaults again. The destructor
(still named `popup_1bec_destruct` in overrides.toml, as hand-written callers
use that name) clears the rows twice, through the list's class and its
base's, and gives the arena it held back to `object_arena`.

The setters of bounds, allocation and arena reset the part, then clear the
rows (inlined) on a list that the reset left empty, then resize the arena
when a size is given: 4 if it cannot have it. `list_part_prepare` clears
first, so its two later inlined clears never find a row (coverage.py).
`list_part_set_bounds_rect` and `choice_list_add` pass their callers'
rectangle and text, which the callers do not test; 3 for none.

The scroll bars' width (`scroll_bar_width`) is `GetSystemMetrics(SM_CYHSCROLL)`
from a static initializer.

## The button's input

The control's base (`control_construct`, its reset at vtable slot 0x170 and
its destructor) holds two engine timers: the hover's, which shows the
tooltip after the button's delay (+0x630, 0 shows it at once), and the
repeat's, which repeats a held press after `repeat_delay` (-1 for none)
and then every `repeat_interval` (the delay when that is not positive).
Both call back `button_timer` (event, control): 0 shows the tooltip at the
control's area on the screen, 1 starts the repeat's interval, 2 repeats the
press (slot 0x78 at 0, 0).

The pointer's entering plays the button's sound (only with the IFC
project, which never exists), tells the parent (slot 0xc4) and hook 14,
and starts the hover's timer. The press tells the parent (slot 0xd0) and
hook 26 the first time; a press again notes its time, tells the parent's
slot 0xc8 and hook 24 and repeats where the parent's answer is non-zero.
The release sleeps out the button's least press time (+0x618) before it
tells the parent (slot 0xcc) and hook 25. The click (slot 0x78) calls the
ids -1 and -2's hooks (ui_defaults +0x44, +0x48), hook 27, the radio
group's choice and, without a group, the parent (slot 0xd4); the group's
choice (0x00633ec0) returns 0 on every path, so a grouped button never
tells the parent of its click. A quiet button (+0x624) tells no one. Its
press and click callbacks (+0x62c, +0x628) are called with its id.

Several of these read the parent, and its hooks through it, without testing
it: a control gets input only once button_create has given it a parent.
The control's area comes from its jgl surface (+0x278, slot 0xd0); a
control without one reads its rectangle's uninitialised local, which no
control receiving input has.

The text style setters change the control's surface only once it has a
parent; their result is not read. The buttons' default text style setter
(`0x0060b280`) has one caller, `ui_styles_init`, with a palette index, -1
and offsets 1, 1.

## Region tooltips

A region map's hover (`0x0060f4a0`, from the pointer dispatch 0x00608a30)
notes its owner window, then finds the entry of the id and detail: with a
tooltip it starts the map's timer (`region_map_timer`, the entry's index,
the map's delay); the entry is noted with or without one. The timer shows
the entry's tooltip at its rectangle moved to the screen, in the map's font
or else the regions' default (0x00cadbe8, which 0x0054d151 sets) or the
engine's, with the map's colour and background. The hiding stops the timer
and hides the tooltip unless no entry is hovered.

## The scroll bar

`scroll_bar_create` (x, y, width, height, parent, id, style) runs across
when wider than high; style bit 1 makes it a child window (its window's
0x80000), bit 2 leaves out its arrows. Its arrows are buttons 1 and 2 of
the bar's thickness (two less with a border), at its ends, taking the bar's
pictures, settings and a repeat delay of 50. The "child" global
(0x00cad52c), which the windows' own bars' wrappers set (0x0060d2a0,
0x0060d2b0), adds 0x8000 to the window's style and is cleared after a
successful creation only.

The thumb's place is the position's share of the track, which is the bar's
length less its arrows and three thumbs' widths (one without arrows) and 2
more with a border; a drag puts the thumb's centre at the pointer within
the track and turns the pointer's place back into a position, dividing by
the same length (a divide error for a track of no length, which no made
bar has: a bar shorter than three of its thicknesses). A press on the
track before or after the thumb repeats a page that way while the pointer
stays past the thumb; the arrows step by one, the repeat at most each
`track_image` milliseconds after the first and at `thumb_image` steps a
second (both fields are named for their place in the layout, not their
use). During a drag or a repeat the parent hears through slot 0xe8 and the
drag callback (+0x13bc); at its end, a key or an arrow's click through slot
0xe4 and the change callback (+0x13b8). Keys: Home and End to the ends, and
for a bar up and down, Page Up and Page Down by its page; the key is the
second argument. The draw (0x0060db90) frames the bar by its border,
places the thumb, tiles the track's picture, centres the thumb's and draws
the thumb's frames, each a pixel inside the last.

Every path of these through a missing jgl surface is dead: a bar gets
input and draws only once window_create has given it one.

## The popup's setters

The OK and Cancel buttons' texts (+0x2120, +0x2124), the popup's text at
+0x5c8 (which `popup_set_title` sets; popup.h's "parent" guess for that
field is wrong) and the default OK and Cancel labels are copies from
malloc: 3 for none, and without room 5 for the buttons' texts and the OK
label but 4 for the others. The tooltips (+0x212c, +0x2128) are copies from
operator new, which none only frees. `popup_add_line` adds a line of id 0
to the list at +0x13e8 and counts it in +0x1384; 1 if the list cannot add
it.

The choices' row spacing and height are their list part's height and
width (the choices' virtual base at +0x1bec, through their vbtable at
+0x146c), half as much again for a popup of its own (no owner) without
flag 0x400 on a screen 1024 or more wide. Their check box's selection is
the same part's selected row, through its vbtable at +0x14ec.

The startup's popup defaults are the engine's font and the labels
"Cancel" and "OK"; their four text styles and three button styles come
from `ui_styles_init` with the theme's constants (colour 0x80000000 or
0x8000001f for text, 0 for buttons; shadow -1; offsets 0 or 1). The
scripts' folder is at most 0x4f bytes.

The popups' vtables share two queries of whether a popup can be dragged
(no flag 0x4000) and a hit test that answers nothing for a fixed popup
(flag 0x2000000) and otherwise is the window's (0x00608770). The game
popup's form sets three picture words at +0x14cc and two theme colours at
+0x14e0 and +0x14e4 (0x0049f3b0); popup_show sets the list part's flags 1
and 2.

## The picture grid

The popups' picture grid (constructor 0x006142d0) is a part of the
popup's choices: popup_choices_construct makes it at +0xa0 (vbtable
0x00671a78, its form 0x16c and its list part 0x6e4 bytes on) and passes 0
for a complete object, so the grid's construction of its own virtual bases
never runs, nor do the deleting destructors of a complete grid (areas.toml,
`grid_complete`). Its methods reach the bases through the vbtable, but
those entered at a base (the destructor, the attach) take `this` as the
grid plus 0xe0 or 0x658, which the thunks' vtordisps (0x8c) give.

Its own name list (+0x78) holds the pictures: a node's id is the
choice's, its item's "name" the sprite. The list part's rows hold the
captions, added together with the pictures by popup_picture_set (a
caption is optional). Its region table (+0x10) maps cells to ids.

The layout (0x00614e20) takes the largest scaled picture (+0x70 / +0x74)
and caption, and lays out rows of at most the part's +0x54 (0x12 by
default), or from its height or width when its flags 1 or 2 say so. The
attach makes the window, then a region per picture down each column; past
the first column the cells' bottom restarts at the cells' height rather
than the row's, as the original does. A cell's draw copies the parent's
background, then draws the picture centred (or calls the draw hook at
+0xb8 with the picture, the form, the id and the place), a frame (colour
+0x8) around the selected one when +0x4 asks, and the caption.

Its form's vtable (0x00671730) reaches its paint (slot 0x58, and the list
part's slot 8), its mouse slots (0x6c and 0x70, the shared no-op
0x00543290 of two arguments; 0x74 to 0x88, 0x98 and 0x9c) and its keys
(0x90) through thunks (0x00615bd0 to 0x00615c80, 0x00615cd0) that leave
`this` as the grid plus 0xe0. The bodies they jump to are shared with the
game's thunks at 0x00426d60 to 0x00426e40, through the popup choices'
dispatch (0x00619400 to 0x00619860), so they are entries of the metadata
of their own (`tools/recomp/data/Civ3Conquests.exe.json`): 0x00615560,
0x00615600 to 0x00615780 in steps of 0x40, 0x006157c0, 0x00615890, 0x00615a80 and
0x00543290 (civ3/ui/choice_grid_input.cpp).

- The paint copies the parent's surface under the grid (from the part's
  +0x28, +0x2c, the size of the form's jgl surface, slots 0xd8 and 0xdc)
  to the form's, then draws every picture.
- A mouse slot looks the point up in the region table; on a picture, the
  slot's cdecl callback (+0xbc for 0x74, then +0xc0 to +0xd8 for 0x78 to
  0x88, 0x98 and 0x9c) is given its id, which the lookup writes over the
  y argument's slot. Slot 0x74 also selects the picture (the part's
  +0xf0, from `choice_grid_find`), draws the old and the new one and shows
  the form (slot 0x128).
- The keys: the arrows and the keypad's 8, 2, 4 and 6 (no modifier) move
  the selection up or down by one, or left or right by a column (+0x5c
  pictures), within the pictures, and give 1; a move right that lands
  past the last picture is undone. Other keys give 0.
- Slot 0xf0 refreshes the form (its slot 0x124), whatever it is given.

## The list box's constructor

`list_box_construct` (0x00615ce0, complete or not: the popup's choices
pass 0, the screens 1) sets the box's, its form's, its form surface's and
its part's vtables and the bases' vtordisps, its fields from `list_box_look`
and `list_box_settings`, and its part's +0xb8 to 1, reaching the part from
the box rather than from the vbptr (box + 0x5d8 + 0xbc). Its destructor's
body (0x00615e20, entered at the form) puts the vtables back and clears the
box (`list_box_clear`).

## The popup's answers

A button's answer (0x00613680: -2 Cancel, -1 OK, else a choice's id) sets
the result to the selected choice (the check box's selection, or the list
box's id) when the choices have rows, then: Cancel gives -1 for a popup
with flag 0x40, 0 for one without choices, and nothing more for one with
choices; the answer word (+0x1fd8) is the id or 0. The popup's end calls
its owner's slot 0x114 (or its own, unless hidden by flag 0x100), then its
close where flag 0x4000 says it closes on an answer. The vtable's query
(0x006137c0) and the running popup's answer from outside (0x006138a0,
which skips a check box's popup and also redraws through slot 0x174) do
the same.

## The button's draw

The draw (0x0060a0f0) picks the state (+0x634 if it is 0 to 2, else 2
pressed or checked, 1 hovered, 0) and draws by the first it has: the
state's picture (+0x654), centred, or blended through the alpha sprite
(+0x660) over a copy of the canvas surface (+0x664) behind the button, in
a surface of its own on the stack; the state's fill (+0x648, a description
that 0x00600640 draws); the nine pieces of a frame (+0x668 to +0x6c8, by
state; the centre only with all eight others, its x the right edge's
width, as the original has it); or frame lines, an outline (+0x60c) twice
for a focused button whose parent lacks flag 0x1000, then +0x608 lines of
the light and dark colours (+0x600, +0x604), swapped and the text shifted
while it is pressed. The text is drawn by the parent (its slot 0x14) or
centred, shifted by +0x5ec/+0x5f0 when pressed, and cut with "..." where
it does not fit.

## The popup's reset

The reset (0x0060fdf0, which the popups' destructors and the start of a
filling call) calls the popup's slot 0x1a4, takes its window style, its
choices' hook and texts, its buttons' colours and pictures from the
defaults, frees its OK and Cancel texts and tooltips and its title
(+0x5c8), resets its choices' members (list box, list at +0x60, check box,
picture grid, text field at +0x17c) and its form, deletes the choice
buttons popup_show made, empties its two lists of lines (+0x13e8, +0x1418,
the name list's clear inlined) and resets its place, size and flags. A
popup whose byte 0x574 is set keeps its sprite (+0x13a8) and its look:
fonts, text styles, buttons' styles and settings, and +0x13dc. The look's
second word (+0x1fe0) takes popup_defaults' first word, where the
constructor takes its second. Last it takes the default owner and, with
one, its choices' height, spacing and place, and empties its arena (+0x5a4).

The start of a filling (0x00610510, flags, bytes) resets it, drops the
owner without flag 0x100000, sets the choices' kind (1, 2 or 4 by flags 1,
2 and 4, else 0x10), and makes its lists and choices in its arena, resized
to `bytes` (4 if that fails), or in the heap for no bytes or with flag
0x40000 (the arena still resized). Every caller passes bytes 0: the
script reader (0x00610df0) passes its flags' bit 0x80 only where that bit
is clear. So the popups' lists are always the heap's, and the arena path
never runs. It then stores the flags,
places it in its owner or centres it (and centres it for flag 0x1000),
resets its region table to 10 entries and calls its slot 0x1a8.

## The popup's layout

popup_show calls two slots of the popup around making its window: ready
(0x184, 0x00612b90) before, and place (0x58, 0x00613bb0) after. The layout
sets the text's styles and fonts on its frame's surface, counts the rows of
buttons (those before the choices, Cancel's with flag 0x40, OK's without
flags 0x10000 and 0x100), takes the margins from the text flags (half
again where jgl's screen is 1024 or more wide and the popup lacks flag
0x400; in an owner, none at the sides), places the picture (+0x13d8, its
uncut size scaled by +0x1fdc/+0x1fe0, which are always 1) and lays out the
choices. Its width is its owner's, or the widest of the choices, the
picture, the title in the form's title font (+0x164), and 50 more than a
picker's choice (text_param_lists' first, at least 200), with the
margins. By the choices' kind it selects their default (+0x5c4) and gives
the check box, list box or list popup_answer_running as their notice. The
text's height comes from its lines measured in runs (0x005ffab0 to
0x005ffbb0), split at the lines popup_add_text made from "^^" (wrapped on
their own) and a lone "^" (a line's height). The buttons' height is 7/4
of their font's +0x10, their width what the row leaves. Last it sizes the
popup, calls slot 0x188, and leaves where the choices go in popup_line_y
(their left, 0x00cade9c) and popup_line_x (their top, 0x00cade98): the
names have them the other way round.

The draw resets the surface's links, moves its window to its place (or,
in a frame, adds its place to the text's), tiles popup_13dc's background
over it unless it has an owner (else sets the window's state from
+0x1fe4), draws the picture at its origin, and draws the text's lines in
the width the margins leave, leaving the bottom of the text (or of the
picture) in popup_line_x. Every popup class's slot 0x1a0, which the draw
asks first, returns 0. The original also draws a tiled sprite (+0x13e0),
a centred one (+0x13e4) and the picture through a hook (+0x2040), which
are always null: popup_13dc's second and third words, which the
constructor and the reset copy, are never written, and the hook is only
ever set to 0.

## The popup's script

A popup's slot 0x170 (0x00610df0; the game's popup form's 0x0049f090
calls it) fills the popup from a section of a script, Text\script.txt
unless a path is given. It notes its arguments at +0x578 to +0x58c, resets
the popup and starts its filling (popup_clear_choices with bytes 0) unless
the flags have 0x80, sets the choices' kind from flags 1, 2 and 4, drops
the owner without flag 0x100000, takes the frame given (a screen's window,
0x00507600) and the default choice (+0x5c4), and gives a text field the
default text. Without a section it returns 3; where the global reader
cannot open the section, 1. Each line then goes through the text
parameters (process_text_snippet) and is: after `#`, one of the script's
24 words (script_keyword); an empty line, or `#itemlist`, ends the text, and
`#text` starts it again; a line of the text (popup_add_text); with flag 4,
a text field's line, in entered_text's buffer of its number, or the
default text for the first; a choice, of the id `#itemindex` gave or the
next row's. The words: `xs`, `ys` (the choices' height and spacing,
without an owner), `x`, `y` (the place, the other kept), `col` (+0x50 of
the choices' list part), `caption`, `checkbox`, `listbox` (the kind, and
+0x54 where non-zero), `editbox`, `active` (the default choice),
`button` (a line, popup_add_line), `extra` (+0x1f84), the sounds' `wave`
(a number or a file), `vol`, `fade`, `pitch` and `pan` (of the second
sound after a `2`), `sprite` (a picture file of the script, deferred into
+0x13a8, which becomes the picture beside the text), `comment`, and
`ok_text` and `cancel_text` (the button's text and tooltip). An unknown
word goes to the popup's slot 0x1ac, whose zero (al) ends the section: the
base class's always (0x00425eb0), the game's popup form's for the words
other than its advisor's eight (0x0049f8e0). The reader returns 0 there,
and 1 if the file ends first (the reader left open).

## The context menu

The context menu's constructor (0x00619c10), destructor (0x00619d30) and
window's making (0x00619db0) have old names in `civ3/overrides.toml`
(`research_popup_construct`, `research_popup_destruct`,
`research_popup_clear`), as has its reset (0x00619e10,
`menu_bar_key_reset`); the code is the menu's, which the map's, the
advisors' and the main screen's menus make. The menu is 0x21b4 bytes: the
form, 256 item slots of 0x1c bytes at 0x578, and its own fields
(`civ3/include/civ3/ui/context_menu.h`).

An item's flags: 1 shown (counted in the rows; 0x0061a220 and 0x0061a280
hide and show one by its slot), 2 disabled (0x0061a2e0; a chosen disabled
item is no choice, 0x0061b200), 4 a separator's, 8 checked (the third check
box sprite drawn before its text) and 0x10 with an icon (+0x14, a sprite).
Its word at +0x18 is a mark, 0 or 1, which only
`context_menu_add_item_and_set_color` sets, from the main screen's unit
menu (0x004e8850, which pushes 0 or 1): a marked item's text is drawn in
`menu_item_colors`.

The search of an id stops at the first slot whose id is -1. Slots are
filled from the first on (add_item fills slot `count`), so the slots in use
come first. The clears (0x0061a410) free each slot's texts and make it free
(id -1, flags 0) but leave its key, icon and mark; the destructor frees the
texts only.

The menu's text width grows to fit each item (0x0061af30): what is drawn
before its text (the check mark's width, the icon's width before cutting
scaled by `icon_scale_x / icon_scale`), its text and, for an item with a
'|', a gap (`str_menu_gap`, two spaces) on each side of what follows it.
Where an item is the widest, the original measures it twice, and the
hand-written code makes the same calls. `context_menu_measure` (0x0061b0c0)
does the same for a text before it is copied; its branch for no text, which
measures every slot anew, is unreachable: its only caller, add_item
(0x0061a09e), rejects a null text first (0x00619e9e), and no data holds the
function's address. The scale of the icons (0x21a0 to 0x21a8) is 1, which
only the constructor writes.

The two words at 0x21ac and 0x21b0 are hooks of the menu's drawing, copied
from `menu_hooks` (0x00cadfc4) by the constructor, the destructor and the
reset: one draws an item's background with (menu, chosen, rectangle), the
other the menu's own instead of its frame. Nothing writes `menu_hooks` by
name.

Slot 8 of the menu's vtable (0x0061a880) takes the window off the modal
windows' stack (its slot 0x114) and closes it.

The menu's window methods: its draw (slot 0x58, 0x0061add0) and an item's
(0x0061b320, old name `menu_bar_highlight`, with whether to blit its row to
the screen), the mouse's moves (0x6c, 0x0061b280), presses (0x78,
0x0061a8a0) and releases (0x7c, 0x0061a940; the right button's 0x84 and
0x88 call the left's), and its keys (0x8c, 0x0061ab50). A press off the
menu closes it and passes the press to the menu bar it drops from, at its
place there; a release over a separator or below the items chooses none
and draws the menu anew, and over an item of id -2 asks the hook at 0x2180
(with -2 and the menu), which keeps it open where it answers nonzero.
The keys are a switch over the key without its bit 0x40000, which the
original also writes back to its argument's slot and passes on so to the
parent: Return (end with the choice), Escape (end with none), Up and the
keypad's 8 (the shown, non-separator item above, from the last where none
or the first is chosen), Down and the keypad's 2 (the one below, from the
first after the last); the arrows set `menu_keyboard`. Other keys choose
the first shown, enabled item whose key letter is the character's
tolower or toupper (the C runtime's, in the C locale the game never
changes), or go to the parent's slot 0x8c.

Each of these gets its rectangle from its jgl surface's slot 0xd0, into a
local at the original's place (0x10 below the entry esp), which it passes
on. Where the surface has no jgl surface the local is left as the stack
holds it; the menu gets input and draws only while its window is made, so
its surface has one.

## The check box

The check box (constructor 0x0061de30, `civ3/include/civ3/ui/check_box.h`)
is laid out as the list box: a vbptr at 0 (vbtable `check_box_vbtable`,
0x00671de0: the form at 0x20, the list's part at 0x598), three zeroed
words and its three pictures, `check_box_images`' as it is made or reset.
Its list part's rows are a name list, and the part's `selected` is the
mask of the rows' marks, a bit by row index, which `shl` takes modulo 32.
Adding a row (0x0061e130) marks or clears the bit of the index it will
have, the row count before the add. The marks by id find the row as the
list's inlined find does: the cursor on the row, or past the last with the
index at the count where no row has the id, whose bit is then the one
changed or read. The constructor sets the vbptr and makes the virtual bases
only where it is the most derived class (its argument); the popup's
choices (0x00619209) construct it as a base with 0, their own vbptr set.

## The list box's form

The list box's vtables reach its methods through thunks: the form's
(0x006718e8) by `sub ecx, [ecx-4]` (the vtordisp before the virtual base,
0 in a list box, which is always the most derived class the engine makes
of it), the surface part's (0x006718d0, slot 3) by its own vtordisp and
0x274, the list part's (0x006718c4: its deleting destructor, attach and
draw) by its vtordisp and 0x578. The bodies they jump to are shared with
other classes' thunks (the game's at 0x00426xxx, the drop-down's at
0x00622xxx), so they are entries of the metadata of their own
(`tools/recomp/data/Civ3Conquests.exe.json`): 0x00426f20, 0x00426f60,
0x006182b0, 0x00616fc0, 0x00618ee0, 0x006188a0, 0x00616af0, 0x006187a0,
0x00618780 and 0x00618fd0. A body sees `this` as the form: the box's own
fields are at -0x64 and its vbptr at -0x60, whose vbtable places the form
and the list part. Slots 0x18 and 0x1c pass to the parent's 0x20 and 0x24
where the window's flags have 0x40; 0x64 is the mouse wheel (a row up for
a positive turn, down otherwise, where the window scrolls down); 0x70
forgets the hover row (the list part's 0xf4); 0x84 and 0x9c call the
form's 0x78 and 0x98 with `list_box_notice` set; 0x98 tells the box's
callback (0x5c) and the parent's 0x10c, 0x108 and its holder at 0x98 of the
selected row; 0xe8 is the scroll bars' notice (-2 by a column, -1 to a
row), which selects the top row where `list_box_scroll_selects` is set.

## The check box's form

The check box's form's methods (`civ3/ui/check_box_form.cpp`) take the
form, the box at -0x20: its +4 is the cursor's row, +8 a callback of a
change and +0xc one of a choice, each cdecl with the marks (the list
part's `selected`). The list part places the rows in cells of `unknown_68`
by `unknown_6c` with a gap of `unknown_48` (6, the list part's reset's)
around each, `column_rows` to a column; the row under a point (x, y) is
x / (gap + width) columns of `column_rows` and y / (gap + height) rows on,
which can be past the last row. Each row is drawn by 0x0061e6e0 (row,
marked, focus), which draws nothing where the form has no parent.

- The press (slot 0x78, 0x0061ed40) sets `engine_dispatch_window` to the
  form's parent, turns the row under the point over (by its id), and
  where the cursor was on another row, draws that row without the focus
  and moves the cursor to the row of the id; then the change's callback,
  the row of the id drawn with the focus, and `window_blit`, whose result
  it returns.
- The keys (slot 0x90, 0x0061ee30) draw the cursor's row without its
  focus first. The space turns the cursor's row over; the up arrow (and
  the keypad's 8) moves the cursor up a row, down (2) down a row, both
  clamped to the rows; the left arrow (4) moves it a column on, by
  `column_rows`, unless that is past the last row, and the right arrow (6)
  a column back unless that is before the first: the original's left and
  right swapped. Each then tells the change's callback, draws the cursor's
  row with its focus, blits, and returns 1; another key returns 0 with
  nothing more.
- The choice (slot 0x98, 0x0061efd0) tells the choice's callback, and
  returns its result or 0.
- The paint (slot 0x58, and the list part's slot 8; 0x0061f000) draws
  nothing without a parent. Unless the parent's slot 0x28 (with the form)
  says it draws the box's background, it copies the parent's surface at
  the box's place, the size of the form's jgl surface (0 without one),
  into the form's surface (`surface_copy_area`); then it draws every row,
  the cursor's with its focus. eax is left the box's vbtable, or the row
  count without rows.
- The pointer's move (slot 0x6c, 0x0061f140) plays `mouseoverleft` (where
  sounds are on) the first time it comes in (the list part's +0xf8, then
  -1), then puts the hover (+0xf4) on the row under it, or none on a
  checked row, and draws the form anew where the hover changed. Its
  forgetting (slot 0x70, 0x0061f1f0) clears both and draws it anew; slot
  0xf0 (0x0061f120) draws it anew.

The thunks of its vtables (0x0061f3a0 to 0x0061f450) subtract the vtordisp
before the form (the list part's attach and paint the part's, and the
paint 0x578 more) and jump to these, and to `check_box_attach`. Its
deleting destructors (the form's 0x0061f350, the surface's 0x0061f410 and
the list part's 0x0061f430) share 0x0061f360: the form's part's destructor
(`popup_150c_destruct`), the list part's and the form's, the box (the form
less 0x20) freed for bit 0 of the flag.

## The radio list

The radio list (constructor 0x0061c7e0, old reset name
`popup_14c8_destruct`) is laid out as the check box: a vbptr at 0
(`radio_list_vbtable`, the form at 0x28, the list's part at 0x5a0), three
words from `radio_list_defaults`, a callback of the choice at 0x14 (cdecl,
with the selected row's id), the list part's colour twice at 0x18 and 0x1c
and the defaults' fourth word at 0x20. The popups' choices use it for
their kind 16. Its list part's attach (0x0061c910) and the check box's
(0x0061dfc0) measure the rows, then make the window at the place they are
given, of the part's size, with the box flag 0x100000 unless the parent has
0x1000, which they write to the argument's slot; the radio list's returns
the measure's error, the check box's ignores it and gives the surface the
part's text styles and fonts.

## The popup's choices

The popup's choices (constructor 0x00619150) hold five controls, of which
their kind (at 0x204, the script's low five bits) chooses one: the list
box at 0 (kind 2), the radio list at 0x60 (16), the check box at 0x84 (1),
the picture grid at 0xa0 (8) and the text field at 0x17c (4). The members
share the object's virtual bases, the form at 0x20c and the list's part at
0x784 (vbtable `popup_choices_vbtable`, and each member's own,
`popup_choices_*_vbtable`), which the constructor makes where it is the most
derived class, before it constructs the members as bases (with 0). The
kind's setter (0x006192a0) makes the chosen member's window, or returns 3;
the measure (0x006199c0) runs the chosen member's, or zeroes the list
part's window size; the count (0x00619b70) is the shared rows' count, the
grid's at 0x128, or 0. The two prepares (0x00619a50, 0x00619ae0) reset
every member and give its rows the allocation or the arena, in turn, until
a setter fails. The tests of the kind's setter leave kind 2 out: the list
box's attach (`list_box_attach`) needs a list box of its own, which its own
tests have.

## The name list add at the front

`name_list_add_first` (0x0061b850; the popup's texts' add of a line at the
top) sets the list's staged name, word and tag, adds the node with the
list's own add, then moves it to the front by swapping the ids and items of
pairs of nodes, which it finds with the list's inlined seek by index: the
node at index i, for i from count-1 down to 1, with the node at index
(i + 1) mod count. The ids are swapped by xor, the items by a temporary.
Both indices are never negative, so the seek's path back from the end
(blocks 0x0061b8b0 and 0x0061b904 on) never runs. The cursor and its index
are left on the last node sought.

The engine's start-up (0x006203ec) loads the text sprites with
0x0061dbf0, which reads jackal.pcx into a surface on its stack (0x2c4 bytes
below the entry esp) and cuts the three 32 by 32 pictures from it; its
shutdown releases them (0x0061dcf0). The list box's form's thunks of its
paint (0x58, and the list part's slot 8), mouse (0x6c, 0x78) and keys (0x90)
call the bodies of "The list box's paint and input".

## The engine's check box sprites

Three static sprites at 0x00cc3734 (0x2c bytes each), constructed by the C
runtime's initializers. The start's step that would cut them from
jackal.pcx (0x0061f230: 32 by 32 at (1, 0x23), (0x22, 0x23) and (1, 0x23)
again) never runs (`docs/re/engine-legacy.md`). The shutdown (0x0061f330)
releases them all the same: the first, the third, then the second, and
returns the last release's result.

## The picker

The picker (constructor 0x006208a0, `civ3/include/civ3/ui/picker.h`) is a
drop-down choice, 0x34bc bytes: its own vtable (0x00671f9c, whose slot 0
opens it) at 0, an enabled byte at 4 (1 from the constructor) and a flags
byte at 5, the id of the choice shown at 0x1c (-1), a popup at 0x24 (its
form's vtable 0x00672160), its field at 0x215c (0x588 bytes: a form with
vtables 0x00672328 and 0x00672310 and its picker at 0x574, which the
picker's constructor sets), a button at 0x26e4, its own drop list at
0x2db8 (a list box: vtable 0x00672138, vbptr at +4 to the vbtable
0x0067213c, whose entries place its form at 0x64 and its list part at
0x5dc from the vbptr), the field's and the button's three sprites at
0x3494 and 0x34a0, and the parent window at 0x34b0.

Its flags: 1 its field's background styled before its text [guess], 2 its
choices shown (the open sets it, the close at 0x00621510 clears it), 4 its
choices in its popup's choices rather than its drop list (set with the
parent by 0x006214b0, the only writer of the parent), 8 its text drawn at
(4, 4) [guess]. The id of the current choice (0x00621c00) is the id of the
node its list's cursor is on: the popup's choices' list part (through the
vbptr at 0x1490) or the drop list's, a name list at the part's +0xc0; an
empty list gives 0. The current choice's name (0x00621b40) is its node's item's name;
with its popup the cursor is first put back on the first node of its own
id. For an empty list it reads address 4 (the null item's name), which
would fault: the game adds a picker's choices before it shows or draws it. 0x00621ce0 shows (clearing its style's bit 8, slot 4
with 0) or hides (setting it, slot 8) its button and keeps the byte at 4.
The field's close (slot 8) and its cursor's refresh, and its jgl surface's
width (slot 0xd8, 0 without a surface), have wrappers of their own
(0x006214d0, 0x006214e0, 0x006214f0).

Every picker's field and button take their sprites from two arrays of three
(0x00cc37dc and 0x00cc37d0) where none are given: `combo_set_topbar` and
`combo_set_buttons` (the front end's, 0x0054b675 and 0x0054b738) copy
them in, and their frees (0x006219c0 and 0x00621a10, both from 0x0054a540)
delete each sprite there through its slot 0 with 1 and clear it. A set
returns the end of its array in eax, as the copy's loop leaves it.

The field's constructor (0x00621d30) constructs the form, then writes its
vtables, the picker (0) and the four words after it; the destructor
(0x00621d90) writes the vtables back, clears the picker and tail-calls the
form's; its deleting destructors through the form's vtable (0x00621d70)
and the surface's (0x00621f70, `this` 0x274 into the field) free the
field where their flag has bit 0.

The text snippets' choice of a picker (`snippet_picker_text`, 0x00621a40,
from `process_text_snippet`'s `$DROPLINK`/`$DROPDOWN` with the picker's
`chosen`) walks its list (the popup's choices' or the drop list's, as the
current choice does) from the first node for the node of the id, leaving
the cursor and its index there, and returns its item's name, or 0 where no
node has the id (the cursor then past the last) or the list is empty. On a
match it reads the list's first node again and takes the null case's path
(0x00621b2e, the name of address 4) without one: the walk just found a
node, so the list has a first, and that block never runs.

### The picker's construction

The constructor (0x006208a0) constructs its popup (`popup_construct`) and
gives it the picker popup's vtables (0x00672160, 0x00672148), then its
field and button, and its drop list: the drop list's vbtable (0x0067213c)
at its +4, its form and list part constructed, the list box's constructor
with 0 (not the most derived), the drop list's vtables (0x00672138 at 0,
0x00671fc8 its form's, 0x00671fb4 its surface's, 0x00671fa8 its list
part's) and the vtordisps before the two virtual bases (each the base's
vbtable offset less the list box's own, 0). Then its own vtable, enabled
1, flags 0, no sprites, the picker as its field's, its drop list's (+0x60)
and its popup's (+0x2134) owner, chosen -1 and its other words 0. The
destructor (0x00620a30) refreshes its field's cursor, empties its drop list
(`list_box_clear`), runs the drop list's destructor (its vtables again, its
picker cleared, then the list box's, `popup_14cc_destruct`, with the form
less 4), the button's and the field's, and the popup's, which it inlines:
the popup base's vtables, its destructor, its table, its 0x1674 part, its
two arena lists (each putting `object_arena` back), its sprite, its two
buttons, its arena and its form. The popup's own destructor (0x00622010,
and its deleting destructors 0x006221d0 and, from the surface part,
0x006221f0) does the same with the lists' destructors inlined too
(`name_list_clear`, `name_list_base_destruct`). Neither's eax is read: they
end in the form's destructor. The reset (0x00621010) draws it, opens its
field (slot 4 with 0) and, where it is enabled, its button; otherwise eax
is left the open's with the enabled byte in al.

### The picker's methods

The creation (0x00620c80; x, y, width, height, the window it is made in,
flags) sets its flags from the last argument (1 `draws_background`, 2
`with_popup`, 4 `centred`, which it only sets), and returns 7 where neither
every picker's default field sprite nor its own is set. Otherwise it makes
its field's window (`window_set_rect` with a rectangle on its stack, the
height the left sprite's, style 0xa0) and returns its error; styles the
field (jgl's slot 0xb4, then `surface_set_style0` with 0x8000001f, -1, 2,
2 and `surface_set_font` with the popups' fourth font, `popup_fonts+0xc`)
where it draws its background; sets the field's sprites from the defaults
(0x00621790) where these are set; takes the button's size from its first
sprite (+0x10 wide, +0x1c high), its own or the defaults', or 25 by 25
without; where it draws its background, gives its field's own area (+0x578)
the rectangle less the button, from 0; makes the button (`button_create`,
id 1) at the field's right less its width plus 5, centred on the field's
height, its width plus 5 wide, in the field; sets its sprites (0x006218e0),
closes it, keeps x, y, the button's height (+0x18) and width (+0x10), the
height (+0x14) and the window (+0x34ac), and places its choices
(0x00621170). With its popup, the choices' byte at +8 gets bit 0. Then the
drop list's flag at +0x40, its colours (+0x3c, +0x38, +0x18, +0x1c), its
form's border 1 and +0x168 0, and bit 0 of its byte at +8. Its colours
(and those of the place) are jgl's 565 ones where slot 0xb4 answers 1,
else the 555 ones; jgl.dll always answers 0 (`docs/re/jgl.md`).

The place (0x00621170, the button's width and the creation's height):
with its popup, the field's left and bottom (on the stack, made the
screen's by `window_to_screen` of the window it was made in) give the
popup's place, its right at the field's right (the choices' part's +0x60,
else +0x30, its width); then it draws. Else its drop list's form is moved
to the field's left and bottom plus +0x18 and resized (slot 0xc) to the
width by the height less +0x18; its list part's +0x30 is the field's width
(0x006214f0), +0x34 the form's height, +0x24 gets 3, +0x48 and the box's
+0x40 0; its colours, border 0, +0x168 0, +0x16c, +0x18c and +0x190; the
part's slot 4 makes its window in the window it was made in; `window_set_font`
gives it the font at +0x34b4 where one is set; then `list_box_refresh` and
the draw. It returns 0.

The draw (0x00621050) takes the current choice's name, sets `chosen` to its
id, draws the field's sprites (0x006217f0: the defaults copied in where it
has none, the left one at 0, the middle one tiled from 0 to the width less 4
where the field is wider than the two ends, and the right one at the right),
styles the field where it draws its background, and draws the name: at
(4, 4) where centred, else in the field's area from its left to its right
less the button's jgl surface's width (its rectangle, slot 0xd4), which the
original reads without a check. Then it blits the field (`window_blit`),
whose eax it leaves. The sprites' setters copy three sprites in; the
field's resizes the field (slot 0xc) to its width by the left sprite's
height and draws them; the button's gives them to the button's images,
moves it to the field's right less its width and 4, centred on the field's
height, and draws it (slot 0x124) where the picker is enabled.

The open (slot 0, 0x00621550): with its popup, it selects its choice, places
it, gives the popup's flags 0x2210000, makes the button `ui_defaults+0x88`
(the popup's control that had the focus [guess]), sets `open` and shows the
popup (`popup_show`); else its drop list's form's parent gives it the focus
(slot 0x130), it opens (slot 4 with 0) and `open` is set, the flags left in
al. The select (0x00621610, -1 none) keeps the id, and where the field is
shown (`window_shown`, whose 0 it returns otherwise) puts its list's cursor
on the id's row, or past the last, and draws: it seeks the row twice, and
on the drop list's side writes the row's id over itself. The add
(0x00621c50) adds to the popup's choices (emptied first, with flags 2,
where the popup's flags lack 2) or to the drop list (emptied and given no
allocation first where it has no rows).

The field's slots: 0xd4 (0x00621db0) clears the button's +0x614, draws it
(slot 0x124) and closes the choices where they are open, else opens them;
the press (0x74, 0x00621e00) calls the picker's slot 4 with its choice
where it draws its background and the point is in the field's own area
(PtInRect), or the field's slot 0xd4 with 1 where it does not; the
pointer's move (0x68, 0x00621e60) sets the arrow (0x7f89) where it draws its
background, unless the field has it with +0x208 and +0x214 clear. Without a
picker the first two return 0; the third reads it unchecked. The popup's
slot 0x74 (0x00621f40, its picker at +0x2134) and the drop list's form's
(0x00621f10, its picker 8 below the form; the thunk 0x006222b0 subtracts
the vtordisp first) draw the picker and call its slot 8 where it has one,
then close its choices, reading it unchecked.

### The picker's drop list

The drop list is a list box with a word of its own before it, so that its
virtual bases are 4 bytes on from a list box's: its form at 0x68 and its
list part at 0x5e0 (`civ3/ui/drop_list.cpp`). The list box's form methods
take the box's own `this`, the form less 4, from which the box is at
-0x64: the drop list's vtables' thunks (0x00622250 to 0x00622380) subtract
the vtordisp before the form and 4 (or, for the list part's slots 8 and
the attach, the part's vtordisp and 0x57c, or 4), and jump to the list
box's bodies: the parent's slots 0x20 and 0x24, the paint, the wheel, the
hover's forgetting, the press, the notices of slots 0x78 and 0x98, the
keys, slot 0xe8, the scroll and the no-op of slot 0xf0. Three thunks keep
`this` the form, for the drop list's own methods: the pointer's move
(0x00621ed0: the form given its parent's focus, slot 0x130, then the list
box's move), the choice (0x00621ea0: the form closed, slot 8, then the
list box's choice) and slot 0x74 (0x00621f10, its picker drawn and closed,
"The picker's methods"). Its form's destructor (0x00621fb0) writes its vtables
and vtordisps, clears its picker and runs the list box's; the destructor
(0x00621f80) and the deleting destructors of its form, surface and list
part (0x00622200, 0x00622340, 0x00622360, sharing 0x00622210) then destroy
its list part and form, and free it for bit 0 of their flag.

## The edit field

The edit field (constructor 0x00623700, 0x19a4 bytes; its text's layout
in `civ3/include/civ3/ui/text_field.h`) keeps its text in a block of the
heap of its limit (+0x193c) and a byte. A new limit (0x00625f40, which
the screens call with their names' limits) makes a new block, empties
it, and copies the old block's first min(old limit, new limit) + 1 bytes
over it, the comparison signed, before freeing the old one: a text longer
than the new limit is cut without its NUL, which the original keeps. A
field without a block gets an empty one.

0x00623a90 gives, for an offset into the text and the starts of its lines
(pointers into the text, ascending, from the wrap), the first line whose
start lies past the offset, less one and less the first line it shows
(+0xb00). Its caret's timer (0x006258e0, cdecl with the field) turns the
blink at +0x1970 over and redraws the field (slot 0x124); 0x00624b40 is
the redraw for a slot of two arguments.

### The edit field's methods

Its state past the form (`text_field.h`): its text, whether it changed
since its paint (+0x1938, which edits and caret moves set and its paint
clears), its limit, the first character a field of one line shows
(+0x1940), its background, the selection's text and background colours
(-1 for the field's background and its text's colour), its frame's light
and dark colours and width, its padding, the last key's modifiers (+0x1960:
1 Shift, 2 Ctrl), its flags (+0x1964: 1 Tab out of its parent's last
control goes on in the parent's parent, which the text field group's
fields are made with; 2 its text shown as asterisks, the group's fields
where its list part has flag 0x1000), where the selection starts and the
caret (+0x1968, +0x196c, offsets into its text), the caret's blink and its
timer. Its scroll bar is at +0x574; the first line a field of several
lines shows is the bar's position (+0xb00) and its last first line the
bar's maximum (+0xaf8).

The constructor (0x00623700) builds the form, the scroll bar and the timer,
sets the vtables (0x00667188, its surface's 0x00667170) and takes its
colours, frame width and padding from the interface's defaults (0x00cc37e8,
0x0073044c), every other field 0. The destructor (0x006237f0) frees the
text, puts that state back, resets the timer and refreshes the form's
cursor. The creation (0x006238b0, x, y, width, height, parent, tab out)
calls the destructor, returns 3 without a parent, sets a limit of 10,
makes an odd width above 1 one less, and makes its window with style
0x2020 in a parent of flag 0x1000 (the file browser's) and 0x102020 in the
others; then its surface's markup off, its text style the defaults'
(0x00cc37f0, 0x00730458 to 0x00730460), the I-beam cursor (0x7f01), the
caret at its text's end, a redraw, its blink every 500 ms (0x006258e0), a
redraw again and its tab out flag.

A field's lines are its jgl surface's height in its surface's lines, at
least 1, measured again where it is (each method does this inline, with
the same calls). Its masked methods copy the text into a local of 0x100
bytes (an strcat onto it emptied) and replace each character with `*`; a
text of the file browser's limit (0x104) runs past it, as in the original.

The wrap (0x00623ad0, lines, count) gives 1 and wraps nothing for a field
of one line; else its jgl surface's rectangle less its padding each side,
and its scroll bar's width where that is shown, wraps the text (or the
asterisks) into the starts of the lines and their count. For asterisks the
starts point into the wrap's own local, which its callers read after it
returns (below). The caret's point (0x00623c60, lines, count, offset, x,
y) gives the width of the offset's line up to it plus the padding, and the
line's index from the first shown times the line height.

#### The edit field's paint

The paint (slot 0x58, 0x00623cd0) draws the caret while it blinks on, while
the field holds the input (`window_state` 0x68), or while it holds the
second (0x6c) and something holds the first. It starts the jgl surface's
clip (slot 0xc4), clears the form to its background, takes its jgl
surface's rectangle (slot 0xd0) and draws the frame a pixel in at a time,
then backs out to the frame's edge but for the padding across. A field of
several lines wraps its text, less its scroll bar's width where shown. Where
its lines are more than it shows, a scroll bar not shown takes its width
from the rectangle and the text is wrapped again; the bar's range is set to
the lines past its rows and the bar opened where it is not shown or its
range differs; then its width is taken from the rectangle again (twice in
all, as in the original) and a field of several lines wraps once more.
Otherwise the bar's range is emptied and the bar closed where it is shown,
else the text wrapped. After a change, a field of several lines with more
lines than it shows scrolls back while the caret is before the first line
shown, then on a line at a time while (the first line shown + 1) times
its rows is below its lines and the caret is past the start of the last
line shown, until the last line is shown or the bar's position reaches
its maximum.

The text is clipped to the rectangle: a field of one line draws its text
from its first character shown (its asterisks from their start), one of
several its lines from the first shown. The caret is a vertical line of
the surface's text colour, a line high, at the width of the text up to it
plus the padding: in a field of one line half the room left under a line
down, in one of several on its line, less half the line's descent, where
that line is shown. With a selection and the focus (0x00625f30), its
rectangles are tinted three times: the background to the selection's
colour + 1, the text's colour to the selection's text colour, and the
selection's colour + 1 to the selection's colour (`surface_tint`'s last
two arguments), which swaps the selection's colours. A field of one line
measures from its first character shown (asterisks from their start, the
selection's width too); one of several draws the selection's line, or its
first line from its start to the rectangle's edge less the padding, the
lines between at the padding the rectangle's width less twice it, and its
last line from the padding to its end.

For a selection on one line of a field of several, the original reads the
caret's top from a local it sets only where the caret's line is shown: the
line under the mouse wheel's scroll (0x006259e0) can leave the caret's line
above or below those shown. That local holds what earlier calls left on
the stack, so the rewrite takes the caret's line's top as where the caret
would be drawn (its line's index from the first shown times the line
height, less half the descent); the tint's rectangle is then off the
surface, where jgl clips it. The paint clears the change flag last.

#### The edit field's input

Whether the caret fits a field of one line (0x00625aa0) compares the width
of the text from its first character shown to the caret (of the asterisks
from their start) with the jgl surface's width less twice the padding.

The hit test (0x00625bc0, x, y, lines, count) keeps the point inside the
jgl surface (x in its argument's slot). A field of one line left of its
padding shows one character more on the left where it can and gives its
first character shown; past its padding it gives the first character whose
text up to it is at least as wide as the point, one less where that is
before the caret (as in the original), 0 for an empty text. A field of
several lines wraps its text where it is given no lines (into its own
local, its count to its argument's slot), takes the line under the point
from the first shown, -1 past the last, and the same along that line, the
line's start left of the padding.

The mouse's press (slot 0x78) takes the input where nothing holds it
(`window_state` 0x68, clearing 0x6c), puts the caret under the point (where
there is an offset there) and the selection's start with it unless Shift
is held (GetAsyncKeyState); the release (slot 0x7c) lets the input go
(telling the field, its slot 0x10) and puts the caret under the point; a
move while it holds the input (slot 0x6c) puts the caret under the point
and scrolls a line up above the field (where it is not at its first) or a
line down below it, where its scroll bar is shown. Each redraws the field.
Taking the focus (slot 0xf0, 0x00625890) starts the blink's timer; losing it
stops the timer and hides the caret. Tab (slot 0x12c, 0x00625ed0) moves
the focus on in its parent, but for a field of the tab-out flag on its
parent's last control, which puts its parent's list back at its first and
moves the focus on from its parent.

The keys (slot 0x90, 0x006250f0, the virtual key with Shift's 0x10000 and
Ctrl's 0x20000) leave Tab, the numeric keypad and its operators to the
window (0), keep the modifiers, and take:

- Backspace and Delete, without modifiers (a beep with them, and at the
  text's start or end): the selection, or the character before or at the
  caret. Delete does not set the change flag.
- Home: the caret and the first character shown to 0 (no change flag).
- End: the caret to the end; a field of one line shows from as far back as
  the text from there fits its jgl surface less twice the padding, one of
  several from the bar's maximum.
- Left and Right, a word at a time with Ctrl (to the last space before
  the caret; past the next space or to the end). Right past the text's end
  adds a space, or beeps where the text is at its limit, leaving the caret
  moved and the field not redrawn. A field of one line scrolls to keep the
  caret shown.
- Up and Down, in a field of several lines (0 in one of one line): the
  wrap, the caret's point, a line above or below, and the hit test there,
  given the wrap's lines; nothing above the field's top.

Shift keeps the selection's start; without it the selection follows the
caret. The characters (slot 0x8c, 0x00624b50, the character as the routing
gives it, signed, and the last key): in a field of one line, Ctrl+C copies
the selection to the clipboard (OpenClipboard, EmptyClipboard, a block of
GlobalAlloc of its length and a byte, strncpy of its characters without a
NUL, SetClipboardData as CF_TEXT, CloseClipboard), Ctrl+X does the same and
then deletes it where SetClipboardData took the block, and Ctrl+V reads
the clipboard's text (GetClipboardData, GlobalLock) into the place of the
selection, or at the caret below the limit (a beep at it), with strncat up
to the limit and then what followed, the caret and the selection after the
paste; the field is redrawn where its change flag is set. Ctrl with another
key types as without it. A key without a character (0) types the numeric
keypad's digits and operators (but VK_SEPARATOR); control characters are
left to the window. A character replaces the selection, or goes in at the
caret below 255 characters (a beep at 255) and below the limit with no
selection (a beep at it), and a field of one line scrolls until the caret
fits. These use the platform's clipboard and keyboard through the
original's imports (`hle/src/user32.cpp`).

## The text field group

The group (constructor 0x0061f460) is the popup's script's choice of kind
4: up to ten labelled edit fields, its fields at +4, their labels (blocks
of the heap) at +0x2c and their limits at +0x54 (10 from the
constructor). 0x0061fb80 gives a field's text (0 for a field not yet
made); 0x0061fba0 sets every limit; 0x0061fbc0 copies a label into a new
block (4 where none is had), or, given none, empties the old one.

## The radio list's and the check box's drawing

The radio list's measure (0x0061c9b0) and the check box's (0x0061e390)
answer 7 for no rows. Where the part has no text indent, the widest of the
three pictures is its indent, and a row's height is the part's own
(+0x4c) or, for -1, the tallest picture's (0 without pictures). The radio
list splits its rows into columns of at most the part's most (+0x54):
fewer than the rows, it takes rows / most + 1 columns and rows / columns
rows a column, one more where they do not cover the rows; the check box
keeps all its rows in one column and the part's column count. The check
box's measure first gives the surface the part's styles and fonts (the
radio list's draw of a row does). The widest text's width, the gap and
the indent make a column's width, a row's height is at least the surface's
baseline height, and the list's width is the part's own where its look
(+0x24, bit 2) keeps it, else that of its columns or of the part's width
and margins, whichever is more, less a gap; its height is the part's own
where the look's bit 1 keeps it, its rows then those that fit, else the
column's rows' heights. The radio list's measure also gives each row its
lines (its item's word at +8): its text's width over a column's, which is
100000 unless the look keeps the width. Nothing else sets those lines:
the check box's add and the list box's stage 0 for them, so a check box's
rows are never of one line and draw as wrapped text, and none pushes the
rows below it down.

A row's draw (0x0061ccf0, 0x0061e6e0) finds its place from the rows above
it (seeking from the last, as the original's inlined seek does, which adds
the extra height of every row of more than one line before it, in any
column), asks the parent's slot 0x2c (form, the row's id, 2 for the
chosen or checked one, 1 for the one under the mouse, else 0, and the
rectangle) whether it draws the row itself, and otherwise copies the
parent's surface under it and draws its picture in the middle of its
height: the radio list's chosen, hovered (its colour at +0x18) or other
one, the chosen also setting its colour at +0x1c; the check box's hovered,
checked or other one. The text follows the indent, one line at the left or
wrapped, what follows a '|' at the right, the '|' cut for the while; the
check box's starts lower by its font's descent. A chosen radio row with a
focus colour (+0xbc) gets a dotted frame two pixels wider at the left.
Nothing clips: a row above the first (-1, the chosen row of a list
without one, which the Right arrow leaves) is drawn above the list.

The radio list's form's paint (slot 0x58, 0x0061d890) copies the
parent's surface under the list unless the parent's slot 0x28 draws its
background, draws each row and blits the form. A press (slot 0x78,
0x0061d440) finds the row under the mouse by walking the rows' heights
from the top, the column by its x; below the last it does nothing. A new
row is chosen, drawn so and given to the callback of the row (+0x10);
pressing the chosen row calls the callback of the choice (+0x14) with its
id. Either way the parent's slot 0xd4 gets -1 where the look's bit 4
asks. The mouse's moves (slot 0x6c, 0x0061d9e0) hover the row, play the
list's sound (+0x20) for a new one and tell the form's event hook 14; over
the chosen row they clear the hover. The keys (slot 0x90, 0x0061d660):
Up and the keypad's 8 a row up, Down and 2 a row down, within the rows;
Left and 4 add a column's rows, Right and 6 take them away, each undone
where it leaves the rows, then the hovered, old and new rows are drawn and
the form blitted, 1; other keys 0.

A radio list's pictures are `radio_list_defaults`' three static sprites
(0x00cc36ac), which only the engine's start would cut (0x0061dbf0, at
0x006203ec behind its flags' bit 0x20, which its one caller's 0x9a87
lacks): they keep their constructor's size of 0, so its text indent is 0
and its rows are the surface's baseline height. Its margin, gap (6), text
indent and row height of its own are the list part's defaults, which no
code changes for its parts (the popups' choices', the domestic advisor's
and 0x005cf5b1's); of the popups' shared part only the width, height,
columns (`col`) and most rows (18, or 10 at 0x0041b8fe) are written. So a
column's width over the text's never comes to 0 in the measure's division,
and a chosen row's dotted frame is always wider than a pixel.

The tests' lists (`engine_choice_draw.py`) have the surfaces of the
drawing world. A list's own surface has the list's size but one row of
pixels that every row shares (pitch 0), as the data region cannot hold a
list's pixels: the dotted frame's lines land in it.

## The list box's paint and input

The list box's paint (0x006182b0), mouse (0x00618cb0 moves, 0x00616b30
presses) and keys (0x00616fc0) see `this` as the form. Its rows are drawn
by its own vtable's slot 0 (0x00617540) with the row, after the row's
place among those shown is written to `list_box_shown_row`
(0x00cadfbc).

The paint counts the rows that fit from the first shown (a box of one
column; their lines, the items' tags, up to a column's rows), then draws
the background: the box's hook (+0x54, cdecl with the form and three
zeros) or the parent's slot 0x28 may draw it instead; else the frame's
nine sprites (+0x48) over the jgl surface's area, or the parent's surface
copied under a window with the flag 0x80000, or the part's colour
(+0x70, form_clear). The frame (+0xb0, +0xb4) is drawn as many times
as the part's +0xb8, a pixel further in each time. Then each column's
rows from the first shown, until a column's lines are drawn; reaching the
rows' end moves on to the next column, which draws the rows past the end.

The mouse finds its row below the part's top margin (+0x3c): in a box of
columns by the column and row sizes, else by the shown rows' lines. A
move hovers the row (selecting it where the box's look, +8 bit 0, asks),
draws the old and new hovered rows and plays the box's sound (+0x44); over
the selected row it clears the hover. A press selects the row; in a box of
marks (+0xc), pressing a row other than the selected one clears every mark
unless Ctrl is held, then with Shift sets those from the selected row to
it, else turns its own over. The parent's slot 0xd4 gets -1 where the
part's look asks.

The keys: Up and the keypad's 8 a row up, scrolling to it in a box of one
column, and back by the rows shown in a box of columns (the original's
jump into the Left key's code keeps the rows shown where that has a
column's rows); Down and 2 a row down, scrolling by a row or the rows
shown; Left and 4, Right and 6, a column's rows in a box of columns (0 in
one of one column). The box then shows the selected row, sets its scroll
bars, tells its callback (+0x58), the parent (0x104) and the parent's
holder, and draws itself anew: all of it where it scrolled, else the old
and new selected rows. Other keys (but the keypad's, 0x60 to 0x6f, except
the separator) select the next row from the selected one whose text
starts with MapVirtualKeyA's character for them, in either case; the
character is written to the argument's slot.

A press is the box's only over its window, so the row it finds is never
negative. The tests' boxes (`engine_choice_draw.py`, `list_box_complete`)
share the radio list's surfaces.

It derives virtually from the form and the list part (`civ3/ui/text_field_group.cpp`):
its vbptr at 0 (vbtable 0x00671f80: the form at 0x8c, the list part at
0x604), its form's vtables 0x00671e10 and 0x00671dfc and its list part's
0x00671df0, each base with its vtordisp before it. The constructor
(0x0061f460, with whether it is the most derived class; the popup's
choices construct it with 0) writes the vtables and vtordisps, empties its
fields and labels, sets the limits to 10 and its +0x84 from 0x00cc37b8.
The reset (0x0061f5b0) deletes each field (slot 0 with 1, its limit 10
again) and frees each label, then resets the list part; the form's
destructor (0x0061f540) writes the vtables again and resets it.

The add (`text_field_init`, 0x0061faa0; a name, a label, a limit) returns
1 where it has ten rows; else it copies the label into a new block for the
row's index (the old one freed, 4 where the copy's block is not had; none
keeps the old), adds a row of the name (the list's own add, its id the
index; 4 where it fails) and keeps the limit. The layout (0x0061fc60), 7
without rows, gives its surface the list part's three styles and its
fonts, its column count the rows', at most the part's +0x54, and walks the
rows (the cursor first on the last, by the list's inlined seek): the
widest name at +0x7c, the widest label plus the part's gap (+0x44) on each
side, 10 at least, at +0x80. A cell is the part's +0x38, both gaps (+0x44,
+0x48) twice and the two widest across (+0x68), and a line and +0x48 down
(+0x6c). With the part's flag 2 and a width (+0x30), that width is its
size and the cells across are the width over a cell's; otherwise its width
is at least the cells' (+0x50 of them, the part's reset's 1) and a cell the
width over them. Down alike with flag 1 and +0x34. The making (0x0061f610,
`this` the list part; parent, x, y, flags; 3 without a parent) lays it out,
makes its window of its size (with 0x100000 unless the parent has 0x1000),
styles its surface, then makes a field in each cell, the cells of a column
down and the columns across, right of the widest name: each old field
deleted, an edit field of the heap (4 where none is had) made in the cell
(the window's error returned), its text styled, its limit and the label's
text set, its colours from the part's (+0x70, +0xb0 to +0xb8, +0x44), its
caret at its text's end, drawn (slot 0x124) and opened. Its index into
the ten fields is not bounded: the cells are the rows at most. The paint
(0x0061ff50, its form's; nothing without a parent) makes the parent
`engine_dispatch_window`, copies the parent's surface under the window
(`surface_copy_area` at the part's +0x28, +0x2c) and draws each cell's
name left in it, before its field.

## The list box's measure and row

The measure (0x00616160, `list_box_draw`; the attach, the refresh and
the popup's choices of kind 2 call it) answers 7 for a box of no rows,
which makes the attach give the box the part's own size; else 0, so the
attach's path for another error is never taken. It sets the surface's
three text styles and fonts from the part's, then a column's rows (the
rows, at most the part's +0x54) and a column's width: the widest text
(the part's width where every text is empty), the gap, the indent
(+0x38), twice the box's +0x40 (its chosen row's frame) and 2. A row's
height is the part's +0x4c, or the surface's line height and the gap
where that is -1. Then the window's width and the columns (the part's
+0x50): the part's width where its look keeps it (a column's width then
the window's less its margins, or less the gap in a box of columns);
else, in one column, the wider of the part's width and the column's with
its margins, and in several, a column's width from the window's width
the box had before (not the widest text's), the window as wide as they
need or the part's width. Where the look keeps the height, the window
has the part's height and a column takes the rows that fit below the top
margin (+0x3c) and above the part's +0x40; where those do not show all
the box's lines and the window lacks the flag 0x40, the scroll bar's
room (`scroll_bar_width`) comes off the height of a box of columns (its
rows fitted again) or the width of one of one column. Else the window is
as high as a column's rows. A row's height then loses the gap; where
every row fits, a column's width is the window's less its margins (over
the columns, less the gap, where the look keeps the width). The rows
shown are the columns' rows; where the lines are more, the scroll bar's
room is added outside the window (but under the flag 0x40) and the
layout (+0x14) gets 1 (columns) or 2 (one column, whose column also
loses a share of the bar's width where the look keeps the width). Last,
each row of more than a line is wrapped to a column's width less the
indent and takes the surface's lines, and an odd window width loses a
pixel.

The row's draw (0x00617540, `list_box_draw_row`, the box's own vtable's
slot 0) takes a row and `list_box_shown_row`. A negative row, or one past
the last, draws nothing. Its rectangle starts at the margin and the top
margin, a column's width less a margin wide and a row high; in a box of
one column (the part's +0x50, not its columns) it is pushed down by the
lines of the rows shown above it and is its own lines high, in a box of
columns it is placed by its column and its place in it. The row is
chosen where it is marked (a box of marks, +0xc) or else selected. The
surface clips to the rectangle; the box's hook (+0x54, cdecl with the
form, the row's id, the row shown and the rectangle) may draw the
background. The styles are set twice from the part's, or, for a chosen
row, with the box's text colour (+0x18), or the part's background where
that is -1. Unless the hook drew, the parent's slot 0x2c (with the form,
the id, 2 for a chosen row, 1 for the hovered one, else 0, and the
rectangle) may draw it; else the frame's sprites, the parent's surface
(the window flag 0x80000) or form_clear with the background draw it, then the part's frame lines around the
jgl surface's rectangle (only where the parent did not draw, also without
a parent). The box's +0x50 (cdecl with the form, the id, the row, the
rectangle and the text) may draw the whole row and end it. A chosen row
of a focused window (window_is_focused) where no one drew the background
is filled with the box's +0x1c (none for -1), tinted by its +0x20 percent
through the jgl surface's slot 0x48 where that is above 0, and the hover
is cleared. The box's +0x4c (cdecl with the form, the id, the row shown,
the rectangle's left, top and height; `list_box_drawing` holds the box
meanwhile) draws on it; then the text, inside the chosen frame and after
the indent: wrapped where it takes more than a line, else on one line,
and what follows a '|' at the right. A chosen row whose background no one
else drew gets the box's +0x40 frame lines in its +0x38 and +0x3c colours.

The tests' boxes (`engine_list_box_draw.py`) have the drawing world's
fonts; ui.py's list boxes, which the attach and the refresh are given,
have heights of a few rows at least, since the attach divides by the rows
that fit a fixed height, and the part's reset's look, columns and styles.
