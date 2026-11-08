//! The file system's state: an in-memory one that the stubs of the Win32 file
//! functions run on (their half is `civ3_gen_stubs::files_stubs`, with the file
//! system's description), and the C runtime's state over it (the "stdio world":
//! the low-level handle table, the streams and the files they are open on), for
//! the C runtime's file functions (civ3/crt/osfhandle.cpp, lowio.cpp, stdbuf.cpp,
//! stdio.cpp).

use crate::cx::Places;
use crate::world::{fill_random, pick_cum, put_le, write_random, write_words};
use civ3_gen::harness::GenError;
use civ3_gen::layout::Layout;
use civ3_gen::pyrandom::Random;
use civ3_gen::state::{M32, Sparse, State};
use civ3_gen_stubs::files_stubs::*;
use std::borrow::Cow;
use std::sync::OnceLock;

/// The names the world's files take, and others that no file has. Some differ only
/// in case, which the stubs tell apart.
pub const FILE_NAMES: [&[u8]; 12] = [
    b"a", b"b.txt", b"B.TXT", b"save.sav", b"Rules.bic", b"x y.biq", b"long name 12.ab", b"dir", b"Saves", b"t.tmp",
    b"conquests.biq", b"c",
];
pub const OTHER_NAMES: [&[u8]; 5] = [b"none", b"z.zz", b"", b"a name too long for it", b"A"];

// The C runtime's ioinfo entries and their osfile bits.
pub const IOINFO_SIZE: i64 = 0x24;
pub const IOINFO_BLOCK: i64 = 32;
pub const IOINFO_OSFILE: i64 = 4;
pub const IOINFO_PIPECH: i64 = 5;
pub const IOINFO_LOCKINIT: i64 = 8;
pub const FOPEN: i64 = 0x01;
pub const FEOFLAG: i64 = 0x02;
pub const FCRLF: i64 = 0x04;
pub const FPIPE: i64 = 0x08;
pub const FNOINHERIT: i64 = 0x10;
pub const FAPPEND: i64 = 0x20;
pub const FDEV: i64 = 0x40;
pub const FTEXT: i64 = 0x80;
pub const PIOINFO_ENTRIES: i64 = 64;
// The streams: FILE's fields, the size of a stream beyond _iob (with its lock)
// and the flags.
pub const FILE_STRUCT: i64 = 0x20;
pub const FILEX: i64 = 0x38;
pub const S_PTR: i64 = 0;
pub const S_CNT: i64 = 4;
pub const S_BASE: i64 = 8;
pub const S_FLAG: i64 = 0xC;
pub const S_FILE: i64 = 0x10;
pub const S_CHARBUF: i64 = 0x14;
pub const S_BUFSIZ: i64 = 0x18;
pub const S_TMPFNAME: i64 = 0x1C;
pub const IOREAD: i64 = 0x1;
pub const IOWRT: i64 = 0x2;
pub const IONBF: i64 = 0x4;
pub const IOMYBUF: i64 = 0x8;
pub const IOEOF: i64 = 0x10;
pub const IOERR: i64 = 0x20;
pub const IOSTRG: i64 = 0x40;
pub const IORW: i64 = 0x80;
pub const IOYOURBUF: i64 = 0x100;
pub const IOSETVBUF: i64 = 0x400;
pub const IOFLRTN: i64 = 0x1000;
pub const IOCTRLZ: i64 = 0x2000;
pub const IOCOMMIT: i64 = 0x4000;
pub const IOB_ENTRIES: i64 = 20;
// The C runtime's lock table: its entries, those with a critical section in its
// data (_mtinitlocks': 1, 9, 0xd and 0x11) and a critical section's size.
pub const LOCKS: i64 = 0x30;
pub const STATIC_LOCKS: [i64; 4] = [1, 9, 0xD, 0x11];
pub const CRITICAL_SECTION: i64 = 0x18;
pub const BUFSIZ: i64 = 0x1000;
/// The large files' capacity, beyond the C runtime's buffer.
pub const BIG_FILE: i64 = 0x1400;
/// Every file's capacity in a roomy world (make_world), as a disk has room for a
/// whole scenario's sections (scenario_file.py's writer).
pub const ROOMY_CAP: i64 = 0x4000;

/// The profile table's keys. The autosave reads Max Autosaves, the new-game setup's
/// reader and writer the keys from Difficulty on (an array's first and last among
/// them), the start-up Language.
pub const PROFILE_KEYS: [&[u8]; 15] = [
    b"KeepRes", b"Prefs Format", b"Video Mode", b"Speed", b"Last Name", b"Bits", b"Max Autosaves", b"Difficulty",
    b"Top Menu", b"Faction0", b"Preferences", b"CustomLeaderName", b"WorldSeedName", b"ActualCiv30", b"Language",
];
/// Values that the preferences' atoi reads otherwise than a plain parse would
/// (white space, signs, letters after the digits, numbers past 32 bits) or not at
/// all, and that the text reader's field reads otherwise than atoi (a comma, its
/// prefixes, bits past 32).
pub const PROFILE_VALUES: [&[u8]; 20] = [
    b"1", b"2", b"0", b"12abc", b"  -7", b"\t+5", b"4294967296", b"2147483648", b"-2147483649", b"abc", b"", b"-",
    &[b'x'; (PROFILE_VALUE - 1) as usize], b"0x1F", b"0b1011", b"0d42", b"12,34", &[b'1'; 33], b" 5 ", b"0101,1",
];

/// The new-game setup (civ3/include/civ3/game/game.h): its size.
pub const NEW_GAME_SIZE: i64 = 0x264;
/// Its texts' offsets and sizes, the custom names' and the seed's name's.
pub const NEW_GAME_TEXTS: [(i64, i64); 6] = [(0xe4, 0x20), (0x104, 0x18), (0x11c, 0x28), (0x144, 0x28), (0x16c, 0x28), (0x1bc, 10)];
/// A world setting as the set-up's screen chooses it (0 to 3, the last random), or
/// now and then as a preferences file edited by hand has it, which the new game's
/// start clamps (main_menu_new_game).
pub const WORLD_SETTING: &[i64] = &[1, 0, 2, 3, 1, 0, 2, 3, 1, 0, 2, 3, -1, 6];
/// The set-up's numbers that the preferences keep, by their places, each the default
/// (civ3/game/prefs.cpp's keys) or others its screens choose; the factions' and the
/// final civilizations' (0x10, 0x1e4) apart.
pub const NEW_GAME_NUMBERS: [(i64, &[i64]); 42] = [
    (0x000, &[1, 0, 2, 3]), (0x004, &[0x0198A7FE, 0x0198A7FC, 0x01000000]), (0x008, &[0, 1, 3, 5, 7]),
    (0x00C, &[0x000481DF, 0x000481DE, 0x00048000]), (0x08C, &[540, 200, 0]), (0x090, &[50000, 10000]),
    (0x094, &[1, 3]), (0x098, &[20000, 10000]), (0x09C, &[100000, 50000]), (0x0A0, &[66, 50]), (0x0A4, &[66, 50]),
    (0x0A8, &[10, 5]), (0x0AC, &[10, 5]), (0x0B0, &[5, 2]), (0x0B4, &[100, 50]), (0x0B8, &[25, 10]),
    (0x0BC, &[1000, 500]), (0x0C4, &[2, 0, 4]), (0x0C8, &[127, 0, 64]), (0x0CC, &[127, 0, 64]), (0x0D0, &[127, 0, 64]),
    (0x0D4, &[0x0001AE80, 0]), (0x0D8, &[0, 0x41]), (0x0DC, &[0x18, 0]), (0x0E0, &[0, 0x6]), (0x194, &[0, 1]),
    (0x19C, WORLD_SETTING), (0x1A0, &[1, 0, 2, 3, 4, 1, 0, 2, 3, 4, -1, 7]), (0x1A4, WORLD_SETTING),
    (0x1A8, WORLD_SETTING), (0x1AC, WORLD_SETTING), (0x1B0, WORLD_SETTING), (0x1B4, &[2, 0, 4, 5]),
    (0x1B8, &[0, 12345, 0x7FFFFFFF]),
    (0x1C8, &[1, 0, 2]), (0x1CC, &[1, 0, 4]), (0x1D0, &[1, 0, 2]), (0x1D4, &[1, 0, 2]), (0x1D8, &[1, 0, 2]),
    (0x1DC, &[1, 0, 2]), (0x1E0, &[2, 0, 5]), (0x260, &[0, 1, 0x80000002]),
];

/// `to_bytes(4, "little")` into the file system's bytes.
#[inline]
fn put32(fs: &mut [u8], at: i64, v: i64) {
    put_le(fs, at, v, 4);
}

/// A directory search under way at handle record `h` of `fs`, as _findfirst leaves
/// it (or at its end).
pub fn search(rng: &mut Random, fs: &mut [u8], h: i64) {
    const PATTERNS: [&[u8]; 6] = [b"*", b"*.*", b"?", b"*t*", b"b*", b"x"];
    let pattern = rng.choice(&PATTERNS);
    put32(fs, h + H_KIND, 2);
    put32(fs, h + H_NEXT, rng.randrange_to(NFILES + 1));
    let at = (h + H_PATTERN) as usize;
    fs[at..at + pattern.len()].copy_from_slice(pattern);
}

/// One state's stdio world, as the argument kinds pick from it.
#[derive(Default)]
pub struct World {
    /// The profile table's keys.
    pub profile: Vec<&'static [u8]>,
    /// The preferences' value buffer.
    pub prefs_text: i64,
    pub fs: i64,
    /// Name, attributes, size.
    pub files: Vec<(Cow<'static, [u8]>, i64, i64)>,
    /// The files' data, size and capacity.
    pub records: Vec<(i64, i64, i64)>,
    pub open_fhs: Vec<i64>,
    pub closed_fhs: Vec<i64>,
    pub nhandle: i64,
    /// In use.
    pub streams: Vec<i64>,
    /// In use for reading (_IOREAD).
    pub read_streams: Vec<i64>,
    /// In use without a buffer yet, which _getbuf allocates.
    pub unbuffered: Vec<i64>,
    pub idle_streams: Vec<i64>,
    /// _iob's.
    pub iob_streams: Vec<i64>,
    /// stdin, stdout and stderr.
    pub std_streams: Vec<i64>,
    /// __piob's entries.
    pub table: Vec<i64>,
    /// _iob's place, whose streams are there whatever __piob holds.
    pub iob: i64,
    /// Directory searches, some at their end.
    pub find_handles: Vec<i64>,
    /// The handle table's first free record.
    pub free_handle: i64,
    /// __pioinfo's blocks of ioinfo entries, by fh >> 5.
    pub pioinfo: Vec<i64>,
    /// The SYSTEMTIME of the time now, in UTC.
    pub now: [u8; 16],
    /// The files' FILETIMEs.
    pub times: Vec<u64>,
}

pub const TEXT_CHARS: &[u8; 12] = b"abcdefXYZ 01";
pub const TEXT_ENDINGS: [&[u8]; 6] = [b"\r\n", b"\n", b"\r", b" ", b"\x1a", b"\r\r\n"];
/// TEXT_ENDINGS' weights (8, 5, 2, 4, 1, 1), accumulated.
const TEXT_CUM: [f64; 6] = [8.0, 13.0, 15.0, 19.0, 20.0, 21.0];

/// Contents of a file or a buffer: words and the bytes the C runtime's text mode
/// treats apart, mostly as lines ending in CR LF or LF, with a lone CR and a Ctrl-Z
/// now and then; or now and then any bytes. Appended to `out`.
pub fn text_bytes_into(rng: &mut Random, n: usize, out: &mut Vec<u8>) {
    if rng.random() < 0.2 {
        rng.randbytes_into(n, out);
        return;
    }
    let start = out.len();
    out.reserve(n + 32);
    while out.len() - start < n {
        // Characters as rng.choice(TEXT_CHARS) picks them, from the same numbers:
        // each the one the top 4 bits of the generator's next 32-bit number pick,
        // until they are below 12.
        let mut m = rng.randrange(1, 24);
        while m != 0 {
            let top = rng.getrandbits(4) as usize;
            if top < TEXT_CHARS.len() {
                out.push(TEXT_CHARS[top]);
                m -= 1;
            }
        }
        out.extend_from_slice(TEXT_ENDINGS[pick_cum(rng, &TEXT_CUM)]);
    }
    out.truncate(start + n);
}

/// `text_bytes`.
pub fn text_bytes(rng: &mut Random, n: usize) -> Vec<u8> {
    let mut out = Vec::new();
    text_bytes_into(rng, n, &mut out);
    out
}

pub fn file_size(rng: &mut Random, cap: i64) -> i64 {
    let r = rng.random();
    if r < 0.15 {
        return 0;
    }
    if r < 0.3 {
        return rng.randrange(1, 8);
    }
    if r < 0.5 && cap > BUFSIZ + 2 {
        return BUFSIZ + rng.randrange(-2, 3);
    }
    if r < 0.6 {
        return cap;
    }
    rng.randrange_to(cap + 1)
}

/// A disk text read ending on CR, with LF, another byte or EOF next.
pub fn text_read_boundary(rng: &mut Random, lay: &mut Layout, st: &mut State, w: &World, fh: i64, case: i64) -> Result<i64, GenError> {
    const CASES: [(&[u8], i64); 6] = [(b"\r\n", 1), (b"a\r\n", 2), (b"\rX", 1), (b"a\rX", 2), (b"a\r", 2), (b"\r", 1)];
    let (payload, count) = CASES[case.rem_euclid(6) as usize];
    let n = payload.len() as i64;
    let data = lay.place(rng, n, 0)?;
    st.write(data, payload);
    for (off, value) in [(F_ATTR, ATTR_NORMAL), (F_DATA, data), (F_SIZE, n), (F_CAP, n), (F_TYPE, TYPE_DISK), (F_SIZE_HIGH, 0)] {
        st.write_le(w.fs + off, value, 4);
    }
    for (off, value) in [(H_FILE, w.fs), (H_POS, 0), (H_ACCESS, GENERIC_READ), (H_KIND, 1)] {
        st.write_le(w.fs + FS_HANDLES + off, value, 4);
    }
    st.write_le(w.fs + FS_FAIL, M32, 4);
    let entry = w.pioinfo[(fh >> 5) as usize] + IOINFO_SIZE * (fh & 31);
    st.write_le(entry, HANDLE_BASE, 4);
    st.write(entry + IOINFO_OSFILE, &[(FOPEN | FTEXT) as u8, 10]);
    Ok(count)
}

/// A file system of one file (the first record), for the tests whose world has a
/// file the engine's mapped file maps (flc.py, pcx.py): its name (cut where a
/// record's ends, so that a longer one is found by no path), its bytes and size,
/// whether it is there, and whether its mapping or its view fails. Its records'
/// places are the file system's place plus F_NAME, F_ATTR, F_SIZE and F_DATA.
pub fn one_file(name: &[u8], data: i64, size: i64, exists: bool, map_fails: bool, view_fails: bool) -> [u8; FS_SIZE as usize] {
    let mut fs = [0u8; FS_SIZE as usize];
    let n = name.len().min(NAME_MAX as usize - 1);
    fs[F_NAME as usize..F_NAME as usize + n].copy_from_slice(&name[..n]);
    let fields = [
        (F_ATTR, if exists { ATTR_NORMAL } else { 0 }),
        (F_SIZE, size),
        (F_DATA, data),
        (F_CAP, 1 << 24),
        (F_TYPE, TYPE_DISK),
        (FS_MAP_FAIL, map_fails as i64),
        (FS_VIEW_FAIL, view_fails as i64),
    ];
    for (off, v) in fields {
        put32(&mut fs, off, v);
    }
    fs
}

/// A file system and the C runtime's handle table and streams over it, written to
/// the state; `lay` places them in the data region, `places` are the named globals'
/// places (_iob, __pioinfo, _nhandle, __piob and _nstream). Without `streams` the
/// stream globals are left alone; without `large` every file is small, for a test
/// whose heap needs the room; with `roomy` each has ROOMY_CAP bytes of room, in a
/// block of its own (the tests of WIDE_KINDS, gen_overrides.py).
pub fn make_world(rng: &mut Random, lay: &mut Layout, st: &mut State, places: &Places, streams: bool, large: bool, roomy: bool) -> Result<World, GenError> {
    const NF: usize = NFILES as usize;
    let mut w = World::default();
    // Two files large enough for reads and writes across the C runtime's buffer,
    // the others small, so that writes fill some up. Their data is one placement,
    // as the region has little room to spare. Of each file's room the state writes
    // its contents, as far as its size: a read stops there, and a write past it
    // fills the gap with zeros.
    let mut caps = [0i64; NF];
    for c in &mut caps[..2] {
        *c = if large { BIG_FILE } else { rng.choice(&[0x100, 0x200]) };
    }
    for c in &mut caps[2..] {
        *c = rng.choice(&[0x10, 0x80, 0x100, 0x200]);
    }
    rng.shuffle(&mut caps);
    let blob = if roomy { 0 } else { lay.place(rng, caps.iter().sum(), 0)? };
    w.fs = lay.place(rng, FS_SIZE, 0)?;
    let mut fs_bytes = [0u8; FS_SIZE as usize];
    let fs = &mut fs_bytes[..];
    let names = rng.sample_indices(FILE_NAMES.len(), NF);
    w.files.reserve_exact(NF);
    w.records.reserve_exact(NF);
    let mut blob_at = blob;
    let mut text = Vec::new();
    for i in 0..NF {
        let r = rng.random();
        let attr = if r < 0.3 {
            0
        } else if r < 0.37 {
            ATTR_DIRECTORY
        } else {
            rng.choice(&[ATTR_NORMAL, ATTR_ARCHIVE | ATTR_READONLY])
        };
        let size = if attr != 0 && attr & ATTR_DIRECTORY == 0 { file_size(rng, caps[i]) } else { 0 };
        let cap = if roomy { ROOMY_CAP } else { caps[i] };
        let data = if roomy { lay.place(rng, cap, 0)? } else { blob_at };
        blob_at += caps[i];
        if size != 0 {
            text.clear();
            text_bytes_into(rng, size as usize, &mut text);
            st.write(data, &text);
        }
        let name = FILE_NAMES[names[i]];
        let rec = i as i64 * FILE_SIZE;
        fs[(rec + F_NAME) as usize..(rec + F_NAME) as usize + name.len()].copy_from_slice(name);
        for (off, v) in [(F_ATTR, attr), (F_SIZE, size), (F_DATA, data), (F_CAP, cap), (F_TYPE, TYPE_DISK)] {
            put32(fs, rec + off, v);
        }
        for off in [F_CTIME, F_ATIME, F_MTIME] {
            let t = filetime(rng);
            let at = (rec + off) as usize;
            fs[at..at + 8].copy_from_slice(&t.to_le_bytes());
        }
        // What only the find data shows: a size of 4 GiB or more.
        if rng.random() < 0.05 {
            put32(fs, rec + F_SIZE_HIGH, rng.randrange(1, 4));
        }
        w.files.push((Cow::Borrowed(name), attr, size));
        w.records.push((data, size, cap));
    }
    w.now = time_zone(rng, fs);
    let keys = rng.sample_indices(PROFILE_KEYS.len(), NPROFILE as usize);
    let mut keys: [&'static [u8]; NPROFILE as usize] = std::array::from_fn(|k| PROFILE_KEYS[keys[k]]);
    // The format mostly among them, which the string reader asks for, as the table
    // has fewer entries than keys.
    if !keys.contains(&&b"Prefs Format"[..]) && rng.random() < 0.6 {
        keys[rng.randrange_to(NPROFILE) as usize] = b"Prefs Format";
    }
    w.profile.reserve_exact(keys.len());
    for (i, key) in keys.into_iter().enumerate() {
        if rng.random() < 0.3 {
            continue;
        }
        let at = (FS_PROFILE + i as i64 * PROFILE_ENTRY) as usize;
        // The format that has the string reader ask the file, mostly, and the one
        // after which the setup's top menu is one more.
        let r = rng.random();
        let value: &[u8] = if key != b"Prefs Format" || r >= 0.8 {
            rng.choice(&PROFILE_VALUES)
        } else if r < 0.6 {
            b"2"
        } else {
            b"1"
        };
        fs[at..at + key.len()].copy_from_slice(key);
        let v = at + PROFILE_KEY as usize;
        fs[v..v + value.len()].copy_from_slice(value);
        w.profile.push(key);
    }
    w.times = file_times(fs).to_vec();
    // Directory searches under way, as _findfirst leaves them.
    let mut handles = 0;
    for _ in 0..rng.choice(&[0, 1, 2]) {
        search(rng, fs, FS_HANDLES + handles * HANDLE_SIZE);
        w.find_handles.push(HANDLE_BASE + handles);
        handles += 1;
    }
    w.free_handle = handles;
    if rng.random() < 0.15 {
        put32(fs, FS_FAIL, rng.randrange(1, 5));
        put32(fs, FS_FAIL_ERROR, rng.choice(&FAIL_ERRORS));
    }
    // The handle table: a block of 32 entries, or two, with entries free, open on a
    // file of the file system (now and then on another handle) or neither, with the
    // osfile bits mostly as _sopen sets them. Now and then every entry is open, so
    // that _alloc_osfhnd makes a new block, or all 64 blocks are (the same blocks
    // over and over), so that it finds none.
    let blocks = if rng.random() < 0.8 { 1 } else { 2 };
    let r = rng.random();
    let full = r < 0.1;
    let every = r < 0.03;
    let mut pioinfo = [0i64; PIOINFO_ENTRIES as usize];
    let table = lay.place(rng, blocks * IOINFO_SIZE * IOINFO_BLOCK, 0)?;
    // The files that handles can be open on.
    let mut plain = [0usize; NF];
    let mut nplain = 0;
    for (i, (_, attr, _)) in w.files.iter().enumerate() {
        if *attr != 0 && attr & ATTR_DIRECTORY == 0 {
            plain[nplain] = i;
            nplain += 1;
        }
    }
    let plain = &plain[..nplain];
    w.open_fhs.reserve(IOINFO_BLOCK as usize);
    w.closed_fhs.reserve(IOINFO_BLOCK as usize);
    for b in 0..blocks {
        // Every byte of an entry is set: its fields, the padding before the lock's
        // flag, so that they are one run of the state's writes, and the lock.
        let mut block = [0u8; (IOINFO_SIZE * IOINFO_BLOCK) as usize];
        for k in 0..IOINFO_BLOCK {
            let fh = b * IOINFO_BLOCK + k;
            let mut r = rng.random();
            let e = k * IOINFO_SIZE;
            if full {
                r = 0.5;
            }
            // A closed entry as _close and _free_osfhnd leave it, and as a new
            // block's entries start: no handle and no flags.
            let (osfhnd, osfile);
            if r < 0.5 {
                osfhnd = M32;
                osfile = 0;
                w.closed_fhs.push(fh);
            } else {
                osfhnd = if rng.random() < 0.9 {
                    open_handle(rng, &w.files, plain, w.fs, fs, &mut handles)
                } else {
                    rng.getrandbits(32)
                };
                let mut bits = FOPEN;
                const OSFILE: [(i64, f64); 7] = [(FTEXT, 0.5), (FAPPEND, 0.15), (FEOFLAG, 0.1), (FCRLF, 0.1), (FDEV, 0.05), (FPIPE, 0.05), (FNOINHERIT, 0.1)];
                for (bit, p) in OSFILE {
                    if rng.random() < p {
                        bits |= bit;
                    }
                }
                osfile = bits;
                w.open_fhs.push(fh);
            }
            put32(&mut block, e, osfhnd);
            block[(e + IOINFO_OSFILE) as usize] = osfile as u8;
            block[(e + IOINFO_PIPECH) as usize] = if rng.random() < 0.8 { 10 } else { rng.randrange_to(256) as u8 };
            put32(&mut block, e + IOINFO_LOCKINIT, rng.choice(&[0, 1]));
            // Its lock, a critical section the first lock initialises, which holds
            // what the heap held in the block _ioinit allocated, or the section's:
            // the state's own random bytes.
            fill_random(rng, &mut block[(e + IOINFO_LOCKINIT + 4) as usize..(e + IOINFO_SIZE) as usize]);
        }
        pioinfo[b as usize] = table + b * block.len() as i64;
        st.write(pioinfo[b as usize], &block);
    }
    if every {
        for b in 0..PIOINFO_ENTRIES {
            pioinfo[b as usize] = pioinfo[b.rem_euclid(blocks) as usize];
        }
    }
    w.pioinfo = pioinfo.to_vec();
    w.nhandle = (if every { PIOINFO_ENTRIES } else { blocks }) * IOINFO_BLOCK;
    write_words(st, places["__pioinfo"], &pioinfo);
    st.write_le(places["_nhandle"], w.nhandle, 4);
    st.write(w.fs, fs);
    st.write_le(FS_PTR, w.fs, 4);
    // The C runtime's time zone, which __tzset has set up from ZONE (0 seconds from
    // UTC, no daylight saving).
    st.write_le(places["tzset_done"], 1, 4);
    st.write(places["_timezone"], &[0; 4]);
    st.write(places["_daylight"], &[0; 4]);
    // The lock table: its static locks with their critical sections, as the C
    // runtime's data has them, and the others, the handles' and the streams', made
    // already, sharing one, as the stubs keep nothing in a critical section and the
    // region has little room to spare. A lock not made yet has _lock allocate it,
    // under the lock-table lock, which it would take again without end were that
    // not there; its failure ends the process (_amsg_exit), which _lock's own tests
    // have.
    let made = lay.place(rng, CRITICAL_SECTION, 0)?;
    let mut locks = [made; LOCKS as usize];
    for i in STATIC_LOCKS {
        locks[i as usize] = lay.place(rng, CRITICAL_SECTION, 0)?;
    }
    write_words(st, places["_locktable"], &locks);
    if streams {
        make_streams(rng, lay, st, places, &mut w)?;
    }
    Ok(w)
}

/// The handle records the handle table's open entries hold: fills one and gives its
/// handle.
fn open_handle(rng: &mut Random, files: &[(Cow<'static, [u8]>, i64, i64)], plain: &[usize], fsa: i64, fs: &mut [u8], handles: &mut i64) -> i64 {
    // Half the handles at most, so that opening files works.
    if *handles == NHANDLES / 2 || plain.is_empty() {
        return rng.getrandbits(32);
    }
    let i = rng.choice(plain);
    let access = rng.choice(&[GENERIC_READ, GENERIC_WRITE, GENERIC_READ | GENERIC_WRITE]);
    let size = files[i].2;
    let any = rng.randrange_to(size + 8);
    let pos = [0, size, any][pick_cum(rng, &[8.0, 11.0, 20.0])];
    let h = FS_HANDLES + *handles * HANDLE_SIZE;
    for (off, v) in [(H_FILE, fsa + i as i64 * FILE_SIZE), (H_POS, pos), (H_ACCESS, access), (H_KIND, 1)] {
        put32(fs, h + off, v);
    }
    *handles += 1;
    HANDLE_BASE + *handles - 1
}

/// The FILETIMEs of the files' three times.
fn file_times(fs: &[u8]) -> [u64; 3 * NFILES as usize] {
    let mut times = [0; 3 * NFILES as usize];
    for i in 0..NFILES {
        for (k, off) in [F_CTIME, F_ATIME, F_MTIME].into_iter().enumerate() {
            let at = (i * FILE_SIZE + off) as usize;
            times[3 * i as usize + k] = u64::from_le_bytes(fs[at..at + 8].try_into().unwrap());
        }
    }
    times
}

/// _iob's 20 streams and __piob's table of _nstream pointers to them and to streams
/// beyond them (with their locks), some in use: on an open handle of the world,
/// reading, writing or both, with a buffer of their own, of the program's or none,
/// and part of it read or written. The others are as _getstream or fclose leave
/// them: no count, the pointer at the buffer's start (none, or the one-byte buffer
/// in the stream) and the handle -1 or the one that the stream was open on.
pub fn make_streams(rng: &mut Random, lay: &mut Layout, st: &mut State, places: &Places, w: &mut World) -> Result<(), GenError> {
    let iob_at = places["_iob"];
    w.iob = iob_at;
    let nstream = if rng.random() < 0.97 { IOB_ENTRIES + rng.choice(&[0, 4, 12]) } else { rng.choice(&[0, 3]) };
    let mut table = Vec::with_capacity(nstream as usize);
    let mut own_buffers = 0;
    // _iob's entries that hold no stream are zeros, as the C runtime's data has them.
    let mut iob = Sparse::new((IOB_ENTRIES * FILE_STRUCT) as usize);
    let made = (nstream.min(IOB_ENTRIES) * FILE_STRUCT) as usize;
    let zeros = [0u8; (IOB_ENTRIES * FILE_STRUCT) as usize];
    iob.put(made, &zeros[made..]);
    w.iob_streams.reserve_exact(IOB_ENTRIES as usize);
    let mut text = Vec::new();
    for i in 0..nstream {
        let a;
        if i < IOB_ENTRIES {
            a = iob_at + i * FILE_STRUCT;
            w.iob_streams.push(a);
            if i < 3 {
                w.std_streams.push(a);
            }
            if rng.random() < 0.02 {
                table.push(0);
                iob.put((i * FILE_STRUCT) as usize, &[0; FILE_STRUCT as usize]);
                continue;
            }
        } else if rng.random() < 0.5 {
            table.push(0);
            continue;
        } else {
            a = lay.place(rng, FILEX, 0)?;
        }
        table.push(a);
        let mut extra = (i >= IOB_ENTRIES).then(|| Sparse::new(FILEX as usize));
        let (f, at) = match &mut extra {
            Some(x) => (x, 0),
            None => (&mut iob, i * FILE_STRUCT),
        };
        let mut flag = 0;
        if rng.random() < 0.6 {
            let mut mode = rng.choice(&[IOREAD, IOWRT, IORW, IORW | IOREAD, IORW | IOWRT]);
            if rng.random() < 0.03 {
                mode = 0;
            }
            flag = mode;
            const FLAGS: [(i64, f64); 7] = [(IOEOF, 0.1), (IOERR, 0.1), (IOSTRG, 0.03), (IOSETVBUF, 0.05), (IOFLRTN, 0.05), (IOCTRLZ, 0.05), (IOCOMMIT, 0.1)];
            for (bit, p) in FLAGS {
                if rng.random() < p {
                    flag |= bit;
                }
            }
            let r = rng.random();
            let size;
            if r < 0.4 && own_buffers < 2 {
                // The C runtime's own buffer, now and then of fseek's small size.
                own_buffers += 1;
                flag |= IOMYBUF;
                size = if rng.random() < 0.8 { BUFSIZ } else { 0x200 };
            } else if r < 0.55 {
                flag |= IOYOURBUF;
                size = rng.choice(&[0x10, 0x200]);
            } else if r < 0.65 {
                flag |= IONBF;
                size = 2;
            } else {
                size = 0;
            }
            let base = if size == 0 {
                0
            } else if flag & IONBF != 0 {
                a + S_CHARBUF
            } else {
                lay.place(rng, size, 0)?
            };
            let used = if size != 0 { rng.randrange_to(size + 1) } else { 0 };
            let cnt = if flag & IOREAD != 0 && size != 0 {
                rng.randrange_to(size - used + 1)
            } else if flag & IOWRT != 0 {
                size - used
            } else {
                0
            };
            // Of the buffer the bytes that a read or ftell can reach: from its start
            // those read or written, and those left to read.
            let reach = size.min((used + if flag & IOREAD != 0 { cnt } else { 0 }).max(0));
            if reach != 0 && flag & IONBF == 0 {
                text.clear();
                text_bytes_into(rng, reach as usize, &mut text);
                st.write(base, &text);
            }
            let fh = if !w.open_fhs.is_empty() { rng.choice(&w.open_fhs) } else { M32 };
            let tmpfname = if rng.random() < 0.9 { 0 } else { lay.place(rng, 8, 0)? };
            let ptr = if size != 0 { base + used } else { 0 };
            for (off, v) in [(S_PTR, ptr), (S_CNT, cnt), (S_BASE, base), (S_FILE, fh), (S_BUFSIZ, size), (S_TMPFNAME, tmpfname)] {
                f.put_u32((at + off) as usize, v & M32);
            }
            w.streams.push(a);
            if size == 0 {
                w.unbuffered.push(a);
            }
            if flag & IOREAD != 0 {
                w.read_streams.push(a);
            }
        } else {
            // Its last handle stays in the table, open again or not.
            let base = if rng.random() < 0.2 { a + S_CHARBUF } else { 0 };
            let fh = if rng.random() < 0.5 {
                M32
            } else {
                let (o, c) = (w.open_fhs.len(), w.closed_fhs.len());
                let k = rng.randbelow((o + c + 1) as u64) as usize;
                if k < o {
                    w.open_fhs[k]
                } else if k < o + c {
                    w.closed_fhs[k - o]
                } else {
                    M32
                }
            };
            let bufsiz = if base != 0 { 2 } else { rng.choice(&[0, BUFSIZ]) };
            for (off, v) in [(S_PTR, base), (S_CNT, 0), (S_BASE, base), (S_FILE, fh), (S_BUFSIZ, bufsiz), (S_TMPFNAME, 0)] {
                f.put_u32((at + off) as usize, v & M32);
            }
            w.idle_streams.push(a);
        }
        f.put_u32((at + S_FLAG) as usize, flag);
        // Its one-byte buffer (and the padding after it), which holds the last byte
        // an unbuffered stream moved: the state's own.
        let mut charbuf = [0u8; 4];
        fill_random(rng, &mut charbuf);
        f.put((at + S_CHARBUF) as usize, &charbuf);
        if let Some(x) = &extra {
            st.write_sparse(a, x);
        }
    }
    st.write_sparse(iob_at, &iob);
    let piob = lay.place(rng, 4 * nstream, 0)?;
    write_words(st, piob, &table);
    w.table = table;
    st.write_le(places["__piob"], piob, 4);
    st.write_le(places["_nstream"], nstream, 4);
    Ok(())
}

/// The running totals of read_stream's and write_stream's buffers' weights.
const READ_CUM: [f64; 6] = [2.0, 4.0, 5.0, 6.0, 8.0, 10.0];
const WRITE_CUM: [f64; 6] = [3.0, 6.0, 7.0, 8.0, 9.0, 10.0];

/// A stream that reads a file of `data` from its start, for the readers of a file's
/// records (biq.py, rules.py, sections.py): one of the world's files rewritten to
/// hold it, with bytes after its size that a read must not reach, opened for
/// reading through the last handle record and an entry of the handle table's first
/// block, with the stream's buffer not made yet, the C runtime's own (of fseek's
/// small size, in room for the whole of it), the program's or none. No ReadFile
/// fails: the reads' errors are the C runtime's tests'. With `other`, a stream of
/// write_stream's open beside it (gen_overrides' streams of a copy), it is on
/// another file, handle record and entry.
pub fn read_stream(rng: &mut Random, lay: &mut Layout, st: &mut State, w: &World, data: &[u8], other: Option<i64>) -> Result<i64, GenError> {
    const BUFFERS: [(i64, i64); 6] = [(IOREAD, 0), (IOREAD | IOMYBUF, 0x200), (IOREAD | IOYOURBUF, 0x200), (IOREAD | IOYOURBUF, 0x40), (IOREAD | IOYOURBUF, 0x13), (IOREAD | IONBF, 2)];
    let i = rng.randrange_to(NFILES);
    let n = data.len() as i64;
    let blob = lay.place(rng, n + 0x10, 0)?;
    if !data.is_empty() {
        st.write(blob, data);
    }
    let cap = n + rng.choice(&[0, 0x10]);
    let fh = game_file(rng, st, w, i, blob, n, cap, 0, GENERIC_READ, other);
    let (flag, size) = BUFFERS[pick_cum(rng, &READ_CUM)];
    let a = lay.place(rng, FILEX, 0)?;
    // The C runtime's own buffer is _getbuf's BUFSIZ bytes, of which the size fseek
    // leaves is a part: the first _filbuf after it gives the buffer its whole size
    // back, and the next fills all of it.
    let room = if flag & IOMYBUF != 0 { BUFSIZ } else { size };
    let base = if size == 0 {
        0
    } else if flag & IONBF != 0 {
        a + S_CHARBUF
    } else {
        lay.place(rng, room, 0)?
    };
    write_stream_record(st, a, base, 0, base, flag, fh, size);
    Ok(a)
}

/// A FILE's fields, but its one-byte buffer: the runs of a Sparse of them.
#[allow(clippy::too_many_arguments)]
fn write_stream_record(st: &mut State, a: i64, ptr: i64, cnt: i64, base: i64, flag: i64, fh: i64, bufsiz: i64) {
    let mut head = [0u8; S_CHARBUF as usize];
    for (off, v) in [(S_PTR, ptr), (S_CNT, cnt), (S_BASE, base), (S_FLAG, flag), (S_FILE, fh)] {
        put32(&mut head, off, v);
    }
    st.write(a, &head);
    let mut tail = [0u8; 8];
    put32(&mut tail, 0, bufsiz);
    st.write(a + S_BUFSIZ, &tail);
}

/// A stream that writes a file, as the game's writers of a scenario's or a save's
/// records get it (fopen's "wb", then the records before theirs): one of the world's
/// files rewritten, empty or holding what was written before, at its end, opened for
/// writing through the last handle record and an entry of the handle table's first
/// block, with the stream's buffer not made yet (nothing written to it yet), the C
/// runtime's own (of fseek's small size, as the region has little room to spare) or
/// the program's, part full, or none. Its file has room for what a record writes
/// (ROOMY_CAP with `roomy`, the tests of gen_overrides.WIDE_KINDS), or now and then
/// little, as a full disk leaves it. No WriteFile fails otherwise: the writes' errors
/// are the C runtime's tests'.
pub fn write_stream(rng: &mut Random, lay: &mut Layout, st: &mut State, w: &World, roomy: bool) -> Result<i64, GenError> {
    const BUFFERS: [(i64, i64); 6] = [(IOWRT, 0), (IOWRT | IOMYBUF, 0x200), (IOWRT | IOYOURBUF, 0x200), (IOWRT | IOYOURBUF, 0x40), (IOWRT | IOYOURBUF, 0x13), (IOWRT | IONBF, 2)];
    let i = rng.randrange_to(NFILES);
    // A full disk, which the writers do not check for: the C runtime's writes fail
    // and set the stream's error.
    let cap = if rng.random() < 0.05 {
        rng.choice(&[0, 0x10, 0x40])
    } else if roomy {
        ROOMY_CAP
    } else {
        0x1000
    };
    let blob = lay.place(rng, cap.max(4), 0)?;
    let any = rng.randrange(1, 0x40);
    let size = cap.min(rng.choice(&[0, 0, any]));
    if size != 0 {
        write_random(rng, st, blob, size as usize);
    }
    let fh = game_file(rng, st, w, i, blob, size, cap, size, GENERIC_WRITE, None);
    let (flag, bufsiz) = BUFFERS[pick_cum(rng, &WRITE_CUM)];
    let a = lay.place(rng, FILEX, 0)?;
    let base = if bufsiz == 0 {
        0
    } else if flag & IONBF != 0 {
        a + S_CHARBUF
    } else {
        lay.place(rng, bufsiz, 0)?
    };
    // What the buffer holds of the bytes written before, not flushed yet; a buffer
    // is made by the first write, which leaves a count of what is left of it.
    let used = if bufsiz != 0 && flag & IONBF == 0 && rng.random() < 0.6 { rng.randrange_to(bufsiz) } else { 0 };
    if used != 0 {
        write_random(rng, st, base, used as usize);
    }
    let cnt = if used != 0 { bufsiz - used } else { 0 };
    write_stream_record(st, a, base + used, cnt, base, flag, fh, bufsiz);
    Ok(a)
}

/// The world's file i rewritten to hold `size` bytes of `cap` at `blob`, open at
/// `pos` with `access` through the last handle record and an entry of the handle
/// table's first block, whose index it returns (read_stream, write_stream); beside
/// the stream `other` (one of those), through the record before the last, on another
/// file and entry.
#[allow(clippy::too_many_arguments)]
fn game_file(rng: &mut Random, st: &mut State, w: &World, i: i64, blob: i64, size: i64, cap: i64, pos: i64, access: i64, other: Option<i64>) -> i64 {
    let mut i = i;
    let mut taken = -1;
    if let Some(other) = other {
        taken = st_read32(st, other + S_FILE);
        let of = st_file_of(st, w, taken);
        i = (of + 1 + rng.randrange_to(NFILES - 1)).rem_euclid(NFILES);
    }
    let mut rec = [0u8; FILE_SIZE as usize];
    rec[F_NAME as usize..F_NAME as usize + 6].copy_from_slice(b"r.biq\0");
    for (off, v) in [(F_ATTR, ATTR_ARCHIVE), (F_SIZE, size), (F_DATA, blob), (F_CAP, cap), (F_TYPE, TYPE_DISK)] {
        put32(&mut rec, off, v);
    }
    st.write(w.fs + i * FILE_SIZE, &rec);
    let h = if other.is_none() { NHANDLES - 1 } else { NHANDLES - 2 };
    let mut hrec = [0u8; HANDLE_SIZE as usize];
    for (off, v) in [(H_FILE, w.fs + i * FILE_SIZE), (H_POS, pos), (H_ACCESS, access), (H_KIND, 1)] {
        put32(&mut hrec, off, v);
    }
    st.write(w.fs + FS_HANDLES + h * HANDLE_SIZE, &hrec);
    st.write(w.fs + FS_FAIL, &[0; 4]);
    let mut fh = rng.randrange_to(IOINFO_BLOCK);
    if other.is_some() && fh == taken {
        fh = (fh + 1).rem_euclid(IOINFO_BLOCK);
    }
    // A Sparse of its handle, flags and pipe byte, and its lock's flag.
    let entry = w.pioinfo[0] + fh * IOINFO_SIZE;
    let mut head = [0u8; 6];
    put32(&mut head, 0, HANDLE_BASE + h);
    head[IOINFO_OSFILE as usize] = FOPEN as u8;
    head[IOINFO_PIPECH as usize] = 10;
    let lock = rng.choice(&[0, 1]);
    st.write(entry, &head);
    st.write_le(entry + IOINFO_LOCKINIT, lock, 4);
    fh
}

/// The dword at `a` of the state's last writes there.
pub fn st_read32(st: &mut State, a: i64) -> i64 {
    match st.read_word32(a) {
        Some(v) => v,
        None => panic!("the state does not write {a:#x}"),
    }
}

/// The index of the world's file that a game stream's entry fh is open on (through
/// its handle record).
pub fn st_file_of(st: &mut State, w: &World, fh: i64) -> i64 {
    let h = st_read32(st, w.pioinfo[0] + fh * IOINFO_SIZE) - HANDLE_BASE;
    (st_read32(st, w.fs + FS_HANDLES + h * HANDLE_SIZE + H_FILE) - w.fs).div_euclid(FILE_SIZE)
}

/// A time zone as GetTimeZoneInformation gives it: the bias in minutes, the standard
/// and daylight names, the dates the changes are on (SYSTEMTIMEs: year, month, day of
/// the week, the week of the month from 1 to 5, the last, hour) and their biases.
pub struct Zone {
    pub bias: i64,
    pub std_name: &'static str,
    pub std_date: Option<[i64; 8]>,
    pub std_bias: i64,
    pub dst_name: &'static str,
    pub dst_date: Option<[i64; 8]>,
    pub dst_bias: i64,
}

/// The HLE's time zone in deterministic mode, which the golden master plays in: UTC,
/// without daylight saving. The C runtime's time zone is set up from it already
/// (make_world), as the platform's directory search gives times in UTC.
pub const ZONE: Zone = Zone {
    bias: 0,
    std_name: "Coordinated Universal Time",
    std_date: None,
    std_bias: 0,
    dst_name: "Coordinated Universal Time",
    dst_date: None,
    dst_bias: 0,
};
pub const TIME_ZONE_UNKNOWN: i64 = 0;

/// A SYSTEMTIME: year, month, day of the week, day, hour, minute, second, ms.
pub fn systemtime(fields: [i64; 8]) -> [u8; 16] {
    let mut out = [0; 16];
    for (k, v) in fields.into_iter().enumerate() {
        out[2 * k..2 * k + 2].copy_from_slice(&(v as u16).to_le_bytes());
    }
    out
}

/// A TIME_ZONE_INFORMATION of `zone`.
pub fn tzi_bytes(zone: &Zone) -> [u8; TZI_SIZE as usize] {
    let mut tzi = [0u8; TZI_SIZE as usize];
    put32(&mut tzi, 0, zone.bias & M32);
    for (at, name) in [(4usize, zone.std_name), (0x58, zone.dst_name)] {
        // At most 62 bytes of the UTF-16, as its field keeps a NUL.
        for (k, u) in name.encode_utf16().take(31).enumerate() {
            tzi[at + 2 * k..at + 2 * k + 2].copy_from_slice(&u.to_le_bytes());
        }
    }
    for (at, date) in [(0x44usize, zone.std_date), (0x98, zone.dst_date)] {
        if let Some(d) = date {
            tzi[at..at + 16].copy_from_slice(&systemtime(d));
        }
    }
    put32(&mut tzi, 0x54, zone.std_bias & M32);
    put32(&mut tzi, 0xA8, zone.dst_bias & M32);
    tzi
}

/// The file system's time zone (ZONE), FileTimeToSystemTime's table (the SYSTEMTIMEs
/// of the files' times, and of random ones) and the time now. Returns the time now's
/// SYSTEMTIME.
pub fn time_zone(rng: &mut Random, fs: &mut [u8]) -> [u8; 16] {
    static TZI: OnceLock<[u8; TZI_SIZE as usize]> = OnceLock::new();
    fs[FS_BIAS as usize..FS_BIAS as usize + 8].fill(0);
    put32(fs, FS_TZ_ID, TIME_ZONE_UNKNOWN);
    fs[FS_TZI as usize..(FS_TZI + TZI_SIZE) as usize].copy_from_slice(TZI.get_or_init(|| tzi_bytes(&ZONE)));
    let files = file_times(fs);
    let mut times = [0u64; NTIMES as usize];
    times[..files.len()].copy_from_slice(&files);
    let mut k = files.len();
    for t in EDGE_TIMES {
        times[k] = t;
        k += 1;
    }
    for t in &mut times[k..] {
        *t = filetime(rng);
    }
    for (k, t) in times.into_iter().enumerate() {
        let at = FS_TIMES as usize + k * TIME_ENTRY as usize;
        let entry = &mut fs[at..at + TIME_ENTRY as usize];
        match system_time(t) {
            Some(st) => {
                entry[..8].copy_from_slice(&t.to_le_bytes());
                entry[8..].copy_from_slice(&st);
            }
            // Never matches: the stub refuses the time.
            None => {
                entry[..8].copy_from_slice(&(1u64 << 63 | t).to_le_bytes());
                entry[8..].fill(0);
            }
        }
    }
    let now = rng.randrange(TIME_LOW, TIME_HIGH) as u64;
    let utc = system_time(now).expect("a time of 1980 to 2037");
    fs[FS_NOW as usize..FS_NOW as usize + 16].copy_from_slice(&utc);
    fs[FS_NOW_LOCAL as usize..FS_NOW_LOCAL as usize + 16].copy_from_slice(&utc);
    utc
}

/// FileTimeToSystemTime's SYSTEMTIME of the FILETIME t, or None for one it refuses
/// (and those past what Python's dates hold: past the year 9999).
pub fn system_time(t: u64) -> Option<[u8; 16]> {
    // The days from 1601-01-01 to 9999-12-31 (date.max.toordinal() less
    // date(1601, 1, 1).toordinal()).
    const MAX_DAYS: u64 = 3652059 - 584389;
    if t >= 1 << 63 {
        return None;
    }
    let micros = t / 10;
    let days = micros / 86_400_000_000;
    if days > MAX_DAYS {
        return None;
    }
    let secs = (micros / 1_000_000) % 86_400;
    // 1601 starts a cycle of 400 years, and was a Monday.
    let mut left = days;
    let n400 = left / 146097;
    left %= 146097;
    let n100 = (left / 36524).min(3);
    left -= n100 * 36524;
    let n4 = left / 1461;
    left %= 1461;
    let n1 = (left / 365).min(3);
    left -= n1 * 365;
    let year = 1601 + 400 * n400 + 100 * n100 + 4 * n4 + n1;
    let leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    let lengths = [31, if leap { 29 } else { 28 }, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31];
    let mut month = 0;
    while left >= lengths[month] {
        left -= lengths[month];
        month += 1;
    }
    let dow = (days % 7 + 1) % 7;
    Some(systemtime([
        year as i64,
        month as i64 + 1,
        dow as i64,
        left as i64 + 1,
        (secs / 3600) as i64,
        (secs / 60 % 60) as i64,
        (secs % 60) as i64,
        (t / 10_000 % 1000) as i64,
    ]))
}

// FILETIMEs at the ends of what a time_t holds: around 1970-01-01, the wrap past
// 2038-01-19 03:14:07 and the end of 2038.
const SECOND: u64 = 10_000_000;
const TO_1970: u64 = 11_644_473_600;
pub const EDGE_TIMES: [u64; 6] = [
    TO_1970 * SECOND - 1,
    TO_1970 * SECOND,
    (TO_1970 + 0x7FFFFFFF) * SECOND,
    (TO_1970 + 0x80000000) * SECOND,
    (TO_1970 + 2177452799) * SECOND + 9_999_999,
    (TO_1970 + 2177452800) * SECOND,
];
/// Between 1980 and 2037.
const TIME_LOW: i64 = 0x01A8E79FE1D58000;
const TIME_HIGH: i64 = 0x01DB3B0A0C3F8000;

/// A FILETIME between 1980 and 2037, now and then 0, one of EDGE_TIMES or any.
pub fn filetime(rng: &mut Random) -> u64 {
    let r = rng.random();
    if r < 0.05 {
        return 0;
    }
    if r < 0.1 {
        return rng.getrandbits_u64(64);
    }
    if r < 0.15 {
        return rng.choice(&EDGE_TIMES);
    }
    rng.randrange(TIME_LOW, TIME_HIGH) as u64
}
