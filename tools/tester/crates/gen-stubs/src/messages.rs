//! The stub of mp_message_send (0x0047b490), which records the message it is given, so that
//! the overrides suite compares the messages that a sender builds (civ3/include/civ3/net/).
//!
//! Its call is logged as every stub's is (the destination, the message's place, the flags),
//! and then the message: its size and kind, and its bytes past the head (0x30) to its size,
//! a dword at a time into the call log and its hash. The rest of the head it leaves out:
//! mp_message_send itself overwrites its flags, destination, sender and addressee (0x08,
//! 0x0c, 0x10, 0x1c, at 0x0047b49d..0x0047b4cd) and the layer's send its sequence and time
//! (0x14, 0x18, at 0x0049b2c0 and 0x0049b2d8), and its last four dwords (0x20 to 0x2f) are
//! mp_message_make's, whose own tests compare them (civ3/net/message.cpp): a sender's
//! world need not hold the network object's step and its time to be compared. Like the
//! original, the stub writes the flags and the destination into the head, which the sender
//! may read back; it answers from the queue, as the layer's send's HRESULT.
//!
//! A sender leaves some of its message unset, which its frame or the heap holds whatever it
//! held: a flag's three bytes after it, a name's bytes after its NUL. The stub leaves out those
//! that the receiver is shown not to read, by `UNSET` and `TEXTS`, each with the receiver's
//! code that shows it; data/waivers.txt counts them (`messages::UNSET`). Any other unset byte
//! fails a sender's state in the fill check, as it should: where the receiver reads it, the
//! original's message carries garbage, which is a departure to document
//! (docs/re/departures.md) rather than a byte to leave out here.

use crate::consts::{FNV_PRIME, LOG_END, LOG_HASH, LOG_PTR};
use crate::guest::{cat, g, l, Guest, RESULT};

/// The bits of a message's dword that the stub keeps: `mask` of the dword at `at` of a message
/// of `kind`, the others unset by its sender and unread by its receiver (`why`).
pub struct Unset {
    pub kind: u32,
    pub at: u32,
    pub mask: u32,
    pub why: &'static str,
}

/// A C string of `len` bytes at `at` of a message of `kind`, whose bytes past its first NUL the
/// stub leaves out: its sender copies it to the NUL and its receiver copies it so (`why`).
pub struct Text {
    pub kind: u32,
    pub at: u32,
    pub len: u32,
    pub why: &'static str,
}

pub const UNSET: &[Unset] = &[
    Unset { kind: 0x14, at: 0x38, mask: 0xff, why: "mp_send_goals' ring's flag, a byte (0x004717d9); the receiver's copy of the ring reads the byte alone (0x0047a925)" },
    Unset { kind: 0x18, at: 0x38, mask: 0xff, why: "mp_send_rate_change's flag, a byte (0x00471e0e); its handler reads the byte alone (0x00477337)" },
    Unset { kind: 0x43, at: 0x38, mask: 0xff, why: "mp_send_sell_improvement's flag, a byte (0x00474827); 0x0046f8b0's case reads the byte alone (0x00470216)" },
    Unset { kind: 0x61, at: 0x30, mask: 0xff, why: "mp_send_pillage's bombard flag, a byte (0x00475773); its handler reads the byte alone (0x00479e3b)" },
];

pub const TEXTS: &[Text] = &[
    Text { kind: 0x1f, at: 0x34, len: 0x100, why: "a chat's text, which 0x00468b70 hands to message_log_add_chat, whose copy stops at the NUL (0x00554067..0x0055406f)" },
    Text { kind: 0x41, at: 0x34, len: 0x3c, why: "a unit's name, which mp_send_unit_name copies to its NUL (0x00474679..0x00474681) and 0x0046f8b0's case copies so into the unit's (0x004701a8..0x004701b0)" },
];

/// The lines that fold eax into the call log and its hash, as every stub's record does
/// (guest::record), but for the count of calls; edx is lost.
fn log_eax() -> Vec<String> {
    l(&[
        &format!("mov edx, dword ptr [{LOG_HASH:#x}]"), "xor edx, eax", &format!("imul edx, edx, {FNV_PRIME:#x}"),
        &format!("mov dword ptr [{LOG_HASH:#x}], edx"), &format!("mov edx, dword ptr [{LOG_PTR:#x}]"),
        &format!("cmp edx, dword ptr [{LOG_END:#x}]"), "jae 79f", "mov dword ptr [edx], eax",
        &format!("add dword ptr [{LOG_PTR:#x}], 4"), "79:",
    ])
}

/// The stub's body: esi the message, edi the offset of its dword in eax, ebx whether a text's
/// NUL has been passed.
pub fn send_stub() -> Guest {
    // The arguments, past the four registers it saves.
    let (to, message, flags) = (0x14, 0x18, 0x1c);
    let mut body = l(&[
        "push ebx", "push esi", "push edi", "push ecx",
        &format!("mov esi, dword ptr [esp+{message:#x}]"),
        &format!("mov eax, dword ptr [esp+{flags:#x}]"), "mov dword ptr [esi+8], eax",
        &format!("mov eax, dword ptr [esp+{to:#x}]"), "mov dword ptr [esi+0xc], eax",
        "mov eax, dword ptr [esi]",
    ]);
    body.extend(log_eax());
    body.extend(l(&["mov eax, dword ptr [esi+4]"]));
    body.extend(log_eax());
    body.extend(l(&[
        "mov edi, 0x30", "xor ebx, ebx",
        "70:", "mov eax, dword ptr [esi]", "cmp edi, eax", "jae 78f",
        // The last dword, of fewer than four bytes: those it has, by byte, the bytes past
        // the message none.
        "sub eax, edi", "cmp eax, 4", "jae 71f",
        "mov ecx, eax", "xor eax, eax", "72:", "dec ecx", "shl eax, 8", "push edx", "lea edx, [esi+edi]",
        "movzx edx, byte ptr [edx+ecx]", "or eax, edx", "pop edx", "test ecx, ecx", "jnz 72b", "jmp 73f",
        "71:", "mov eax, dword ptr [esi+edi]", "73:",
    ]));
    for u in UNSET {
        body.extend(l(&[
            &format!("cmp dword ptr [esi+4], {:#x}", u.kind), "jne 74f",
            &format!("cmp edi, {:#x}", u.at), "jne 74f", &format!("and eax, {:#x}", u.mask), "74:",
        ]));
    }
    for t in TEXTS {
        // Within the text: its first dword starts with no NUL passed; then each byte is kept
        // until the NUL, which is kept too, and the bytes past it are none.
        body.extend(l(&[
            &format!("cmp dword ptr [esi+4], {:#x}", t.kind), "jne 75f",
            &format!("cmp edi, {:#x}", t.at), "jb 75f", &format!("cmp edi, {:#x}", t.at + t.len), "jae 75f",
            &format!("cmp edi, {:#x}", t.at), "jne 76f", "xor ebx, ebx", "76:",
            "xor ecx, ecx", "77:", "test ebx, ebx", "jz 80f",
            // Past the NUL: the byte at ecx cleared.
            "push edx", "mov edx, 0xff", "shl edx, cl", "not edx", "and eax, edx", "pop edx", "jmp 81f",
            "80:", "push edx", "mov edx, eax", "shr edx, cl", "test dl, dl", "pop edx", "jnz 81f", "mov ebx, 1",
            "81:", "add ecx, 8", "cmp ecx, 32", "jb 77b", "75:",
        ]));
    }
    body.extend(log_eax());
    body.extend(l(&["add edi, 4", "jmp 70b", "78:", "pop ecx", "pop edi", "pop esi", "pop ebx"]));
    g(3, cat(&[&body, &RESULT, &l(&["ret"])])).game()
}

#[cfg(test)]
mod tests {
    use super::*;

    // Each entry's evidence names an address of the original, and the kinds' entries do not
    // overlap.
    #[test]
    fn entries_cite_and_stay_apart() {
        for u in UNSET {
            assert!(u.why.contains("0x00"), "{:#x}+{:#x}: no address in its why", u.kind, u.at);
            assert!(u.at >= 0x30 && u.at % 4 == 0, "{:#x}+{:#x}: a dword past the head", u.kind, u.at);
        }
        for t in TEXTS {
            assert!(t.why.contains("0x00"), "{:#x}+{:#x}: no address in its why", t.kind, t.at);
            assert!(t.at >= 0x30 && t.at % 4 == 0 && t.len % 4 == 0, "{:#x}+{:#x}: dwords past the head", t.kind, t.at);
            assert!(!UNSET.iter().any(|u| u.kind == t.kind && u.at >= t.at && u.at < t.at + t.len));
        }
        let mut kinds: Vec<u32> = TEXTS.iter().map(|t| t.kind).collect();
        kinds.sort();
        kinds.dedup();
        assert_eq!(kinds.len(), TEXTS.len(), "one text a kind: the stub's NUL flag is one");
    }
}
