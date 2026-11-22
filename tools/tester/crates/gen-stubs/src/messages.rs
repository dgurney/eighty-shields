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
//! held: a flag's three bytes after it, a name's bytes after its NUL, the byte past a file that
//! the files' messages carry. The stub leaves out those that the receiver is shown not to read,
//! by `UNSET`, `TEXTS` and `LAST_BYTES`, each with the receiver's code that shows it;
//! data/waivers.txt counts them (`messages::UNSET` and the others). Any other unset byte
//! fails a sender's state in the fill check, as it should: where the receiver reads it, the
//! original's message carries garbage, which is a departure to document
//! (docs/re/departures.md) rather than a byte to leave out here.

use crate::answers;
use crate::consts::{FNV_PRIME, LOG_END, LOG_HASH, LOG_PTR};
use crate::guest::{cat, g, l, Guest, RESULT};
use crate::marks::net::{RECEIVED_AT, RECEIVED_MARK, RECEIVED_MARK_AT};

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
    Unset { kind: 0x28, at: 0x3c, mask: 0xff, why: "a queued animation's unit order's flag, a byte (mp_play_animations, 0x0046c4d5 into 0x0047a990's 0x0047a9c1); its handler reads the byte alone (0x004782df)" },
    Unset { kind: 0x49, at: 0x40, mask: 0xff, why: "an interception's flag, a byte (mp_play_animations, 0x0046c916); its handler reads the byte alone (0x00478a96)" },
    Unset { kind: 0x4b, at: 0x3c, mask: 0xff, why: "an airdrop's flag, a byte (mp_play_animations, 0x0046c996, 0x0046ca14); its handler reads the byte alone (0x00478b60)" },
    Unset { kind: 0x43, at: 0x38, mask: 0xff, why: "mp_send_sell_improvement's flag, a byte (0x00474827); 0x0046f8b0's case reads the byte alone (0x00470216)" },
    Unset { kind: 0x61, at: 0x30, mask: 0xff, why: "mp_send_pillage's bombard flag, a byte (0x00475773); its handler reads the byte alone (0x00479e3b)" },
    Unset { kind: 0x70, at: 0x34, mask: 0xff, why: "the saved game's answer's flag of a missing one, a byte (0x00491280); the host's handler reads the byte alone (0x00491319)" },
    Unset { kind: 0x2d, at: 0x40, mask: 0xff, why: "mp_send_city_citizens' flag, a byte (0x004732df); its handler (0x00478350) reads the message's 0x30 to 0x3c alone" },
    Unset { kind: 0x3b, at: 0x40, mask: 0xff, why: "mp_send_unit_action's first flag, a byte (0x00473fb3); 0x0046f8b0's case reads the byte alone (0x0046ffcc)" },
    Unset { kind: 0x3b, at: 0x4c, mask: 0xff, why: "mp_send_unit_action's second flag, a byte (0x00473fdb); 0x0046f8b0's case reads the byte alone (0x0046ffb9)" },
    Unset { kind: 0x53, at: 0x34, mask: 0xff, why: "mp_send_preferences' flag, a byte (0x004750d7); its handler reads the byte alone (0x00478e87)" },
    Unset { kind: 0x28, at: 0x3c, mask: 0xff, why: "0x0047a990's flag, a byte (0x0047a9c1); its handler reads the byte alone (0x004782df)" },
    Unset { kind: 0x5d, at: 0x38, mask: 0xff_ffff, why: "mp_unlock_technology's three flags, bytes (0x004754d6..0x004754f2); its handler reads the three bytes alone (0x00479c8e, 0x00479c91, 0x00479c95)" },
    Unset { kind: 0x31, at: 0x3c, mask: 0xffff, why: "mp_send_join's two flags, bytes (0x004735f4, 0x0047360c); its handler reads the two bytes alone (0x00478568, 0x0047855d)" },
    Unset { kind: 0x60, at: 0x3c, mask: 0xff, why: "mp_send_diplomacy's flag, a byte (0x004756a3); its handler reads the byte alone (0x00479d35)" },
];

pub const TEXTS: &[Text] = &[
    Text { kind: 0x1f, at: 0x34, len: 0x100, why: "a chat's text, which 0x00468b70 hands to message_log_add_chat, whose copy stops at the NUL (0x00554067..0x0055406f)" },
    Text { kind: 0x1a, at: 0x34, len: 0x100, why: "a city's name, which mp_send_city_name copies to its NUL (0x004720e9..0x004720ef) and 0x0046f8b0's case copies with strncpy into the city's, which reads no byte past the NUL (0x0046faa7)" },
    Text { kind: 0x0b, at: 0x40, len: 0x100, why: "a founded city's name, which mp_send_build_city copies to its NUL (0x00470ffd..0x0047100a) and 0x004761e0 hands to unit_found_city, whose city takes it by lstrcpyn, which reads no byte past the NUL (civ3/game/city_founding.cpp's create_city)" },
    Text { kind: 0x29, at: 0x30, len: 0x100, why: "a saved game's file name, which mp_save_game copies to its NUL (0x00473103..0x00473111) and 0x0046f8b0's case measures and copies to its NUL (0x0046fc27)" },
    Text { kind: 0x41, at: 0x34, len: 0x3c, why: "a unit's name, which mp_send_unit_name copies to its NUL (0x00474679..0x00474681) and 0x0046f8b0's case copies so into the unit's (0x004701a8..0x004701b0)" },
    Text { kind: 0x04, at: 0x30, len: 0x104, why: "a line of the staging screen's log, which its senders copy to its NUL (0x004919b6..0x004919c4, 0x00491d19..0x00491d27) and the setup's handler hands to mp_session_add_line (0x00490c89), whose copy stops at the NUL (0x0049147b..0x00491483)" },
    Text { kind: 0x4d, at: 0x30, len: 0x104, why: "the scenario's path, which lstrcpynA copies to its NUL (0x00493665) and the setup's handler passes as a path, scenario_load's folder (0x00490ecc, 0x00493972)" },
    Text { kind: 0x6f, at: 0x30, len: 0x104, why: "the saved game's path, which mp_session_poll and mp_setup_slot_chosen copy to its NUL (0x0048b9d1..0x0048b9de, 0x004854b7..0x004854c5) and the setup's handler passes as a path to save_present_with_guid and load_game_dialog (0x004911fd, 0x0049120a)" },
];

/// A message of `kind` whose last byte its sender leaves unset and its receiver never reads
/// (`why`): the stub leaves it out.
pub struct LastByte {
    pub kind: u32,
    pub why: &'static str,
}

/// The files' messages, which their senders make a byte longer than the file they carry and
/// whose handlers write the file's bytes alone.
pub const LAST_BYTES: &[LastByte] = &[
    LastByte { kind: 0x4c, why: "the rules' message is the file's size + 0x39 (0x00493519), its file's bytes from 0x38: the handler writes the file's size of them (0x00490cff, 0x00493777)" },
    LastByte { kind: 0x4d, why: "the scenario's message is the file's size + 0x139 (0x0049363f), its file's bytes from 0x138: the handler writes the file's size of them (0x00490eda, 0x00493916)" },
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
    for b in LAST_BYTES {
        // The message's last byte, where this dword holds it: size - 1 - the dword's offset,
        // 0 to 3.
        body.extend(l(&[
            &format!("cmp dword ptr [esi+4], {:#x}", b.kind), "jne 82f",
            "mov ecx, dword ptr [esi]", "dec ecx", "sub ecx, edi", "cmp ecx, 4", "jae 82f", "shl ecx, 3",
            "push edx", "mov edx, 0xff", "shl edx, cl", "not edx", "and eax, edx", "pop edx", "82:",
        ]));
    }
    body.extend(log_eax());
    body.extend(l(&["add edi, 4", "jmp 70b", "78:", "pop ecx", "pop edi", "pop esi", "pop ebx"]));
    g(3, cat(&[&body, &RESULT, &l(&["ret"])])).game()
}

/// The stub of the next message that came (mp_message_next, 0x0047b470, cdecl with one argument,
/// 1 for a peek, 0 for a take, as the game poll's: 0x00468b94): where the state holds a table of
/// the test's messages (marks::net: RECEIVED_MARK at RECEIVED_MARK_AT), its next message, a block
/// the layer received, which a take moves past, or none where the table has ended, as the layer
/// answers with its queue empty (0x0049b10c); else the layer's own queue as a staging screen's
/// world leaves it, its count at RECEIVED_MARK_AT and the place of its first's pointer at
/// RECEIVED_AT (0x0049b100): its first, or none where it is empty, the queue left as it is, which
/// those callers do not read again.
pub fn receive_stub() -> Guest {
    g(1, l(&[
        "xor eax, eax",
        &format!("cmp dword ptr [{RECEIVED_MARK_AT:#x}], {RECEIVED_MARK:#x}"), "jne 3f",
        "push ecx", &format!("mov ecx, dword ptr [{RECEIVED_AT:#x}]"), "mov eax, dword ptr [ecx]",
        "test eax, eax", "jz 2f", "add ecx, 4", &format!("mov dword ptr [{RECEIVED_AT:#x}], ecx"),
        "2:", "pop ecx", "jmp 1f",
        "3:", &format!("cmp dword ptr [{RECEIVED_MARK_AT:#x}], 0"), "je 1f",
        &format!("mov eax, dword ptr [{RECEIVED_AT:#x}]"), "mov eax, dword ptr [eax]",
        "1:", "ret",
    ]))
    .game()
    .returns(answers::pointer("a message of the test's table (marks::net) or the layer's queue's first, or none", true))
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
        for b in LAST_BYTES {
            assert!(b.why.contains("0x00"), "{:#x}: no address in its why", b.kind);
        }
        let mut kinds: Vec<u32> = TEXTS.iter().map(|t| t.kind).collect();
        kinds.sort();
        kinds.dedup();
        assert_eq!(kinds.len(), TEXTS.len(), "one text a kind: the stub's NUL flag is one");
    }
}
