"""The engine's Windows file box, for the overrides suite's states
(gen_overrides.py): the dialog's object, and the answer that the tester's
stubs of GetSaveFileNameA and GetOpenFileNameA give, which its definition of
the platform's dialog (tests/platform/dialog.cpp) gives too
(civ3/engine/file_dialog.cpp, docs/re/exe-os.md, 3.6).

Kinds (README.md, "overrides"):

- file-dialog: the object, its file and name to start at empty or set, its
  filter (its end at the empty string after it), extension and folder, and
  the answer: none (cancelled), a path, or a name without a folder.
- file-dialog-new: the object as its constructor leaves it, its name to
  start at and extension set or not, as the Save and Load screens set them
  before they add their one filter (0x00592652, 0x00592f9a).
- dialog-title: the name to start at that the screens give (0x005925b3,
  0x00592f5c): none of the code bounds its length, so also one of the
  longest the field takes and one more.
- dialog-extension: the save files' extension, the only one given
  (save_extension, which no code writes: 0x00592f6e, 0x005925d6).
- dialog-description: a filter's description, the label the screens look up
  (text_buffer_check_ptr), labels.txt's or a mod's, up to the longest that
  leaves the end pointer whole, and one too long.
- dialog-patterns: a filter's patterns, the screens' "*." and the extension.
- search-folder: what the Load screen sets the search folder to (0x005932aa,
  the scenario's folder at 0x00a94b20): a path with a drive, from the root,
  relative, or one that runs past the folder's 0x100 bytes.
"""

from __future__ import annotations

import random

from .harness import DATA, Sparse

# Where the stubs and the platform's definition find the answer: a pointer
# to its path, or 0 for a dialog cancelled.
DIALOG_ANSWER = DATA + 0x88
FILE, TITLE, FILTER, EXTENSION, FOLDER, SIZE = 0x004, 0x108, 0x310, 0x418, 0x41c, 0x520
ANSWERS = [None, b"C:\\Civ3\\Conquests\\Saves\\Mine.SAV", b"Z:\\home\\p\\Caf\xe9.SAV", b"x.SAV",
           b"Z:\\" + b"d" * 250 + b".SAV"]
TITLES = [b"", b"Latest.SAV", b"C:\\Civ3\\Conquests\\Saves\\Auto\\Conquests Autosave 4000 BC.SAV"]

# The longest that fits with "*.SAV" before the end pointer at +0x414, and
# one the filter has no room for. Of 0xfd to 0xff bytes, the pair's last
# NULs land on that pointer, which the setter then follows to memory nothing
# wrote: no state of those.
DESCRIPTIONS = [b"Civilization III Saved Games", b"", b"S" * 0xFC, b"L" * 0x100]
TITLES_GIVEN = [b"", b"Latest", b"Conquests Autosave 4000 BC", b"n" * 0x104, b"n" * 0x105]
SEARCH_FOLDERS = [b"C:\\Civ3\\Conquests\\Scenarios\\", b"\\Civ3\\Conquests\\Saves\\", b"Scenarios\\Mine\\",
                  b"", b"C:\\" + b"f" * 0x110 + b"\\"]
FILTER_END = 0x414

KINDS = {"file-dialog": len(ANSWERS), "file-dialog-new": 2, "dialog-title": len(TITLES_GIVEN),
         "dialog-extension": 1, "dialog-description": len(DESCRIPTIONS), "dialog-patterns": 1,
         "search-folder": len(SEARCH_FOLDERS)}


def string(rng: random.Random, lay, st, s: bytes) -> int:
    a = lay.place(len(s) + 1, rng.randrange(4))
    st.write(a, s + b"\0")
    return a


def value(rng: random.Random, lay, st, edge: int | None, base: str = "file-dialog") -> int:
    def pick(choices):
        return choices[edge] if edge is not None else rng.choice(choices)
    if base == "dialog-title":
        return string(rng, lay, st, pick(TITLES_GIVEN))
    if base == "dialog-extension":
        return string(rng, lay, st, b"SAV")
    if base == "dialog-description":
        return string(rng, lay, st, pick(DESCRIPTIONS))
    if base == "dialog-patterns":
        return string(rng, lay, st, b"*.SAV")
    if base == "search-folder":
        return string(rng, lay, st, pick(SEARCH_FOLDERS))
    if base == "file-dialog-new":
        b = Sparse(SIZE)
        for at in (FILE, TITLE, 0x20C, FILTER, FILTER + 1, EXTENSION, FOLDER):
            b[at] = 0
        if (edge if edge is not None else rng.randrange(2)):
            title = rng.choice(TITLES_GIVEN[:3])
            b[TITLE:TITLE + len(title) + 1] = title + b"\0"
            b[EXTENSION:EXTENSION + 4] = b"SAV\0"
        a = lay.place(SIZE, rng.randrange(4))
        b[FILTER_END:FILTER_END + 4] = (a + FILTER).to_bytes(4, "little")
        st.write(a, b)
        return a
    b = Sparse(SIZE)
    title = rng.choice(TITLES)
    b[TITLE:TITLE + len(title) + 1] = title + b"\0"
    if rng.random() < 0.5:
        b[FILE] = 0
    flt = b"Civ3 Saves (*.SAV)\0*.SAV\0All Files (*.*)\0*.*\0\0"
    b[FILTER:FILTER + len(flt)] = flt
    end_at = FILTER + len(flt) - 1
    ext = rng.choice([b"SAV", b""])
    b[EXTENSION:EXTENSION + len(ext) + 1] = ext + b"\0"
    folder = rng.choice([b"", b"Saves\\"])
    b[FOLDER:FOLDER + len(folder) + 1] = folder + b"\0"
    a = lay.place(SIZE, rng.randrange(4))
    b[FILTER_END:FILTER_END + 4] = (a + end_at).to_bytes(4, "little")
    st.write(a, b)
    answer = ANSWERS[edge] if edge is not None else rng.choice(ANSWERS)
    st.write(DIALOG_ANSWER, (0 if answer is None else string(rng, lay, st, answer)).to_bytes(4, "little"))
    return a


def stub() -> tuple[str, ...]:
    """GetSaveFileNameA(ofn) and GetOpenFileNameA(ofn) as the answer has it:
    0, or the path in lpstrFile, the part after its last '\\\\' in
    lpstrFileTitle, and 1. Not logged: hand-written code asks the
    platform."""
    return (f"mov eax, dword ptr [{DIALOG_ANSWER:#x}]", "test eax, eax", "jz 9f", "push esi", "push edi",
            "mov esi, eax", "mov edi, dword ptr [esp+12]", "mov edi, dword ptr [edi+0x1c]",
            "mov edx, esi",
            "3:", "mov al, byte ptr [esi]", "mov byte ptr [edi], al", "inc esi", "inc edi", "cmp al, 0x5c",
            "jne 4f", "mov edx, esi", "4:", "test al, al", "jnz 3b",
            "mov edi, dword ptr [esp+12]", "mov edi, dword ptr [edi+0x24]",
            "5:", "mov al, byte ptr [edx]", "mov byte ptr [edi], al", "inc edx", "inc edi", "test al, al", "jnz 5b",
            "pop edi", "pop esi", "mov eax, 1", "9:", "ret 4")
