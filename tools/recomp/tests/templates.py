"""Snippet templates that make the effects of tested code observable.

Every template starts with `popfd` (random initial flags) and ends with
`ret`. The tested code is a list of assembly lines. Flags are observed in
several ways because the lifter evaluates them through different paths:

- setcc on every condition, then pushfd (lazy flag expressions and
  compare/branch fusion in setcc, then full materialisation);
- a conditional branch directly after the code (fused compare+branch);
- adc/sbb/rcr consuming CF;
- setcc/pushfd in a successor block (flags live across blocks).
"""

from __future__ import annotations

from .harness import (CCS, CC_FLAGS, SLOT_ADC, SLOT_BRANCH, SLOT_ESP, SLOT_ESP_SAVE, SLOT_FLAGS, SLOT_FLAGS2,
                      SLOT_RCR, SLOT_SBB, SLOT_SETCC, SLOT_SETCC2, Snippet, flags_mask, hb, mask_byte)

_label = 0

# pushfd leaves EFLAGS (with the unmodelled AF) in the stack memory below esp.
CLEAR_PUSHED = "mov dword ptr [esp-4], 0"


def label(name: str) -> str:
    global _label
    _label += 1
    return f".L{name}{_label}"


def setcc_all(base: int) -> list[str]:
    return [f"set{cc} byte ptr [{hb(base + k)}]" for k, cc in enumerate(CCS)]


# Code that moves esp or writes esp-relative memory runs on a stack below the
# snippet's own frame (popped flags and return address); the original esp is
# restored before the final ret.
ESP_SHIFT = 0x6000


def save_esp(on: bool) -> list[str]:
    if not on:
        return []
    return [f"mov dword ptr [{hb(SLOT_ESP_SAVE)}], esp", f"lea esp, [esp-{ESP_SHIFT:#x}]"]


def restore_esp(on: bool) -> list[str]:
    if not on:
        return []
    return [f"mov dword ptr [{hb(SLOT_ESP)}], esp", f"mov esp, dword ptr [{hb(SLOT_ESP_SAVE)}]"]


def observe_masks(masks: dict, undef: set[str], setcc_base: int = SLOT_SETCC, flags_slot: int = SLOT_FLAGS):
    for k, cc in enumerate(CCS):
        mask_byte(masks, setcc_base + k, not (CC_FLAGS[cc] & undef))
    masks[flags_slot] = flags_mask(undef)


def t_setcc(code: list[str], undef: set[str], esp: bool = False) -> tuple[Snippet, dict]:
    """setcc x16 + pushfd right after the code."""
    lines = ["popfd"] + save_esp(esp) + code + setcc_all(SLOT_SETCC) + [
        "pushfd", f"pop dword ptr [{hb(SLOT_FLAGS)}]", CLEAR_PUSHED] + restore_esp(esp) + ["ret"]
    masks: dict[int, int] = {}
    observe_masks(masks, undef)
    return Snippet(lines), masks


def t_branch(code: list[str], cc: str, esp: bool = False) -> Snippet:
    """j<cc> right after the code (fused compare/branch path)."""
    taken, done = label("t"), label("d")
    lines = ["popfd"] + save_esp(esp) + code + [
        f"j{cc} {taken}",
        f"mov byte ptr [{hb(SLOT_BRANCH)}], 1",
        f"jmp {done}",
        f"{taken}:",
        f"mov byte ptr [{hb(SLOT_BRANCH)}], 2",
        f"{done}:"] + restore_esp(esp) + ["ret"]
    return Snippet(lines)


def t_carry(code: list[str], esp: bool = False) -> list[Snippet]:
    """CF consumers right after the code."""
    out = []
    for op, slot, imm in (("adc", SLOT_ADC, "0x7ffffffe"), ("sbb", SLOT_SBB, "0x80000001")):
        out.append(Snippet(["popfd"] + save_esp(esp) + code + [f"{op} dword ptr [{hb(slot)}], {imm}"]
                           + restore_esp(esp) + ["ret"]))
    out.append(Snippet(["popfd"] + save_esp(esp) + code + [f"rcr dword ptr [{hb(SLOT_RCR)}], 1"]
                       + restore_esp(esp) + ["ret"]))
    return out


def t_successor(code: list[str], undef: set[str], esp: bool = False) -> tuple[Snippet, dict]:
    """Flags consumed in a successor block (materialised at the block end)."""
    nxt = label("n")
    lines = ["popfd"] + save_esp(esp) + code + [f"jmp {nxt}", f"{nxt}:"] + setcc_all(SLOT_SETCC2) + [
        "pushfd", f"pop dword ptr [{hb(SLOT_FLAGS2)}]", CLEAR_PUSHED] + restore_esp(esp) + ["ret"]
    masks: dict[int, int] = {}
    observe_masks(masks, undef, SLOT_SETCC2, SLOT_FLAGS2)
    return Snippet(lines), masks


def t_plain(code: list[str], esp: bool = False) -> Snippet:
    return Snippet(["popfd"] + save_esp(esp) + code + restore_esp(esp) + ["ret"])
