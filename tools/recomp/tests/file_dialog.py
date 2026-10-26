"""The engine's Windows file box, for the overrides suite's states
(gen_overrides.py): the dialog's object, and the answer that the tester's
stubs of GetSaveFileNameA and GetOpenFileNameA give, which its definition of
the platform's dialog (tests/platform/dialog.cpp) gives too
(civ3/engine/file_dialog.cpp, docs/re/exe-os.md, 3.6).

Kinds (README.md, "overrides"):

- file-dialog: the object, its file and name to start at empty or set, its
  filter, extension and folder, and the answer: none (cancelled), a path,
  or a name without a folder.
"""

from __future__ import annotations

import random

from .harness import DATA

# Where the stubs and the platform's definition find the answer: a pointer
# to its path, or 0 for a dialog cancelled.
DIALOG_ANSWER = DATA + 0x88
FILE, TITLE, FILTER, EXTENSION, FOLDER, SIZE = 0x004, 0x108, 0x310, 0x418, 0x41c, 0x520
ANSWERS = [None, b"C:\\Civ3\\Conquests\\Saves\\Mine.SAV", b"Z:\\home\\p\\Caf\xe9.SAV", b"x.SAV",
           b"Z:\\" + b"d" * 250 + b".SAV"]
TITLES = [b"", b"Latest.SAV", b"C:\\Civ3\\Conquests\\Saves\\Auto\\Conquests Autosave 4000 BC.SAV"]

KINDS = {"file-dialog": len(ANSWERS)}


def string(rng: random.Random, lay, st, s: bytes) -> int:
    a = lay.place(len(s) + 1, rng.randrange(4))
    st.write(a, s + b"\0")
    return a


def value(rng: random.Random, lay, st, edge: int | None) -> int:
    b = bytearray(rng.randbytes(SIZE))
    title = rng.choice(TITLES)
    b[TITLE:TITLE + len(title) + 1] = title + b"\0"
    if rng.random() < 0.5:
        b[FILE] = 0
    flt = b"Civ3 Saves (*.SAV)\0*.SAV\0All Files (*.*)\0*.*\0\0"
    b[FILTER:FILTER + len(flt)] = flt
    ext = rng.choice([b"SAV", b""])
    b[EXTENSION:EXTENSION + len(ext) + 1] = ext + b"\0"
    folder = rng.choice([b"", b"Saves\\"])
    b[FOLDER:FOLDER + len(folder) + 1] = folder + b"\0"
    a = lay.place(SIZE, rng.randrange(4))
    st.write(a, bytes(b))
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
