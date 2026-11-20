//! Builders of stubs' code.

use std::collections::HashMap;
use std::sync::LazyLock;

use crate::answers::{STATE_HI, STATE_LO};
use crate::consts::*;
use crate::files_stubs::{CWD_MAGIC, CWD_MARK, CWD_PTR};
use crate::guest::{cat, g, l, rl, Guest, RESULT};
use crate::marks::{file_browser, ini_file};

/// The named globals' places (civ3_names.h), for the stubs made of them.
pub type Places = HashMap<String, i64>;

// A sprite's cut from a surface, after RESULT: success for most of the queue's results,
// which sets the sprite's width and height (+0x18) to the cut's (the stack's fourth and
// fifth arguments), else the failure 3 or 7.
pub static SPRITE_CUT: LazyLock<Vec<String>> = LazyLock::new(|| {
    l(&[
        "test al, 7", "jz 2f", "push edx", "mov edx, dword ptr [esp+20]", "mov dword ptr [ecx+0x18], edx",
        "mov edx, dword ptr [esp+24]", "mov dword ptr [ecx+0x1c], edx", "pop edx", "xor eax, eax", "jmp 3f",
        "2:", "and eax, 8", "shr eax, 1", "or eax, 3", "3:",
    ])
});

/// A text of its own (consts::PLAYER_NAMES), its letter and a digit by the result.
pub fn player_name(k: i64, letter: char, pops: i64) -> Vec<String> {
    let at = PLAYER_NAMES + 8 * k;
    rl(&[
        "and eax, 7", "add eax, 0x30", &format!("mov byte ptr [{at:#x}], {:#x}", letter as u32),
        &format!("mov byte ptr [{:#x}], al", at + 1), &format!("mov byte ptr [{:#x}], 0", at + 2),
        &format!("mov eax, {at:#x}"), &crate::guest::ret_n(pops),
    ])
}

/// Code that loads eax with the object of the world at the tester's dword `slot` (a city, a
/// unit, a leader's name), which the worlds that have one set; in a state whose world has
/// none, where the dword is the data region's random bytes, `otherwise`. It keeps every
/// register but eax and the flags.
pub fn world_object_or(slot: i64, otherwise: &[String]) -> Vec<String> {
    cat(&[
        &l(&[
            &format!("mov eax, dword ptr [{slot:#x}]"), &format!("cmp eax, {STATE_LO:#x}"), "jb 88f",
            &format!("cmp eax, {STATE_HI:#x}"), "jb 89f", "88:",
        ]),
        otherwise,
        &l(&["89:"]),
    ])
}

/// world_object_or with none otherwise.
pub fn world_object(slot: i64) -> Vec<String> {
    world_object_or(slot, &l(&["xor eax, eax"]))
}

/// The body without its last line.
pub fn but_last(mut body: Vec<String>) -> Vec<String> {
    body.pop();
    body
}

// A popup's destructor's stub forgets the popup (POPUP_ANCHOR).
pub static DROP_POPUP: LazyLock<Vec<String>> = LazyLock::new(|| {
    l(&[
        &format!("cmp ecx, dword ptr [{POPUP_ANCHOR:#x}]"), "jne 3f",
        &format!("mov dword ptr [{POPUP_ANCHOR:#x}], 0"), "3:",
    ])
});

// The AI's choice of a city of the player its argument names, as its choices of a city to
// spread propaganda in and to sabotage make one: one of that player's cities
// (city_turn::SPY_CITIES) by the result, or -1 for none.
pub static AI_SPY_TARGET: LazyLock<Vec<String>> = LazyLock::new(|| {
    l(&[
        "push ebx", "push esi", "push edi", "push edx", &format!("mov esi, dword ptr [{SPY_CITIES:#x}]"),
        "mov edi, dword ptr [esp+0x14]", "xor ebx, ebx", "mov ecx, dword ptr [esi]", "lea edx, [esi+4]",
        "3:", "test ecx, ecx", "jz 4f", "cmp dword ptr [edx+4], edi", "jne 5f", "inc ebx", "5:", "add edx, 8",
        "dec ecx", "jmp 3b",
        "4:", "inc ebx", "xor edx, edx", "div ebx", "dec ebx", "cmp edx, ebx", "jae 7f",
        "mov ecx, dword ptr [esi]", "add esi, 4",
        "6:", "cmp dword ptr [esi+4], edi", "jne 8f", "test edx, edx", "jz 9f", "dec edx", "8:", "add esi, 8",
        "dec ecx", "jnz 6b",
        "7:", "or eax, -1", "jmp 3f",
        "9:", "mov eax, dword ptr [esi]",
        "3:", "pop edx", "pop edi", "pop esi", "pop ebx", "ret 4",
    ])
});

/// Code that copies `data` to the buffer at [esp+buf] of no more than [esp+size] bytes (a
/// stdcall stub's arguments), and returns in eax the bytes it copied. It keeps every register
/// but eax, ecx, edx and the flags.
pub fn copy_out(data: &[u8], buf: i64, size: i64) -> Vec<String> {
    let mut out = l(&[
        "push edi", &format!("mov edi, dword ptr [esp+{}]", buf + 4), &format!("mov ecx, dword ptr [esp+{}]", size + 4),
        "xor eax, eax",
    ]);
    for b in data {
        out.extend(l(&["cmp eax, ecx", "jae 5f", &format!("mov byte ptr [edi+eax], {b:#x}"), "inc eax"]));
    }
    out.extend(l(&["5:", "pop edi"]));
    out
}

/// Code that loads esi with the string at [esp+string] and ecx with its count at [esp+count],
/// in bytes or (`wide`) 16-bit units, where -1 is its length with the terminator, as Windows'
/// national language functions take them.
pub fn counted(wide: bool, string: i64, count: i64) -> Vec<String> {
    let unit = if wide { "word" } else { "byte" };
    let scale = if wide { "*2" } else { "" };
    l(&[
        &format!("mov esi, dword ptr [esp+{string}]"), &format!("mov ecx, dword ptr [esp+{count}]"), "cmp ecx, -1",
        "jne 31f", "xor ecx, ecx", "30:", &format!("cmp {unit} ptr [esi+ecx{scale}], 0"), "lea ecx, [ecx+1]", "jne 30b",
        "31:",
    ])
}

/// The body of a conversion or mapping with the arguments (..., src, cch, dst, cchDst) at
/// [esp+cch-4] on (MultiByteToWideChar, LCMapStringA and LCMapStringW): it fails when the
/// queue's next result is 0 (the queue gives each first state's), or for a count of 0 or
/// below; otherwise it gives the count, with cchDst 0 the count needed, with a cchDst below it
/// 0, and else copies the units as they are (bytes to words, for a sort key of LCMapStringW,
/// where the flags' byte at [esp+sortkey] has LCMAP_SORTKEY, words to bytes).
pub fn nls_copy(wide_in: bool, wide_out: bool, cch: i64, nargs: i64, sortkey: Option<i64>) -> Vec<String> {
    let (unit_in, step_in) = if wide_in { ("word", 2) } else { ("byte", 1) };
    let copy = l(&[&format!("movzx edx, {unit_in} ptr [esi]"), &format!("add esi, {step_in}")]);
    let words = l(&["mov word ptr [edi], dx", "add edi, 2"]);
    let bytes = l(&["mov byte ptr [edi], dl", "inc edi"]);
    let mut out = rl(&["test eax, eax", "jz 39f", "push esi", "push edi"]);
    out.extend(counted(wide_in, cch + 4, cch + 8));
    out.extend(l(&[
        "xor eax, eax", "test ecx, ecx", "jle 38f", "mov eax, ecx", &format!("mov edx, dword ptr [esp+{}]", cch + 16),
        "test edx, edx", "jz 38f", "cmp edx, ecx", "jb 37f", &format!("mov edi, dword ptr [esp+{}]", cch + 12),
    ]));
    if let Some(sortkey) = sortkey {
        out.extend(l(&[&format!("test byte ptr [esp+{}], 4", sortkey + 8), "jz 32f", "33:"]));
        out.extend_from_slice(&copy);
        out.extend_from_slice(&bytes);
        out.extend(l(&["dec ecx", "jnz 33b", "jmp 38f"]));
    }
    out.push("32:".into());
    out.extend_from_slice(&copy);
    out.extend_from_slice(if wide_out { &words } else { &bytes });
    out.extend(l(&["dec ecx", "jnz 32b", "jmp 38f"]));
    out.extend(l(&["37:", "xor eax, eax", "38:", "pop edi", "pop esi", "39:", &format!("ret {}", 4 * nargs)]));
    out
}

/// GetStringTypeW(info, src, cch, types) or GetStringTypeA(lcid, info, src, cch, types), src at
/// [esp+src]: it fails when the queue's next result is 0 or for a count of 0 or below, else
/// gives each unit the type of its low two bits (C1_UPPER, C1_LOWER, both or neither), and 1.
pub fn string_type(wide: bool, src: i64, nargs: i64) -> Vec<String> {
    let (unit, step) = if wide { ("word", 2) } else { ("byte", 1) };
    cat(&[
        &rl(&["test eax, eax", "jz 39f", "push esi", "push edi"]),
        &counted(wide, src + 8, src + 12),
        &l(&[
            "xor eax, eax", "test ecx, ecx", "jle 38f", &format!("mov edi, dword ptr [esp+{}]", src + 16),
            "32:", &format!("movzx edx, {unit} ptr [esi]"), "and edx, 3", "mov word ptr [edi], dx",
            &format!("add esi, {step}"), "add edi, 2", "dec ecx", "jnz 32b", "mov eax, 1",
            "38:", "pop edi", "pop esi", "39:", &format!("ret {}", 4 * nargs),
        ]),
    ])
}

/// The count, or for -1 the length without the terminator.
fn compare_length(reg: &str, unit: &str, scale: &str, string: i64, count: i64, back: i64) -> Vec<String> {
    let done = back + 1;
    l(&[
        &format!("mov {reg}, dword ptr [esp+{count}]"), &format!("cmp {reg}, -1"), &format!("jne {done}f"),
        &format!("mov eax, dword ptr [esp+{string}]"), &format!("xor {reg}, {reg}"),
        &format!("{back}:"), &format!("cmp {unit} ptr [eax+{reg}{scale}], 0"), &format!("je {done}f"),
        &format!("inc {reg}"), &format!("jmp {back}b"), &format!("{done}:"),
    ])
}

fn compare_fold(reg: &str, done: i64) -> Vec<String> {
    l(&[
        &format!("cmp {reg}, 0x41"), &format!("jb {done}f"), &format!("cmp {reg}, 0x5a"), &format!("ja {done}f"),
        &format!("add {reg}, 0x20"), &format!("{done}:"),
    ])
}

/// CompareStringW or CompareStringA(lcid, flags, s1, n1, s2, n2): it fails when the queue's next
/// result is 0 or for a count below -1, else compares the units with ASCII letters in either
/// case equal, the shorter string first: CSTR_LESS_THAN, CSTR_EQUAL or CSTR_GREATER_THAN.
pub fn compare_string(wide: bool) -> Vec<String> {
    let (unit, step) = if wide { ("word", 2) } else { ("byte", 1) };
    let scale = if wide { "*2" } else { "" };
    // After the three pushes the arguments are at esp+16.
    cat(&[
        &rl(&["test eax, eax", "jz 39f", "push esi", "push edi", "push ebx"]),
        &compare_length("ecx", unit, scale, 24, 28, 30),
        &compare_length("edx", unit, scale, 32, 36, 32),
        &l(&[
            "xor eax, eax", "test ecx, ecx", "jl 38f", "test edx, edx", "jl 38f",
            "mov esi, dword ptr [esp+24]", "mov edi, dword ptr [esp+32]",
            "34:", "test ecx, ecx", "jz 35f", "test edx, edx", "jz 36f", "push ecx", "push edx",
            &format!("movzx eax, {unit} ptr [esi]"), &format!("movzx ebx, {unit} ptr [edi]"),
        ]),
        &compare_fold("eax", 40),
        &compare_fold("ebx", 41),
        &l(&[
            "pop edx", "pop ecx", "cmp eax, ebx", "jb 37f", "ja 36f", &format!("add esi, {step}"),
            &format!("add edi, {step}"), "dec ecx", "dec edx", "jmp 34b",
            "35:", "mov eax, 2", "test edx, edx", "jz 38f",
            "37:", "mov eax, 1", "jmp 38f",
            "36:", "mov eax, 3",
            "38:", "pop ebx", "pop edi", "pop esi", "39:", "ret 24",
        ]),
    ])
}

/// GetCPInfo(cp, info): it fails when the queue's next result is 0, else gives a CPINFO with the
/// default character '?' and, for the code pages of LEAD_BYTES, a MaxCharSize of 2 and their
/// lead bytes, for others 1 and none, and 1.
pub fn cp_info() -> Vec<String> {
    let mut out = rl(&[
        "test eax, eax", "jz 39f", "push edi", "mov edi, dword ptr [esp+12]",
        "mov ecx, dword ptr [esp+8]", "mov dword ptr [edi], 1", "mov dword ptr [edi+4], 0x3f",
        "mov dword ptr [edi+8], 0", "mov dword ptr [edi+12], 0", "mov word ptr [edi+16], 0",
    ]);
    for (k, (cp, lead)) in LEAD_BYTES.iter().enumerate() {
        out.extend(l(&[&format!("cmp ecx, {cp}"), &format!("jne {}f", 50 + k), "mov dword ptr [edi], 2"]));
        for (i, b) in lead.iter().enumerate() {
            out.push(format!("mov byte ptr [edi+{}], {b:#x}", 6 + i));
        }
        out.extend(l(&["jmp 38f", &format!("{}:", 50 + k)]));
    }
    out.extend(l(&["38:", "mov eax, 1", "pop edi", "39:", "ret 8"]));
    out
}

/// SetCurrentDirectoryA's body: the path after the current directory, its drive or as it is, then
/// its components in place, "." dropped and ".." taking the one before it away, each after a '\'.
pub fn set_current_directory() -> Vec<String> {
    // The path is resolved in the stub's own frame, which nothing compares.
    let tmp = "ebp";
    l(&[
        "push ebx", "push esi", "push edi", "push ebp", "sub esp, 0x220", "mov ebp, esp",
        &format!("cmp dword ptr [{CWD_MARK:#x}], {CWD_MAGIC:#x}"), "jne 90f",
        &format!("mov ebx, dword ptr [{CWD_PTR:#x}]"), "mov edi, ebp", "mov esi, dword ptr [ebp+0x234]",
        "mov al, byte ptr [esi]", "test al, al", "jz 10f", "cmp byte ptr [esi+1], 0x3a", "je 20f",
        "cmp al, 0x5c", "je 30f",
        // A relative path: the current directory, a '\' and the path.
        "10:", "push esi", "mov esi, ebx", "11:", "lodsb", "stosb", "test al, al", "jnz 11b",
        "mov byte ptr [edi-1], 0x5c", "pop esi", "jmp 20f",
        // One from the root: the current directory's drive and the path.
        "30:", "mov ax, word ptr [ebx]", "mov word ptr [edi], ax", "add edi, 2",
        "20:", "lodsb", "stosb", "test al, al", "jnz 20b",
        // The components after the drive, each found to its end (edx).
        &format!("mov esi, {tmp}"), "lea edi, [esi+2]", "add esi, 2",
        "40:", "mov al, byte ptr [esi]", "cmp al, 0x5c", "jne 41f", "inc esi", "jmp 40b",
        "41:", "test al, al", "jz 50f", "mov edx, esi",
        "42:", "mov al, byte ptr [edx]", "test al, al", "jz 43f", "cmp al, 0x5c", "je 43f", "inc edx", "jmp 42b",
        "43:", "mov ecx, edx", "sub ecx, esi", "cmp ecx, 1", "jne 44f", "cmp byte ptr [esi], 0x2e", "je 48f",
        "44:", "cmp ecx, 2", "jne 46f", "cmp word ptr [esi], 0x2e2e", "jne 46f",
        &format!("mov eax, {tmp}"), "add eax, 2",
        "45:", "cmp edi, eax", "jbe 48f", "dec edi", "cmp byte ptr [edi], 0x5c", "jne 45b", "jmp 48f",
        "46:", "mov byte ptr [edi], 0x5c", "inc edi",
        "47:", "mov al, byte ptr [esi]", "mov byte ptr [edi], al", "inc esi", "inc edi", "dec ecx", "jnz 47b",
        "48:", "mov esi, edx", "jmp 40b",
        // The root's '\' where no component is left, then the length.
        "50:", &format!("mov eax, {tmp}"), "add eax, 2", "cmp edi, eax", "jne 51f", "mov byte ptr [edi], 0x5c",
        "inc edi",
        "51:", "mov byte ptr [edi], 0", &format!("sub edi, {tmp}"),
        &format!("cmp edi, {:#x}", file_browser::FOLDER_MAX), "ja 80f",
        &format!("mov esi, {tmp}"), "mov edi, ebx", "52:", "lodsb", "stosb", "test al, al", "jnz 52b",
        "90:", "mov eax, 1", "jmp 99f",
        "80:", "xor eax, eax",
        "99:", "add esp, 0x220", "pop ebp", "pop edi", "pop esi", "pop ebx", "ret 4",
    ])
}

/// The bytes of the game's folder and its NUL, each moved to [edi+i] (GetCurrentDirectoryA's).
pub fn game_folder_copy() -> Vec<String> {
    ini_file::GAME_FOLDER
        .iter()
        .chain(b"\0")
        .enumerate()
        .map(|(i, b)| format!("mov byte ptr [edi+{i}], {b:#x}"))
        .collect()
}

/// EnterCriticalSection for _lock's tests: on entering the lock-table lock (the C runtime's lock
/// 0x11), now and then (an odd result) it fills every empty entry of the lock table, as if other
/// threads had made their locks' critical sections meanwhile, so that _lock frees the one it
/// allocated.
pub fn lock_race(places: &Places) -> Guest {
    let table = places["_locktable"];
    g(1, rl(&[
        "push ecx", "push edx", "mov edx, dword ptr [esp+12]",
        &format!("cmp edx, dword ptr [{:#x}]", table + 4 * 0x11),
        "jne 5f", "test al, 1", "jz 5f", "xor ecx, ecx", "6:", &format!("cmp dword ptr [{table:#x}+ecx*4], 0"),
        "jne 7f", &format!("mov dword ptr [{table:#x}+ecx*4], eax"), "7:", "inc ecx", "cmp ecx, 0x30", "jb 6b", "5:",
        "pop edx", "pop ecx", "ret 4",
    ]))
}

fn registry_query(path: &[u8], done: i64) -> Vec<String> {
    let n = path.len() + 1;
    let mut out = l(&[
        "mov eax, dword ptr [esp+24]", "test eax, eax", &format!("jz {done}1f"), "mov dword ptr [eax], 1",
        &format!("{done}1:"), "xor ecx, ecx", "mov eax, dword ptr [esp+32]", "test eax, eax", &format!("jz {done}2f"),
        "mov ecx, dword ptr [eax]", &format!("mov dword ptr [eax], {n}"),
        &format!("{done}2:"), "xor eax, eax", "mov edi, dword ptr [esp+28]", "test edi, edi", "jz 9f",
        "mov eax, 234", &format!("cmp ecx, {n}"), "jb 9f",
    ]);
    for (i, b) in path.iter().chain(b"\0").enumerate() {
        out.push(format!("mov byte ptr [edi+{i}], {b:#x}"));
    }
    out.extend(l(&["xor eax, eax", "jmp 9f"]));
    out
}

/// The stubs of the registry as the HLE answers the game's reads of its folders: any key opens, as
/// the key's name (the relocated string the copies push), and Install_Path is the install root
/// under the key of Civilization III and Play the World's folder under any other, with
/// RegQueryValueExA's sizes and ERROR_MORE_DATA. Not logged: the hand-written folders ask the
/// platform.
pub fn registry_open(_places: &Places) -> Guest {
    g(5, l(&[
        "mov eax, dword ptr [esp+8]", "mov ecx, dword ptr [esp+20]", "mov dword ptr [ecx], eax", "xor eax, eax",
        "ret 20",
    ]))
    .unrecorded()
}

pub fn registry_query_value(places: &Places) -> Guest {
    let civ3 = places.get("registry_civ3_key").copied().unwrap_or(0);
    g(6, cat(&[
        &l(&["push esi", "push edi", &format!("cmp dword ptr [esp+12], {civ3:#x}"), "jne 8f"]),
        &registry_query(INSTALL_PATHS[0], 6),
        &l(&["8:"]),
        &registry_query(INSTALL_PATHS[1], 7),
        &l(&["9:", "pop edi", "pop esi", "ret 24"]),
    ]))
    .unrecorded()
}

pub fn registry_close(_places: &Places) -> Guest {
    g(1, l(&["xor eax, eax", "ret 4"])).unrecorded()
}

/// Code that allocates ecx bytes from the heap at HEAP into eax, zeroed if `zero`; 0 once ALLOC_LEFT
/// allocations have been made or for a single request larger than the heap. When a request fits in
/// the heap's size but passes HEAP_END, it reads HEAP_OVERFLOW so the driver fails the state instead
/// of wrapping to HEAP_START and reusing live memory. The byte before each block is 0, as a heap
/// header's last byte is (the slack after the block before, or the heap's HEAP_HEADER). It keeps
/// every register but eax, ecx, edx and the flags.
pub fn alloc(zero: bool) -> Vec<String> {
    alloc_inner(zero, false)
}

/// Like `alloc(false)` for `realloc`: `realloc(non_null, 0)` frees the block (clearing
/// `LAST_BLOCK` when it was top) and returns `0`; `realloc(top, size)` rewinds `HEAP` to
/// `top` so sequential growths reuse the block's space instead of exhausting the bump heap
/// quadratically while still observing `HEAP_END`.
pub fn realloc_alloc() -> Vec<String> {
    alloc_inner(false, true)
}

fn alloc_inner(zero: bool, reuse_last: bool) -> Vec<String> {
    let mut out = Vec::new();
    if reuse_last {
        out.extend(l(&[
            "test ecx, ecx", "jnz 7f",
            "mov eax, dword ptr [esp+4]", "test eax, eax", "jz 7f",
            &format!("cmp eax, dword ptr [{LAST_BLOCK:#x}]"), "jne 3f",
            &format!("mov dword ptr [{LAST_BLOCK:#x}], 0"), "jmp 3f",
            "7:",
        ]));
    }
    // A size above the heap's would wrap around the end.
    out.extend(l(&[
        &format!("cmp dword ptr [{ALLOC_LEFT:#x}], 0"), "je 3f", &format!("dec dword ptr [{ALLOC_LEFT:#x}]"),
        &format!("mov eax, dword ptr [{HEAP_END:#x}]"), &format!("sub eax, dword ptr [{HEAP_START:#x}]"), "sub eax, 8",
        "cmp ecx, eax",
        "ja 3f",
    ]));
    if reuse_last {
        out.extend(l(&[
            "mov eax, dword ptr [esp+4]", "test eax, eax", "jz 6f",
            &format!("cmp eax, dword ptr [{LAST_BLOCK:#x}]"), "jne 6f",
            &format!("mov dword ptr [{HEAP:#x}], eax"), "6:",
        ]));
    }
    out.extend(l(&[
        &format!("mov eax, dword ptr [{HEAP:#x}]"), "lea edx, [eax+ecx+8]", "and edx, -8",
        &format!("cmp edx, dword ptr [{HEAP_END:#x}]"), "jbe 5f", &format!("mov eax, dword ptr [{HEAP_OVERFLOW:#x}]"), "5:",
        &format!("mov dword ptr [{HEAP:#x}], edx"), "mov byte ptr [eax-1], 0",
        &format!("mov dword ptr [{LAST_BLOCK:#x}], eax"),
    ]));
    if zero {
        out.extend(l(&["push edi", "push eax", "mov edi, eax", "xor eax, eax", "rep stosb", "pop eax", "pop edi"]));
    }
    out.extend(l(&["jmp 4f", "3:", "xor eax, eax", "4:"]));
    out
}

/// Code that draws `n` numbers of the game's random number generator, as random_int and
/// random_step do (civ3/game/random.cpp): each a step of its state, whatever the limit. The
/// draws of a stubbed function that the tests run for real, so that later draws see the state
/// a game has. It keeps every register but the flags.
pub fn game_draws(n: usize) -> Vec<String> {
    let mut out = l(&["push edx", "mov edx, dword ptr [{game}+0x5c]"]);
    for _ in 0..n {
        out.extend(l(&["imul edx, edx, 0x41c64e6d", "add edx, 0x3039"]));
    }
    out.extend(l(&["mov dword ptr [{game}+0x5c], edx", "pop edx"]));
    out
}

/// Code that draws one number of the C runtime's rand (civ3/crt/rand.cpp): a step of its state
/// in the thread's data block, which the draw first makes where the thread has none, as _getptd
/// does (0x0064dc93: zeroed, _XcptActTab at 0x50 and a state of 1 from _initptd, the thread's id
/// and a handle of -1), so that the first rand after it finds the block a game has. A thread
/// without one has nothing failing (make_args' thread). It keeps every register but the flags.
pub fn rand_draw() -> Vec<String> {
    let mut out = l(&["push eax", "push ecx", "push edx", &format!("mov eax, dword ptr [{TLS:#x}]"), "test eax, eax", "jnz 71f",
        "mov ecx, 0x74"]);
    out.extend(alloc(true));
    out.extend(l(&[
        "test eax, eax", "jz 72f", &format!("mov dword ptr [{TLS:#x}], eax"), "mov dword ptr [eax+0x50], {_XcptActTab}",
        &format!("mov edx, dword ptr [{THREAD_ID:#x}]"), "mov dword ptr [eax], edx", "mov dword ptr [eax+4], -1",
        "mov dword ptr [eax+0x14], 1",
        "71:", "imul edx, dword ptr [eax+0x14], 0x343fd", "add edx, 0x269ec3", "mov dword ptr [eax+0x14], edx",
        "72:", "pop edx", "pop ecx", "pop eax",
    ]));
    out
}

/// The body of the AI's value of a tech, a player's method (player.h's tech_value, slot 0x54):
/// the queue's value, and the noise's two draws from the game's random numbers that the AI's
/// value (`ai`, [esp+8]) with `noise` ([esp+12]) outside a network game adds where the sum
/// before it is above 0 (civ3/game/player_ai.cpp, tech_value), which the queue's value's bit 0
/// says, as it answers the value.
pub fn tech_value() -> Vec<String> {
    cat(&[
        &rl(&["cmp byte ptr [esp+8], 0", "je 70f", "cmp byte ptr [esp+12], 0", "je 70f",
            "cmp dword ptr [{multiplayer_state}], 4", "je 70f", "cmp dword ptr [{multiplayer_state}], 5", "je 70f",
            "test al, 1", "jz 70f"]),
        &game_draws(2),
        &l(&["70:", "ret 12"]),
    ])
}

/// Code that puts in eax the copy of the function whose game entry is the dword at [esp+at], from
/// POINTED_TABLE, or 0 if the table has none.
pub fn pointed_copy(at: i64) -> Vec<String> {
    l(&[
        &format!("mov eax, dword ptr [esp+{at:#x}]"), &format!("mov edx, dword ptr [{POINTED_TABLE:#x}]"),
        "test edx, edx", "jz 2f", "1:", "cmp dword ptr [edx], 0", "je 2f", "cmp dword ptr [edx], eax", "je 3f",
        "add edx, 8", "jmp 1b", "2:", "xor eax, eax", "jmp 4f", "3:", "mov eax, dword ptr [edx+4]", "4:",
    ])
}

// A result that is -1 (for an odd value of the queue's, so that searches go on about half the time)
// or a player's index: one of the first four with bit 9, as world::player_object's mostly are, so that
// they meet, else of the first eight.
pub static OWNER: LazyLock<Vec<String>> = LazyLock::new(|| {
    l(&[
        "test al, 1", "jz 5f", "or eax, -1", "jmp 7f", "5:", "shr eax, 1", "test eax, 0x100", "jz 6f", "and eax, 3",
        "jmp 7f", "6:", "and eax, 7", "7:",
    ])
});

// The flag that a city's bombard destroyed nothing ([esp+4] points to it), from bit 9 of the result in
// eax, which it keeps.
pub static NONE_DESTROYED: LazyLock<Vec<String>> = LazyLock::new(|| {
    l(&[
        "mov ecx, dword ptr [esp+4]", "test ecx, ecx", "jz 5f", "push eax", "shr eax, 9", "and al, 1",
        "mov byte ptr [ecx], al", "pop eax", "5:",
    ])
});

// The code that clears the bytes below the array iterators' stubs before each call (STUB_FRAME). It
// keeps every register but eax, ecx, edi and the flags.
pub static CLEAR_BELOW: LazyLock<Vec<String>> = LazyLock::new(|| {
    l(&[
        &format!("lea edi, [esp-{STUB_FRAME:#x}]"), &format!("mov ecx, {STUB_FRAME:#x}"), "xor eax, eax", "rep stosb",
    ])
});

/// The stubs of the autosaves' formatters of a date: after the result, a or b at the end of the string the
/// first argument points to, by `bit` (code that sets al's lowest bit and keeps edi). eax is the result.
pub fn date_format(bit: &[&str]) -> Vec<String> {
    cat(&[
        &l(&["push edi", "push eax"]),
        &l(bit),
        &l(&[
            "mov edi, dword ptr [esp+12]", "6:", "cmp byte ptr [edi], 0", "je 7f",
            "inc edi", "jmp 6b", "7:", "and al, 1", "add al, 0x61", "mov byte ptr [edi], al",
            "mov byte ptr [edi+1], 0", "pop eax", "pop edi", "ret",
        ]),
    ])
}

// Whether the player backed out of a new game (game_set_up, main_menu_new_game), by the queue's result, at most
// as many more times as GAME_QUIT_MARK says.
pub static BACKS_OUT: LazyLock<Vec<String>> = LazyLock::new(|| {
    rl(&[
        "push edx", &format!("mov edx, dword ptr [{GAME_QUIT_MARK:#x}]"), &format!("sub edx, {GAME_QUIT_MAGIC:#x}"),
        "cmp edx, 8", "ja 9f", "test al, al", "jz 9f", "test edx, edx", "jz 8f",
        &format!("dec dword ptr [{GAME_QUIT_MARK:#x}]"), "jmp 9f", "8:", "xor eax, eax", "9:", "pop edx", "ret",
    ])
});

/// Code that copies the text at esi+src to ecx+dst, at most 0x3f bytes and its NUL, keeping every register
/// but eax and the flags.
pub fn pedia_text(src: i64, dst: i64) -> Vec<String> {
    l(&[
        "push esi", "push edi", &format!("lea esi, [esi+{src:#x}]"), &format!("lea edi, [ecx+{dst}]"), "push ecx",
        "mov ecx, 0x3f", "81:", "mov al, byte ptr [esi]", "mov byte ptr [edi], al", "test al, al", "jz 82f", "inc esi",
        "inc edi", "dec ecx", "jnz 81b", "mov byte ptr [edi], 0", "82:", "pop ecx", "pop edi", "pop esi",
    ])
}

// A context menu's items' texts, which the stubs hash into MENU_TEXT_HASH as they are added, as the call log has
// only their address.
pub static MENU_TEXT: LazyLock<Vec<String>> = LazyLock::new(|| {
    l(&[
        "push eax", "push ecx", "push edx", "push esi", "mov esi, dword ptr [esp+24]",
        &format!("mov edx, dword ptr [{MENU_TEXT_HASH:#x}]"), "2:", "movzx ecx, byte ptr [esi]", "test ecx, ecx",
        "jz 3f", "imul edx, edx, 31", "add edx, ecx", "inc esi", "jmp 2b", "3:",
        &format!("mov dword ptr [{MENU_TEXT_HASH:#x}], edx"), "pop esi", "pop edx", "pop ecx", "pop eax",
    ])
});

// A loaded deferred image copies successfully (0), or rejects an absent destination (0x10) or DC (3).
pub static LOADED_IMAGE_COPY: LazyLock<Vec<String>> = LazyLock::new(|| {
    l(&[
        "mov eax, dword ptr [esp+4]", "test eax, eax", "jz 1f",
        "cmp dword ptr [eax+4], 0", "jz 2f", "xor eax, eax", "jmp 3f",
        "1:", "mov eax, 0x10", "jmp 3f", "2:", "mov eax, 3", "3:",
    ])
});

/// `RESULT` then a line, four times, each result stored at [edi+4*k] (CoCreateGuid's GUID).
pub fn four_results() -> Vec<String> {
    let mut out = Vec::new();
    for k in 0..4 {
        out.extend_from_slice(&RESULT);
        out.push(format!("mov dword ptr [edi+{}], eax", 4 * k));
    }
    out
}

/// The vbtables that popup_construct's stub writes for its choices' list, and the list's pointers to them.
pub fn popup_vbtables() -> Vec<String> {
    use civ3_gen::harness::{M32, SLOT_CHOICES_VBTABLES};
    let mut out = Vec::new();
    for (n, (at, table)) in crate::marks::ui::CHOICES_VBTABLES.iter().enumerate() {
        let n = n as i64;
        for (k, v) in table.iter().enumerate() {
            out.push(format!("mov dword ptr [{:#x}], {:#x}", SLOT_CHOICES_VBTABLES + 12 * n + 4 * k as i64, v & M32));
        }
        out.push(format!("mov dword ptr [ecx+{:#x}], {:#x}", 0x1468 + at, SLOT_CHOICES_VBTABLES + 12 * n));
    }
    out
}
