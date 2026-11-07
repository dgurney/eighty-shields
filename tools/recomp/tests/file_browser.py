"""The file browser, for the overrides suite's states (gen_overrides.py;
civ3/ui/file_browser.cpp, docs/re/interface.md, "The file browser").

The original keeps the folder it shows in the process's current directory;
the hand-written browser keeps it in its `folder` (FOLDER). The stubs model
the current directory where the hand-written browser keeps it: CWD_PTR
(files.py) points at the browser's folder, which GetCurrentDirectoryA
copies out and SetCurrentDirectoryA resolves a path against and sets, where
it is at most FOLDER_MAX bytes (gen_overrides.py); and the tester's
definitions of the platform's file functions take a path in that folder by
its name in it (tests/platform/file.cpp), as the stubs take the original's
names, which are relative to it. So the original's moves and the
hand-written browser's leave the same folder in the same place, and their
searches find the same files: the hand-written browser's search of
"<folder>\\*" is the original's of ".\\*". The file system has no folders of
its own: every folder is there, with the world's files in it; the names
here have no '\\' at their start and no drive, which the two would look up
apart (a relative one is the same), nor dots or spaces at their ends,
which the stub's resolution keeps.

Kinds (README.md, "overrides"):

- file-browser: the browser (ecx) as it is while open, its folder one of
  FOLDERS (short enough for a name in it to fit a path, as the game's are):
  random bytes but its flags (with and without files_only), the folder it
  was opened in (the game's), its file and extensions (none to four,
  with their dots and cases), its state (saving or loading), its window
  (WINDOW_SLOTS are callbacks, and its list of controls holds the text
  field, the list box's form and another, its cursor on any), its text
  field (its redraw a callback, its buffer one of TEXTS and its length)
  and its list box (list-box's, its rows the folders' and files' of the
  world's names, ".." among them now and then, with their ids, its form's
  open a callback, a row at least, and its surface's jgl surface none or one whose lock and
  unlock are callbacks); the world's files renamed NAMES, some of them
  folders, and "." and ".." among them now and then; focus_lost the text
  field now and then.
- file-browser-open: the same as the Save and Load screens open it: its
  folder the game's (the current directory as the game leaves it), its
  start folder one of START_FOLDERS, and none of its window in an edge
  state.
- file-browser-closed: the browser as the file window opens it
  (0x004a034c): file-browser-open's, closed since (no window or LISTBOX,
  no file or extensions, its start folder one of START_FOLDERS), its text
  field's vtable with its slot 4 too.
- browser-parent: the file window's form it opens in, file-browser's
  window.
- browser-folder: what the list moves to: one of MOVES (among them
  folders of FOLDER_MAX bytes and one more).
- file-browser-new: the browser as its constructor leaves it (no file,
  extensions, window or LISTBOX, "." to start in), as the Save and Load
  screens make it before they set its file and extension.
- browser-path: what the screens set its file from (temp_str, 0x005925c4,
  or a name of their own, 0x00592ffc): a name alone, with a folder, a drive
  or the root, up to 0x103 bytes, and one too long. None of 0x104: the
  original's copy's NUL would land on its return address.
- browser-start-folder: what set_file passes the start folder's setter: the
  path's folder (a drive's with its '\\'), or none where it has none.
- browser-extension: the screens' only extension, "." and the save files'
  (save_extension, which no code writes).
- browser-entry: the name of a folder's entry, as the list tests it.
"""

from __future__ import annotations

import random
import struct

from . import files, ui
from .harness import Sparse
from .ini_file import GAME_FOLDER

M32 = 0xFFFFFFFF

SIZE = 0x34BC
FLAGS, FOLDER, OPENED_IN, PATH, NAME, FILE, EXTENSION_COUNT, EXTENSIONS, START_FOLDER, STATE, WINDOW = \
    0x004, 0x034, 0x138, 0x23C, 0x340, 0x444, 0x548, 0x54C, 0x565, 0x66C, 0x670
FIELD, LIST_BOX = 0x143C, 0x2DE0
PATH_SIZE = 0x104
SAVING, LOADING = 100, 200
FILES_ONLY = 4
# The longest folder the browser moves to (civ3/ui/file_browser.cpp's).
FOLDER_MAX = 0x102
# The text field's buffer, at 0x1934, and its length, at 0x193c.
FIELD_TEXT, FIELD_LENGTH = 0x1934, 0x193C
# The list box's form, and its surface's jgl surface.
BOX_FORM_JGL = LIST_BOX + ui.LIST_BOX_FORM + 0x274 + 4

# The folders the browser shows, each as Windows names it (absolute, without
# "." or ".."), which SetCurrentDirectoryA's resolution of it gives again.
FOLDERS = [GAME_FOLDER, GAME_FOLDER + b"\\Saves", b"C:\\", GAME_FOLDER + b"\\Saves\\Auto", b"C:\\" + b"d" * 0xE0]
START_FOLDERS = [b".", b"Saves", b"Saves\\Auto", GAME_FOLDER + b"\\Saves", b"..", b"\\Civ3", b"C:\\",
                 b"x" * (FOLDER_MAX - len(GAME_FOLDER))]
MOVES = [b".", b"..", b"Saves", b"Auto", b"Saves\\Auto", b"..\\..", GAME_FOLDER + b"\\Saves", b"\\Civ3", b"C:\\",
         b"f" * 0xF0, b"bench.SAV", b"Other", b"C:\\" + b"g" * (FOLDER_MAX - 3), b"C:\\" + b"h" * (FOLDER_MAX - 2)]
# The world's names: files of the extensions and others, and folders.
NAMES = [(b"bench.SAV", 0), (b"a.sav", 0), (b"Other.SAV", 0), (b"x.txt", 0), (b"noext", 0), (b"q;r.SAV", 0),
         (b"Auto", 1), (b"Saves", 1), (b"Other", 1), (b"d.SAV", 1)]
TEXTS = [b"", b"bench.SAV", b"bench", b"Auto", b"..", b"  a.sav ", b"zzz", b"x.txt", b"ab:c", b"Saves\\Auto",
         b"Other\\a.sav", b"noext", b"q;r", b"Other", b"d"]
FILES = [b"", b"bench", b"bench.SAV", b"a.SAV", b"x.txt", b".SAV", b"noext", b"zzz"]
EXTENSIONS_SEEN = [b".SAV", b".sav", b".txt", b".BIQ"]
WINDOW_SLOTS = {0x8: "thiscall0", 0x100: "thiscall2", 0x104: "thiscall1", 0x110: "window_run", 0x114: "thiscall0",
                0x130: "thiscall1"}

PATHS = [b"", b"Mine.SAV", b"Saves\\Mine.SAV", b"C:\\Civ3\\Conquests\\Saves\\Auto\\Conquests Autosave 4000 BC.SAV",
         b"C:\\x.SAV", b"\\Saves\\a.SAV", b"C:\\" + b"p" * 0xFA + b"\\q.SAV", b"r" * 0x103, b"C:\\" + b"s" * 0x102]
START_FOLDERS_GIVEN = [None, b"C:\\", b"Saves", b"C:\\Civ3\\Conquests\\Saves\\Auto\\", b"", b"C:\\" + b"t" * 0x100 + b"\\"]
ENTRIES = [b"bench.SAV", b"a.sav", b"x.txt", b"noext", b".SAV", b"a.b.SAV", b"Other.SaV", b"x.SAVE"]

KINDS = {"file-browser": 4, "file-browser-open": 4, "browser-folder": len(MOVES), "file-browser-new": 2,
         "browser-path": len(PATHS), "browser-start-folder": len(START_FOLDERS_GIVEN), "browser-extension": 1,
         "browser-entry": len(ENTRIES), "file-browser-closed": 4, "browser-parent": 1}
ORDER = list(KINDS)
WORLD = {"file-browser", "file-browser-open", "file-browser-closed"}
GUESTS = {"file-browser": (("thiscall0", None), ("thiscall1", None), ("thiscall2", None), ("thiscall3", None),
                           ("cdecl1", None), ("surface_lock_bits", None), ("window_run", None)),
          "file-browser-open": (("thiscall0", None), ("thiscall1", None), ("thiscall2", None), ("thiscall3", None),
                                ("cdecl1", None), ("surface_lock_bits", None), ("window_run", None))}
GUESTS["file-browser-closed"] = GUESTS["browser-parent"] = GUESTS["file-browser-open"]


def d(v: int) -> bytes:
    return struct.pack("<I", v & M32)


def text(b: Sparse, at: int, s: bytes):
    b[at:at + len(s) + 1] = s + b"\0"


def name_world(rng: random.Random, st, w: files.World) -> list[tuple[bytes, int]]:
    """The world's files renamed NAMES, and "." and ".." now and then, as a
    folder's listing finds them; its entries, as (name, id): 0 for a folder,
    1 for a file."""
    names = list(NAMES)
    if rng.random() < 0.7:
        names += [(b".", 1), (b"..", 1)]
    picked = rng.sample(names, min(files.NFILES, len(names)))
    entries = []
    for i, (name, folder) in enumerate(picked):
        rec = w.fs + i * files.FILE_SIZE
        st.write(rec + files.F_NAME, name.ljust(files.NAME_MAX, b"\0"))
        _, attr, size = w.files[i]
        if folder:
            attr = files.ATTR_DIRECTORY
        elif not attr or attr & files.ATTR_DIRECTORY:
            attr = files.ATTR_NORMAL
        st.write(rec + files.F_ATTR, d(attr))
        w.files[i] = (name, attr, size)
        entries.append((name, 0 if folder else 1))
    return entries


def window(rng: random.Random, lay, st, guests: dict[str, int], controls: list[int]) -> int:
    """The form the browser is drawn in: its slots callbacks, the list box's
    parent's fields, and its list of controls with its cursor on any."""
    a = lay.place(0x274, 0)
    obj = Sparse(0x274)
    obj[0:4] = d(ui.vtable_of(lay, st, WINDOW_SLOTS, guests))

    def holder() -> int:
        h = lay.place(4, 0)
        st.write(h, d(ui.vtable_of(lay, st, {0x1C: "thiscall0"}, guests)))
        return h
    obj[0x94:0x98] = d(ui.maybe(rng, 0.5, holder))
    obj[0x9C:0xA0] = d(rng.choice((0, 0x1000, rng.getrandbits(32))))
    n = len(controls)
    nodes = [lay.place(0x10, 0) for _ in range(n)]
    for k, node in enumerate(nodes):
        st.write(node, d(rng.getrandbits(32)) + d(controls[k]) + d(rng.getrandbits(32)) + d(nodes[(k + 1) % n]))
    k = rng.randrange(n)
    obj[0x134:0x148] = d(rng.getrandbits(32)) + d(nodes[0]) + d(nodes[k]) + d(n) + d(k)
    st.write(a, obj)
    return a


def browser(rng: random.Random, lay, st, w: files.World | None, edge: int | None, places: dict[str, int],
            guests: dict[str, int], opening: bool) -> int:
    a = lay.place(SIZE, 0)
    entries = name_world(rng, st, w) if w is not None else []
    b = Sparse(SIZE)
    b[FLAGS:FLAGS + 4] = d(rng.choice((0, 0, 1, FILES_ONLY, FILES_ONLY | 1)))
    text(b, FOLDER, GAME_FOLDER if opening else
         FOLDERS[edge % len(FOLDERS)] if edge is not None else rng.choice(FOLDERS))
    text(b, OPENED_IN, GAME_FOLDER)
    text(b, FILE, rng.choice(FILES))
    count = rng.randrange(5)
    b[EXTENSION_COUNT:EXTENSION_COUNT + 4] = d(count)
    for k in range(5):
        text(b, EXTENSIONS + 5 * k, rng.choice(EXTENSIONS_SEEN) if k < count or rng.random() < 0.5 else b"")
    text(b, START_FOLDER, rng.choice(START_FOLDERS))
    b[STATE:STATE + 4] = d(rng.choice((SAVING, LOADING)))
    # Its invisible LISTBOX: open makes one (a handle) unless that fails.
    b[0x34B8:0x34BC] = d(rng.choice((0, 0x00010010)))
    # Its OK and Cancel buttons' vtables, whose reset its close calls.
    for button in (0x694, 0xD68):
        b[button:button + 4] = d(ui.vtable_of(lay, st, {0x170: "thiscall0"}, guests))
    # The text field: its redraw, its buffer of a name and its length, and
    # its caret's timer (+0x1974), stopped, where the test names its vtable.
    b[FIELD:FIELD + 4] = d(ui.vtable_of(lay, st, {0x124: "thiscall0"}, guests))
    if "timer_vtable" in places:
        timer = struct.pack("<12I", places["timer_vtable"], 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 0)
        b[FIELD + 0x1974:FIELD + 0x1974 + len(timer)] = timer
    # The buffer is a heap block (text_field_init's), after a header whose
    # last byte is no blank, which the trim of an empty name reads.
    buffer = lay.place(4 + PATH_SIZE, 0) + 4
    st.write(buffer - 4, bytes(4) + rng.choice(TEXTS) + b"\0")
    b[FIELD + FIELD_TEXT:FIELD + FIELD_TEXT + 4] = d(buffer)
    b[FIELD + FIELD_LENGTH:FIELD + FIELD_LENGTH + 4] = d(rng.choice((PATH_SIZE - 1, PATH_SIZE - 1, 4, 0x10)))
    # The list box, its rows the folder's: its folders, ".." now and then,
    # and its files.
    rows = [(i, name) for name, i in entries if name not in (b".", b"..")]
    if any(n == b".." for n, _ in entries):
        rows.insert(0, (2, b".."))
    rng.shuffle(rows)
    rows = rows[:rng.randrange(1, len(rows) + 1)] if rows else [(1, b"bench.SAV")]
    box = ui.list_box_bytes(rng, lay, st, edge, places, guests,
                            [(i, name, rng.randrange(1, 3)) for i, name in rows], {0x4: "thiscall1"})
    for off, run in box.runs():
        b[LIST_BOX + off:LIST_BOX + off + len(run)] = run
    # Its text colours, which list_box_attach (0x00616720) hands the surface
    # when the browser opens: the base's constructor (0x0060bda0) copies the
    # twelve of +0x80..+0xac from list_color_defaults (0x007300a8), in order.
    for k, v in enumerate((0, -1, -1, -1, -1, -1, 1, 1, 1, 1, 1, 1)):
        at = LIST_BOX + ui.LIST_BOX_BASE + 0x80 + 4 * k
        b[at:at + 4] = d(v)

    def jgl() -> int:
        j = lay.place(4, 0)
        st.write(j, d(ui.vtable_of(lay, st, {0x10: "surface_lock_bits", 0x24: "thiscall1"}, guests)))
        return j
    b[BOX_FORM_JGL:BOX_FORM_JGL + 4] = d(ui.maybe(rng, 0.5, jgl))
    b[WINDOW:WINDOW + 4] = d(0 if opening and edge == 0 else
                             window(rng, lay, st, guests, [a + FIELD, a + LIST_BOX + ui.LIST_BOX_FORM,
                                                           ui.control(rng, lay, st, guests)]))
    st.write(a, b)
    # The original's current directory, which the stubs keep where the
    # browser keeps its folder.
    st.write(files.CWD_PTR, d(a + FOLDER) + d(files.CWD_MAGIC))
    st.write(places["focus_lost"], d(a + FIELD if rng.random() < 0.4 else rng.choice((0, rng.getrandbits(32)))))
    return a


def string(rng: random.Random, lay, st, s: bytes | None) -> int:
    if s is None:
        return 0
    a = lay.place(len(s) + 1, rng.randrange(4))
    st.write(a, s + b"\0")
    return a


def new_browser(rng: random.Random, lay, st, edge: int | None) -> int:
    """The browser as its constructor (0x00628c20) leaves it; its flags and
    state, which it does not set, random."""
    b = Sparse(SIZE)
    for at in (PATH, NAME, FILE):
        b[at] = 0
    b[EXTENSION_COUNT:EXTENSION_COUNT + 4] = d(0)
    text(b, START_FOLDER, b".")
    b[WINDOW:WINDOW + 4] = d(0)
    b[0x34B8:0x34BC] = d(0)
    if (edge if edge is not None else rng.randrange(2)):
        # Set up once before, closed (0x00628cf0) since: its start folder
        # the one it closed in.
        text(b, START_FOLDER, rng.choice(START_FOLDERS))
    a = lay.place(SIZE, 0)
    st.write(a, b)
    return a


def value(rng: random.Random, lay, st, w: files.World | None, base: str, edge: int | None, places: dict[str, int],
          guests: dict[str, int]):
    """A value of one of KINDS."""
    def pick(choices):
        return choices[edge] if edge is not None else rng.choice(choices)
    if base == "file-browser-new":
        return new_browser(rng, lay, st, edge)
    if base == "browser-path":
        return string(rng, lay, st, pick(PATHS))
    if base == "browser-start-folder":
        folder = pick(START_FOLDERS_GIVEN)
        if folder is None:
            from . import ranges
            ranges.reached(st, "s0", "0x006297b9 passes its caller's folder, none where it gives none "
                           "(test ebp,ebp at 0x00629799)")
        return string(rng, lay, st, folder)
    if base == "browser-extension":
        return string(rng, lay, st, b".SAV")
    if base == "browser-entry":
        return string(rng, lay, st, pick(ENTRIES))
    if base in ("file-browser", "file-browser-open"):
        return browser(rng, lay, st, w, edge, places, guests, base == "file-browser-open")
    if base == "file-browser-closed":
        a = browser(rng, lay, st, w, edge, places, guests, True)
        b = Sparse(SIZE)
        for at in (PATH, NAME, FILE):
            b[at] = 0
        b[EXTENSION_COUNT:EXTENSION_COUNT + 4] = d(0)
        text(b, START_FOLDER, rng.choice(START_FOLDERS))
        b[WINDOW:WINDOW + 4] = d(0)
        b[0x34B8:0x34BC] = d(0)
        b[FIELD:FIELD + 4] = d(ui.vtable_of(lay, st, {0x4: "thiscall1", 0x124: "thiscall0"}, guests))
        st.write(a, b)
        return a
    if base == "browser-parent":
        return window(rng, lay, st, guests, [ui.control(rng, lay, st, guests)])
    if base == "browser-folder":
        # Never none: the callers pass the start folder, a constant, a
        # buffer of their own, or a name that the click read a byte of.
        e = edge if edge is not None else rng.randrange(len(MOVES))
        a = lay.place(len(MOVES[e]) + 1, 0)
        st.write(a, MOVES[e] + b"\0")
        return a
    raise RuntimeError(base)
