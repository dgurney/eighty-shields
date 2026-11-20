//! The overrides suite's test of the engine's text files, search path and mapped files
//! (civ3/engine/files.cpp): the overrides that overrides.toml marks `test = "text"`.
//!
//! The text reader reads its files through the C runtime's streams, and finds them along the
//! search path; the mapped file maps them. The originals do so through Windows' file functions,
//! the hand-written ones through the platform's file API. Random states of the functions' arguments
//! would open no file, so the test builds a world: the file system of gen-world's files (whose stubs of
//! CreateFileA, ReadFile, CreateFileMappingA, MapViewOfFile and the others the originals run on, and
//! the platform's file API in the tester, tools/tester/platform/file.cpp, the hand-written functions) with
//! the test's files, their bytes in the BIG region; the C runtime's handle table and streams, all
//! free; the search path's folders and the key indexes; text readers and mapped files; and stubs of
//! its own of FindFirstFileA and FindClose (marks::text), which compare whole paths, as the search
//! path needs, as the platform's attributes do.
//!
//! Each state is a script of calls that a driver runs: the reader's constructor, open, read_line and
//! close, the global reader's thunks, the search path's find and fopen, the mapped file's constructor,
//! destructor, open, create and close, and writes of dwords between them. After each call it notes the
//! result (as much of eax as its `returns` gives: none of the mapped file's close's and destructor's,
//! which no caller reads) and hashes of the
//! object the call worked on and of the reader's line; a read_all reads lines until read_line returns
//! null. The states are:
//! - every text file of the installs, with their scenarios', each content once, each a test of its
//!   own: read whole through the global reader, then its keys (#KEY lines) looked up out of order with
//!   a few lines read after each, the first and the last among them, a key it lacks, and its keys again
//!   through a reader of the stack;
//! - files made for the edge cases: keys in other case, keys that are prefixes of others, a key on the
//!   last line without a newline, keys with white space around them or after the `#`, duplicate keys,
//!   empty and blank lines (whose trimming reads the bytes before the line), lines of 0x1fe bytes and
//!   longer, which fgets splits, Ctrl-Z, lone CRs, NULs and bytes from 0x80 up; names with and without a
//!   dot, in other case, a prefix of the open file's, none, not found, found in each of the search
//!   path's folders or with a drive; the key indexes' offsets, also wrong ones; a read that fails short
//!   of the end; keys as long as their buffer holds; and the mapped file opened, not found, its mapping
//!   or view failing, opened again and closed twice, and made new, over a file, empty, past the file
//!   system's room and failing to be made.
//!
//! The comparisons are those of the rest of the suite: the hand-written functions and the recompiled
//! ones, each against the originals from the same states; the memory, which holds the
//! call log, the file system and the streams, and the frames below the driver.

use crate::common::*;
use crate::corpus;
use civ3_gen::gen_funcs::{copy_snippet, globals_init};
use civ3_gen::harness::*;
use civ3_gen::lines;
use civ3_gen::random::Random;
use civ3_gen::state::State;
use civ3_gen::util::OrdMap;
use civ3_gen_core::generate::import_slots;
use civ3_gen_core::make_args::{make_args, Spec};
use civ3_gen_core::registry::{Dedicated, Gen, Module};
use civ3_gen_stubs::consts::{ALLOC_LEFT, HEAP, HEAP_END, HEAP_START, LAST_BLOCK, TLS_FAILS};
use civ3_gen_stubs::files_stubs as f_;
use civ3_gen_stubs::guest::{g, l};
use civ3_gen_world::cx::Places;
use civ3_gen_world::files as w_;
use civ3_gen_world::objects::HEAP_HEADER;
use std::collections::HashMap;
use std::sync::Arc;

pub const NAMES: [&str; 22] = [
    "text_reader_construct", "text_reader_close", "text_reader_open", "text_reader_read_line", "text_open", "text_read_line", "search_path_find", "search_path_fopen", "mapped_file_open",
    "mapped_file_close", "mapped_file_construct", "mapped_file_destruct", "mapped_file_create", "string_strip_newline", "string_trim", "string_trim_end", "string_trim_start", "text_close",
    "text_read_line_pooled", "text_reader_read_line_pooled", "text_index_find", "text_index_lookup",
];
// The functions the driver calls; the reader calls the string functions, the key indexes' lookup and
// the pooled read.
const DRIVEN: [&str; 15] = [
    "text_reader_construct", "text_reader_close", "text_reader_open", "text_reader_read_line", "text_open", "text_read_line", "search_path_find", "search_path_fopen", "mapped_file_open",
    "mapped_file_close", "mapped_file_construct", "mapped_file_destruct", "mapped_file_create", "text_close", "text_read_line_pooled",
];

// The objects: a reader of the stack (as the game makes them), two mapped files, the readers' line and
// field buffers (with bytes before each, which trimming an empty line reads), the strings the script
// passes, the script, the file system, the C runtime's handle table and stream table, the key indexes'
// tables, and the files' bytes.
const READER: i64 = BIG + 0x100;
const MAPPED_A: i64 = BIG + 0x400;
const MAPPED_B: i64 = BIG + 0x420;
const BUFFER_SIZE: i64 = 0x200;
const LOCAL_LINE: i64 = BIG + 0x1000;
const LOCAL_FIELD: i64 = BIG + 0x1400;
const GLOBAL_LINE: i64 = BIG + 0x1800;
const GLOBAL_FIELD: i64 = BIG + 0x1C00;
const STRINGS: i64 = BIG + 0x2000;
const STRINGS_END: i64 = BIG + 0x8000;
const SCRIPT: i64 = BIG + 0x8000;
const SCRIPT_END: i64 = BIG + 0x10000;
const FS_AT: i64 = BIG + 0x10000;
const PIOINFO: i64 = BIG + 0x11000;
const PIOB: i64 = BIG + 0x11800;
const INDEX_TABLES: i64 = BIG + 0x12000; // 0x400 bytes each
// The string pool's buffer (text_buffer's arena), which the pooled reads fill.
const POOL: i64 = BIG + 0x13000;
const POOL_SIZE: i64 = 0x2000;
const FILES: i64 = BIG + 0x20000;
const READER_SIZE: i64 = 0x21c;
const MAPPED_SIZE: i64 = 0x14;
// The room of a record without a file, for one the mapped file makes.
const SPARE: i64 = 0x1000;

const INDEX_SIZE: i64 = 0x124;
const INDEXES: i64 = 4;

// The script: operations of OP_SIZE bytes, (op, object in ecx, three arguments, two areas whose bytes
// the note hashes, as address and size).
const OP_END: i64 = 0;
const OP_SET: i64 = 1;
const OP_CONSTRUCT: i64 = 2;
const OP_OPEN: i64 = 3;
const OP_READ: i64 = 4;
const OP_READ_ALL: i64 = 5;
const OP_CLOSE: i64 = 6;
const OP_GOPEN: i64 = 7;
const OP_GREAD: i64 = 8;
const OP_GREAD_ALL: i64 = 9;
const OP_FIND: i64 = 10;
const OP_FOPEN: i64 = 11;
const OP_MOPEN: i64 = 12;
const OP_MCLOSE: i64 = 13;
const OP_MCONSTRUCT: i64 = 14;
const OP_MDESTRUCT: i64 = 15;
const OP_MCREATE: i64 = 16;
const OP_GCLOSE: i64 = 17;
const OP_GPOOL: i64 = 18;
const OP_SIZE: i64 = 36;
const SCRIPT_MAX: i64 = (SCRIPT_END - SCRIPT) / OP_SIZE;

// The original's (translation blocks) and the lifted code's (seconds) limits: the largest files are read
// whole and searched many times.
const LIMITS: (i64, i64) = (0x80000000, 120);
// How many bytes the searches of a file of the installs go through, at most, in all: its keys are looked
// up while that allows.
const SEARCH_BUDGET: i64 = 6 << 20;

// The operations that call a function: the function, its stack arguments from the operation's, and
// whether it is cdecl (the driver pops them). The two read-alls go on while it returns non-zero, at most
// the first argument's number of times.
const CALLS: [(i64, &str, i64, bool); 17] = [
    (OP_CONSTRUCT, "text_reader_construct", 0, false),
    (OP_OPEN, "text_reader_open", 2, false),
    (OP_READ, "text_reader_read_line", 0, false),
    (OP_READ_ALL, "text_reader_read_line", 0, false),
    (OP_CLOSE, "text_reader_close", 0, false),
    (OP_GOPEN, "text_open", 2, true),
    (OP_GREAD, "text_read_line", 0, true),
    (OP_GREAD_ALL, "text_read_line", 0, true),
    (OP_FIND, "search_path_find", 1, true),
    (OP_FOPEN, "search_path_fopen", 2, true),
    (OP_MOPEN, "mapped_file_open", 2, false),
    (OP_MCLOSE, "mapped_file_close", 0, false),
    (OP_MCONSTRUCT, "mapped_file_construct", 0, false),
    (OP_MDESTRUCT, "mapped_file_destruct", 0, false),
    (OP_MCREATE, "mapped_file_create", 3, false),
    (OP_GCLOSE, "text_close", 0, true),
    (OP_GPOOL, "text_read_line_pooled", 0, true),
];
const REPEATS: [i64; 2] = [OP_READ_ALL, OP_GREAD_ALL];
const READS: [i64; 5] = [OP_READ, OP_READ_ALL, OP_GREAD, OP_GREAD_ALL, OP_GPOOL];

/// The driver at label `name`: it runs the script at SCRIPT, calling targets[fn] for the operations, and
/// notes each call (TEXT_note) with its index, its result, the hashes of the operation's two areas
/// (TEXT_hash) and of the ecx and edx it returned with the bits kept[fn], what the function keeps of them.
/// It returns the number of operations.
fn driver(name: &str, targets: &HashMap<&str, String>, kept: &HashMap<&str, (i64, i64, i64)>) -> Snip {
    let mut d = lines![
        format!("{name}:"),
        "push ebx",
        "push esi",
        "push edi",
        "push ebp",
        format!("mov esi, {SCRIPT:#x}"),
        "xor ebp, ebp",
        "10:",
        "mov eax, dword ptr [esi]",
        format!("cmp eax, {OP_END}"),
        "je 19f",
        format!("cmp eax, {OP_SET}"),
        "jne 11f",
        "mov ecx, dword ptr [esi+4]",
        "mov edx, dword ptr [esi+8]",
        "mov dword ptr [ecx], edx",
        "jmp 18f",
        "11:"
    ];
    for (op, f, nargs, cdecl) in CALLS {
        d.push(format!("cmp eax, {op}"));
        d.push(format!("jne {}f", 100 + op));
        // A read of a reader without a file (one whose open failed) would read through a null
        // stream: it is skipped, as if it read nothing.
        if READS.contains(&op) {
            d.extend(lines!["mov ecx, dword ptr [esi+4]", "xor eax, eax", "cmp dword ptr [ecx+0x210], eax", "je 17f"]);
        }
        for k in (0..nargs).rev() {
            d.push(format!("push dword ptr [esi+{}]", 8 + 4 * k));
        }
        d.push("mov ecx, dword ptr [esi+4]".to_owned());
        d.push(format!("call {}", targets[f]));
        mask_lines(&mut d, kept[f]);
        if cdecl && nargs != 0 {
            d.push(format!("add esp, {}", 4 * nargs));
        }
        d.push("jmp 17f".to_owned());
        d.push(format!("{}:", 100 + op));
    }
    d.extend(lines![
        "jmp 18f",
        "17:",
        "mov ebx, eax",
        "push edx",
        "push ecx",
        "push dword ptr [esi+32]",
        "push dword ptr [esi+28]",
        "call TEXT_hash",
        "add esp, 8",
        "mov edi, eax",
        "push dword ptr [esi+24]",
        "push dword ptr [esi+20]",
        "call TEXT_hash",
        "add esp, 8",
        "push edi",
        "push eax",
        "push ebx",
        "push ebp",
        "call TEXT_note",
        "add esp, 24",
        "mov eax, dword ptr [esi]"
    ]);
    for op in REPEATS {
        d.push(format!("cmp eax, {op}"));
        d.push("je 16f".to_owned());
    }
    d.extend(lines![
        "jmp 18f",
        "16:",
        "test ebx, ebx",
        "jz 18f",
        "dec dword ptr [esi+8]",
        "jz 18f",
        "inc ebp",
        "jmp 10b",
        "18:",
        format!("add esi, {OP_SIZE}"),
        "inc ebp",
        "jmp 10b",
        "19:",
        "mov eax, ebp",
        "pop ebp",
        "pop edi",
        "pop esi",
        "pop ebx",
        "ret"
    ]);
    Snippet::named(d, name).share()
}

// The states.

/// A string the script passes: placed, an address as it is, or none (0).
#[derive(Clone, Copy)]
enum S<'a> {
    Null,
    At(i64),
    T(&'a [u8]),
}
use S::{Null, T};

struct Script {
    ops: Vec<u8>,
    strings: Vec<u8>,
    reader: i64,
}

impl Script {
    fn new(global_reader: i64) -> Script {
        Script { ops: Vec::new(), strings: Vec::new(), reader: global_reader }
    }

    fn op(&mut self, code: i64, obj: i64, args: [i64; 3], watch: (i64, i64), line: (i64, i64)) -> &mut Script {
        push32(&mut self.ops, &[code, obj]);
        push32(&mut self.ops, &args);
        push32(&mut self.ops, &[watch.0, watch.1, line.0, line.1]);
        self
    }

    /// A string's address: the string placed, or an address as it is.
    fn s(&mut self, text: S) -> i64 {
        match text {
            Null => 0,
            S::At(a) => a,
            T(b) => {
                let at = STRINGS + self.strings.len() as i64;
                self.strings.extend_from_slice(b);
                self.strings.push(0);
                assert!(STRINGS + self.strings.len() as i64 <= STRINGS_END, "text: the script's strings do not fit");
                at
            }
        }
    }

    fn watch(&self, reader: i64) -> ((i64, i64), (i64, i64)) {
        let line = if reader == self.reader { GLOBAL_LINE } else { LOCAL_LINE };
        ((reader, READER_SIZE), (line, BUFFER_SIZE))
    }

    fn call(&mut self, code: i64, reader: i64, args: [i64; 3]) -> &mut Script {
        let (w, line) = self.watch(reader);
        self.op(code, reader, args, w, line)
    }

    fn set(&mut self, addr: i64, value: i64) -> &mut Script {
        self.op(OP_SET, addr, [value, 0, 0], (0, 0), (0, 0))
    }

    /// The constructor, then the buffers that init would allocate.
    fn construct(&mut self, reader: i64) -> &mut Script {
        let (line, fld) = if reader == self.reader { (GLOBAL_LINE, GLOBAL_FIELD) } else { (LOCAL_LINE, LOCAL_FIELD) };
        self.call(OP_CONSTRUCT, reader, [0; 3]);
        self.set(reader + 0x214, line).set(reader + 0x218, fld)
    }

    fn open(&mut self, reader: i64, name: S, key: S) -> &mut Script {
        let (a, b) = (self.s(name), self.s(key));
        self.call(OP_OPEN, reader, [a, b, 0])
    }

    fn read(&mut self, reader: i64, n: i64) -> &mut Script {
        for _ in 0..n {
            self.call(OP_READ, reader, [0; 3]);
        }
        self
    }

    fn read_all(&mut self, reader: i64, most: i64) -> &mut Script {
        self.call(OP_READ_ALL, reader, [most, 0, 0])
    }

    fn close(&mut self, reader: i64) -> &mut Script {
        self.call(OP_CLOSE, reader, [0; 3])
    }

    fn gopen(&mut self, name: S, key: S) -> &mut Script {
        let (a, b) = (self.s(name), self.s(key));
        self.call(OP_GOPEN, self.reader, [a, b, 0])
    }

    fn gread(&mut self, n: i64) -> &mut Script {
        for _ in 0..n {
            self.call(OP_GREAD, self.reader, [0; 3]);
        }
        self
    }

    fn gread_all(&mut self, most: i64) -> &mut Script {
        self.call(OP_GREAD_ALL, self.reader, [most, 0, 0])
    }

    fn gclose(&mut self) -> &mut Script {
        self.call(OP_GCLOSE, self.reader, [0; 3])
    }

    /// Lines copied into the string pool, as the label file's load reads them: only where the file
    /// has them, as it knows its count (a read at the end would copy from a null line).
    fn gpool(&mut self, n: i64) -> &mut Script {
        for _ in 0..n {
            self.op(OP_GPOOL, self.reader, [0; 3], (self.reader, READER_SIZE), (POOL, POOL_SIZE));
        }
        self
    }

    fn find(&mut self, name: S, buffer: i64) -> &mut Script {
        let a = self.s(name);
        self.op(OP_FIND, 0, [a, 0, 0], (buffer, 0x100), (0, 0))
    }

    fn fopen(&mut self, name: S, buffer: i64) -> &mut Script {
        let (a, b) = (self.s(name), self.s(T(b"rt")));
        self.op(OP_FOPEN, 0, [a, b, 0], (buffer, 0x100), (0, 0))
    }

    fn mopen(&mut self, mapped: i64, path: S, sequential: i64) -> &mut Script {
        let a = self.s(path);
        self.op(OP_MOPEN, mapped, [a, sequential, 0], (mapped, MAPPED_SIZE), (0, 0))
    }

    fn mclose(&mut self, mapped: i64) -> &mut Script {
        self.op(OP_MCLOSE, mapped, [0; 3], (mapped, MAPPED_SIZE), (0, 0))
    }

    fn mconstruct(&mut self, mapped: i64) -> &mut Script {
        self.op(OP_MCONSTRUCT, mapped, [0; 3], (mapped, MAPPED_SIZE), (0, 0))
    }

    fn mdestruct(&mut self, mapped: i64) -> &mut Script {
        self.op(OP_MDESTRUCT, mapped, [0; 3], (mapped, MAPPED_SIZE), (0, 0))
    }

    fn mcreate(&mut self, mapped: i64, path: S, size: i64, sequential: i64) -> &mut Script {
        let a = self.s(path);
        self.op(OP_MCREATE, mapped, [a, size, sequential], (mapped, MAPPED_SIZE), (0, 0))
    }

    fn bytes(&self) -> Vec<u8> {
        let n = self.ops.len() as i64 / OP_SIZE;
        assert!(n < SCRIPT_MAX, "text: a script of {n} operations is too long");
        let mut out = Vec::with_capacity(self.ops.len() + OP_SIZE as usize);
        out.extend_from_slice(&self.ops);
        out.resize(self.ops.len() + OP_SIZE as usize, 0);
        out
    }
}

/// A file of the file system: its name there (at most 15 bytes), its bytes, and its size.
#[derive(Clone)]
struct File {
    name: Vec<u8>,
    data: Input,
    size: i64,
}

fn file(name: &[u8], data: &[u8], size: usize) -> File {
    File { name: name.to_vec(), data: Input::of(data), size: size as i64 }
}

/// A state: its files, the search path's folders (search, base, last), the key indexes (a file's
/// name, as the index has it, and its keys' offsets and keys), the script, the bytes before the line
/// buffers, and whether reads fail (after how many, with which error), the mapping or the view fails,
/// and allocations fail.
struct Case {
    files: Vec<File>,
    strings: Vec<u8>,
    script: Vec<u8>,
    folders: [Vec<u8>; 3],
    indexes: Vec<(Vec<u8>, Vec<(i64, Vec<u8>)>)>,
    before: Vec<u8>,
    read_fails: (i64, i64),
    map_fails: bool,
    view_fails: bool,
    allocations: i64,
}

impl Case {
    fn new(files: Vec<File>, s: &Script) -> Case {
        Case {
            files,
            strings: s.strings.clone(),
            script: s.bytes(),
            folders: [Vec::new(), Vec::new(), Vec::new()],
            indexes: Vec::new(),
            before: b"x".to_vec(),
            read_fails: (0, 0),
            map_fails: false,
            view_fails: false,
            allocations: M32,
        }
    }
}

fn put(fs: &mut [u8], at: i64, v: i64) {
    fs[at as usize..at as usize + 4].copy_from_slice(&((v & M32) as u32).to_le_bytes());
}

/// The places a state's setup writes.
struct Pl {
    pioinfo: i64,
    nhandle: i64,
    iob: i64,
    piob: i64,
    nstream: i64,
    pctype: i64,
    search_buffer: i64,
    folders: [i64; 3],
    indexes: i64,
    text_buffer: i64,
    pool_vtable: i64,
    reader: i64,
    ctype: (i64, i64, Vec<u8>),
}

/// Writes `case`'s world into the state after make_args' (the thread, the heap, the call log).
fn setup(rng: &mut Random, st: &mut State, case: &Case, p: &Pl) {
    // The files, and the file system over them; no handle open, reads failing as the case says.
    let mut fs = vec![0u8; f_::FS_SIZE as usize];
    let mut at = FILES;
    for (i, f) in case.files.iter().enumerate() {
        f.data.write(st, at);
        let rec = i as i64 * f_::FILE_SIZE;
        let name = (rec + f_::F_NAME) as usize;
        fs[name..name + f.name.len()].copy_from_slice(&f.name);
        for (off, v) in [(f_::F_ATTR, f_::ATTR_ARCHIVE), (f_::F_SIZE, f.size), (f_::F_DATA, at), (f_::F_CAP, f.size), (f_::F_TYPE, f_::TYPE_DISK)] {
            put(&mut fs, rec + off, v);
        }
        at += (f.size + 0x1000) & !0xFFF;
    }
    // The other records hold no file, but room for one that is made.
    for i in case.files.len() as i64..f_::NFILES {
        put(&mut fs, i * f_::FILE_SIZE + f_::F_DATA, at);
        put(&mut fs, i * f_::FILE_SIZE + f_::F_CAP, SPARE);
        at += SPARE;
    }
    put(&mut fs, f_::FS_FAIL, case.read_fails.0);
    put(&mut fs, f_::FS_FAIL + 4, case.read_fails.1);
    put(&mut fs, f_::FS_MAP_FAIL, case.map_fails as i64);
    put(&mut fs, f_::FS_MAP_FAIL + 4, case.view_fails as i64);
    st.write(FS_AT, &fs);
    w32(st, f_::FS_PTR, &[FS_AT]);
    // The C runtime's handle table, a block of free entries, and its streams, _iob's, all free.
    let mut entry = vec![0u8; w_::IOINFO_SIZE as usize];
    entry[0..4].copy_from_slice(&(M32 as u32).to_le_bytes());
    entry[w_::IOINFO_PIPECH as usize] = 10;
    st.write(PIOINFO, &entry.repeat(w_::IOINFO_BLOCK as usize));
    let mut table = vec![0; w_::PIOINFO_ENTRIES as usize];
    table[0] = PIOINFO;
    w32(st, p.pioinfo, &table);
    w32(st, p.nhandle, &[w_::IOINFO_BLOCK]);
    st.write(p.iob, &vec![0; (w_::IOB_ENTRIES * w_::FILE_STRUCT) as usize]);
    let streams: Vec<i64> = (0..w_::IOB_ENTRIES).map(|i| p.iob + i * w_::FILE_STRUCT).collect();
    w32(st, PIOB, &streams);
    w32(st, p.piob, &[PIOB]);
    w32(st, p.nstream, &[w_::IOB_ENTRIES]);
    // The ctype table.
    let (value, table_at, table) = &p.ctype;
    w32(st, p.pctype, &[*value]);
    st.write(*table_at, table);
    // The search path.
    // The script watches the whole result buffer, including bytes past its string; in the game it
    // starts as a zero-initialized global.
    st.write(p.search_buffer, &[0; 0x100]);
    for (a, folder) in p.folders.iter().zip(&case.folders) {
        let mut text = folder.clone();
        text.push(0);
        st.write(*a, &text);
    }
    // The key indexes: a file's name, the number of keys and the arena whose buffer holds them,
    // [offset][key NUL] after each other.
    for k in 0..INDEXES {
        let idx = p.indexes + k * INDEX_SIZE;
        if let Some((name, keys)) = case.indexes.get(k as usize) {
            let table = INDEX_TABLES + 0x400 * k;
            let mut blob = Vec::new();
            for (off, key) in keys {
                blob.extend_from_slice(&((*off & M32) as u32).to_le_bytes());
                blob.extend_from_slice(key);
                blob.push(0);
            }
            st.write(table, &blob);
            let mut text = name.clone();
            text.push(0);
            st.write(idx + 4, &text);
            w32(st, idx + 0x108, &[keys.len() as i64]);
            w32(st, idx + 0x114, &[table]);
        } else {
            w32(st, idx + 0x108, &[0]);
        }
    }
    // The objects: a reader (at READER, the driver's fill) and mapped files in random states, the
    // global reader as its static constructor leaves it, and what is before the buffers, whose bytes
    // are the fill's.
    for m in [MAPPED_A, MAPPED_B] {
        let (a, b) = (rng.getrandbits(32), rng.getrandbits(32));
        w32(st, m, &[a, 0, M32, 0, b]);
    }
    // The string pool as the label file's load leaves it: an arena of its size (0xc320, of which the
    // lines written take the first POOL_SIZE bytes), holding "-Nil-" (string_pool_reset).
    w32(st, p.text_buffer, &[p.pool_vtable, 0, POOL, POOL + 6, 0xc320, 0xc320 - 6, 1]);
    let mut pool = vec![0u8; POOL_SIZE as usize];
    pool[..5].copy_from_slice(b"-Nil-");
    st.write(POOL, &pool);
    st.write(p.reader, &[0; READER_SIZE as usize]);
    w32(st, p.reader, &[rng.getrandbits(32)]);
    w32(st, p.reader + 0x214, &[GLOBAL_LINE, GLOBAL_FIELD]);
    // The local reader's bytes and the four buffers, which the note hashes whole, are the state's own
    // random bytes, where the code leaves them, so that the hashes are the state's, not the driver's
    // fill.
    let b = rng.randbytes(READER_SIZE as usize);
    st.write(READER, &b);
    let mut before = vec![0u8; 0x20];
    before.extend_from_slice(&case.before);
    let before = &before[before.len() - 0x20..];
    for buf in [LOCAL_LINE, LOCAL_FIELD, GLOBAL_LINE, GLOBAL_FIELD] {
        let b = rng.randbytes(BUFFER_SIZE as usize);
        st.write(buf, &b);
        st.write(buf - 0x20, before);
    }
    st.write(STRINGS, &case.strings);
    st.write(SCRIPT, &case.script);
    // Allocations work (but where the case says), and so does the thread's data block.
    // Place the heap in BIG right after FILES so large text cases have plenty of room.
    let heap = (at + HEAP_HEADER + 7) & !7;
    let heap_size = 0x40000;
    assert!(heap + heap_size <= BIG + BIG_SIZE, "text heap overflows BIG");
    w32(st, HEAP, &[heap]);
    w32(st, HEAP_START, &[heap]);
    w32(st, HEAP_END, &[heap + heap_size]);
    w32(st, LAST_BLOCK, &[0]);
    w32(st, ALLOC_LEFT, &[case.allocations]);
    w32(st, TLS_FAILS, &[0]);
}

// The files.

fn find_byte(data: &[u8], b: u8, from: usize, to: usize) -> Option<usize> {
    data[from..to.min(data.len())].iter().position(|x| *x == b).map(|k| from + k)
}

fn is_space(b: u8) -> bool {
    matches!(b, b' ' | b'\t' | b'\n' | 0x0b | 0x0c | b'\r')
}

/// The lines the reader reads of a file's bytes: the C runtime's text mode ends the file at a Ctrl-Z
/// and turns CR LF into LF; fgets reads up to 0x1fe bytes; the reader cuts the last LF and trims white
/// space.
fn text_lines(data: &[u8]) -> Vec<Vec<u8>> {
    let end = data.iter().position(|b| *b == 0x1a).unwrap_or(data.len());
    let mut text = Vec::with_capacity(end);
    for (k, b) in data[..end].iter().enumerate() {
        if !(*b == b'\r' && data[..end].get(k + 1) == Some(&b'\n')) {
            text.push(*b);
        }
    }
    let mut out = Vec::new();
    let mut pos = 0;
    while pos < text.len() {
        let stop = match find_byte(&text, b'\n', pos, pos + 0x1fe) {
            Some(e) => e + 1,
            None => (pos + 0x1fe).min(text.len()),
        };
        let line = &text[pos..stop];
        pos = stop;
        let line = &line[..line.iter().position(|b| *b == 0).unwrap_or(line.len())];
        let mut hi = line.len();
        while hi > 0 && line[hi - 1] == b'\n' {
            hi -= 1;
        }
        let line = &line[..hi];
        let lo = line.iter().position(|b| !is_space(*b)).unwrap_or(line.len());
        let hi = line.iter().rposition(|b| !is_space(*b)).map_or(lo, |k| k + 1);
        out.push(line[lo..hi].to_vec());
    }
    out
}

/// A text file of the installs, read whole, then searched for its keys out of order, a few lines read
/// after each, as its hash picks.
fn corpus_case(f: &corpus::Entry, dir: &std::path::Path, global_reader: i64) -> Case {
    let mut rng = Random::from_bytes(&f.sha1);
    let lines = text_lines(&f.data);
    // The keys of a file: its lines that are `#` and a key, whose key the reader's buffer holds; each
    // once.
    let mut seen = std::collections::HashSet::new();
    let keys: Vec<&[u8]> = lines.iter().filter(|ln| ln.first() == Some(&b'#') && ln.len() > 1 && ln.len() - 1 < 0x40).map(|ln| &ln[1..]).filter(|k| seen.insert(*k)).collect();
    let size = f.data.len() as i64;
    let mut s = Script::new(global_reader);
    let name: &[u8] = b"t\\x";
    s.construct(global_reader).gopen(T(name), Null).gread_all(lines.len() as i64 + 2);
    let budget = 4.max((keys.len() as i64).min(SEARCH_BUDGET / size.max(1)));
    let picked_rest = rng.sample(&keys, budget.min(keys.len() as i64) as usize);
    let mut picked: Vec<&[u8]> = Vec::with_capacity(picked_rest.len() + 2);
    if !keys.is_empty() {
        picked.push(keys[keys.len() - 1]);
        picked.push(keys[0]);
    }
    picked.extend(picked_rest);
    for k in &picked {
        let n = if rng.random() < 0.3 { T(name) } else { Null };
        s.gopen(n, T(k));
        let many = rng.randrange(0, 4);
        s.gread(many);
    }
    s.gopen(Null, T(b"NO SUCH KEY")).gread(1);
    // A reader of the stack, opened on a key at once.
    s.construct(READER);
    let with_dot = [name, b".txt"].concat();
    for k in picked.iter().take(3).copied().chain([&b"NO SUCH KEY"[..]]) {
        s.open(READER, T(&with_dot), T(k)).read(READER, 2);
    }
    s.close(READER).close(global_reader);
    let link: Arc<str> = Arc::from(dir.join(format!("{}.txt", f.hex())).to_str().unwrap());
    Case::new(vec![File { name: b"t\\x.txt".to_vec(), data: Input::File(link, f.data.clone()), size }], &s)
}

/// A file of keys and lines for the edge cases: keys in other case, keys that are prefixes of others,
/// duplicate keys, keys with white space around them, comments, blank lines, long lines, NULs and bytes
/// from 0x80 up.
fn edge_file(rng: &mut Random) -> Vec<u8> {
    let mut out = Vec::new();
    for part in [
        &b"; a comment\r\n"[..],
        b"#CITY\r\n",
        b"line one\r\n",
        b"  \t  spaced\t \r\n",
        b"#city_name\r\n",
        b"Rome\r\n",
        b"#CITY_NAME\r\n",
        b"Athens\r\n",
        b"\r\n",
        b"   \r\n",
        b"\t\r\n",
        b"  #INDENTED  \t\r\n",
        b"value\r\n",
        b"# SPACED\r\n",
        b"after\r\n",
        b"#KEY ; comment\r\n",
        b"#Mixed_Case\r\n",
        b"\xe9t\xe9\xa0\x85\r\n",
        b"with\0nul\r\n",
        b"lone\rcr\r\n",
        b"cr cr\r\r\n",
        b"#DUP\r\n",
        b"first\r\n",
        b"#DUP\r\n",
        b"second\r\n",
    ] {
        out.extend_from_slice(part);
    }
    for (c, n, tail) in [(b'x', 0x1fd, &b"\r\n"[..]), (b'y', 0x1fe, b"\r\n"), (b'z', 0x1ff, b"\r\n"), (b'w', 0x3fd, b"#SPLIT\r\n"), (b'q', 0x1fe, b"#AFTER_SPLIT\r\n")] {
        out.resize(out.len() + n, c);
        out.extend_from_slice(tail);
    }
    for part in [&b"after split\r\n"[..], b"#LF_ONLY\n", b"lf\n"] {
        out.extend_from_slice(part);
    }
    out.push(b'#');
    for b in rng.randbytes(8) {
        out.extend_from_slice(format!("{b:02x}").as_bytes());
    }
    out.extend_from_slice(b"\r\nrandom\r\n");
    out
}

fn find_from(data: &[u8], what: &[u8], from: usize) -> usize {
    from + data[from..].windows(what.len()).position(|w| w == what).unwrap()
}

/// The edge cases, by name; `at` are the relocated places of the named globals.
fn edge_cases(rng: &mut Random, at: &Places) -> Vec<(String, Case)> {
    let (global_reader, buffer) = (at["text_reader"], at["search_path_buffer"]);
    let mut cases: Vec<(String, Case)> = Vec::new();
    let base = edge_file(rng);
    let keys = [
        &b"CITY"[..], b"city", b"CITY_NAME", b"City_Name", b"INDENTED", b"SPACED", b" SPACED", b"KEY", b"KEY ; comment", b"mixed_case", b"DUP", b"SPLIT", b"AFTER_SPLIT", b"LF_ONLY", b"CIT", b"NONE", b"",
    ];
    let base_file = |name: &[u8]| file(name, &base, base.len());
    let script = || Script::new(global_reader);

    // Every key, in order, out of order and backwards, through both readers, a few lines after each;
    // then read on to the end, and past it.
    for order in ["forwards", "shuffled", "backwards"] {
        let mut ks = keys.clone();
        if order == "shuffled" {
            rng.shuffle(&mut ks);
        } else if order == "backwards" {
            ks.reverse();
        }
        let mut s = script();
        s.construct(global_reader).construct(READER);
        for k in &ks {
            s.gopen(T(b"t\\a"), T(k)).gread(3);
            s.open(READER, T(b"t\\a.txt"), T(k)).read(READER, 2);
        }
        s.gread_all(200).gread(2).read_all(READER, 200).read(READER, 2);
        cases.push((format!("keys {order}"), Case { before: b"q \t \t".to_vec(), ..Case::new(vec![base_file(b"t\\a.txt")], &s) }));
    }
    // A search on a file just opened goes from its start to its end; one on a file open already starts
    // where the reader is and goes round, also when the name is given again, and after a missing key's
    // search, which leaves the reader at the end.
    let mut s = script();
    s.construct(READER).open(READER, T(b"t\\a"), T(b"DUP")).open(READER, T(b"t\\a"), T(b"CITY"));
    s.close(READER).open(READER, T(b"t\\a"), T(b"LF_ONLY")).open(READER, T(b"t\\b"), T(b"CITY"));
    s.open(READER, T(b"t\\a"), T(b"CITY")).open(READER, Null, T(b"NONE")).open(READER, Null, T(b"CITY")).read(READER, 2);
    cases.push(("search from where the reader is".to_owned(), Case::new(vec![base_file(b"t\\a.txt"), base_file(b"t\\b.txt")], &s)));
    // A key on the last line, without a newline, with white space after it, or with a CR only; an empty
    // file, and one of only a key.
    for tail in [&b"#LAST"[..], b"#LAST  ", b"#LAST\r", b"#LAST\t\r\n", b"#LAST\x1a#HIDDEN\r\n"] {
        let data = [b"#FIRST\r\nline\r\n", tail].concat();
        let mut s = script();
        s.construct(READER);
        for k in [&b"LAST"[..], b"FIRST", b"LAST", b"HIDDEN", b"FIRST"] {
            s.open(READER, T(b"t\\a"), T(k)).read(READER, 2);
        }
        s.read_all(READER, 10);
        cases.push((format!("last line {}", quoted_bytes(tail)), Case::new(vec![file(b"t\\a.txt", &data, data.len())], &s)));
    }
    for data in [&b""[..], b"#ONLY", b"\r\n", b" ", b"\x1a"] {
        let mut s = script();
        s.construct(READER).open(READER, T(b"t\\a"), T(b"ONLY")).read(READER, 2);
        s.open(READER, T(b"t\\a"), Null).read_all(READER, 4);
        cases.push((format!("file {}", quoted_bytes(data)), Case { before: b"\t\t \x0b\x0c\r\n ".to_vec(), ..Case::new(vec![file(b"t\\a.txt", data, data.len())], &s) }));
    }
    // Blank lines whose trimming runs back past the line's start, into the bytes before the buffer:
    // spaces, then a stop, or spaces all the way.
    let blank: &[u8] = b"#K\r\n\r\n \r\n\t\t\r\nend\r\n";
    for before in [&b"x"[..], b" ", b"a \t", &[b' '; 0x20], b"\x85 \x0b"] {
        let mut s = script();
        s.construct(READER).open(READER, T(b"t\\a"), T(b"K")).read_all(READER, 8);
        cases.push((format!("blank lines after {}", quoted_bytes(before)), Case { before: before.to_vec(), ..Case::new(vec![file(b"t\\a.txt", blank, blank.len())], &s) }));
    }
    // Names: with a dot or not, in other case, a prefix of the open file's (taken for it), none, not
    // found; through the thunks and the reader.
    let names: Vec<S> = vec![T(b"t\\a"), T(b"t\\a.txt"), T(b"T\\A"), T(b"t\\"), T(b"t"), T(b"t\\b"), T(b"t\\a.TXT"), T(b"t\\c"), Null, T(b"t\\a.x"), T(b"t\\ab")];
    let files_ = vec![
        base_file(b"t\\a.txt"),
        file(b"t\\b.txt", b"#CITY\r\nb's\r\n", 12),
        file(b"t\\a.x", b"#CITY\r\nx's\r\n", 12),
        file(b"T\\A.txt", b"#CITY\r\nT's\r\n", 12),
        file(b"t\\ab.txt", b"#CITY\r\nab's\r\n", 13),
    ];
    for order in 0..3 {
        let mut ns = names.clone();
        rng.shuffle(&mut ns);
        let mut s = script();
        s.construct(global_reader).construct(READER);
        for n in &ns {
            s.gopen(*n, T(b"CITY")).gread(1).open(READER, *n, T(b"CITY")).read(READER, 1);
            s.gopen(*n, Null).open(READER, *n, Null);
        }
        cases.push((format!("names {order}"), Case::new(files_.clone(), &s)));
    }
    // The label file's load: lines copied into the string pool as far as the file has them, the global
    // reader closed, closed again and opened.
    let labels: &[u8] = b"#LABELS\r\nfirst\r\n  second  \r\n\r\nfourth\r\nlast";
    let mut s = script();
    s.construct(global_reader).gopen(T(b"t\\a"), T(b"LABELS")).gpool(5).gclose().gclose();
    s.gopen(T(b"t\\a"), T(b"LABELS")).gpool(2).gread(1).gpool(1).gclose();
    cases.push(("pooled lines".to_owned(), Case::new(vec![file(b"t\\a.txt", labels, labels.len())], &s)));
    // The global reader without its constructor (as the game's static constructor leaves it), and a name
    // that is the search path's buffer.
    let mut s = script();
    s.gopen(Null, T(b"CITY")).gopen(T(b"t\\a"), T(b"CITY")).gread(2);
    s.find(T(b"t\\b.txt"), buffer).gopen(S::At(buffer), T(b"CITY")).gread(1);
    cases.push(("global reader".to_owned(), Case::new(files_.clone(), &s)));
    // The search path: found in each folder, in none, with a drive, the buffer itself; and fopen along it.
    let search_files = vec![
        file(b"s\\t\\a.txt", b"#K\r\nsearch\r\n", 12),
        file(b"b\\t\\b.txt", b"#K\r\nbase\r\n", 10),
        file(b"l\\t\\c.txt", b"#K\r\nlast\r\n", 10),
        file(b"t\\d.txt", b"#K\r\nhere\r\n", 10),
        file(b"C:\\d.txt", b"#K\r\ndrive\r\n", 11),
        file(b"s\\t\\d.txt", b"#K\r\nfirst\r\n", 11),
        file(b"l\\t\\d.txt", b"#K\r\nlast d\r\n", 12),
    ];
    let v = |b: &[u8]| b.to_vec();
    // The last: a search folder that the name runs past the search buffer from.
    let far = [&[b'f'; 0xfa][..], b"\\"].concat();
    let folder_sets: Vec<[Vec<u8>; 3]> = vec![
        [v(b""), v(b""), v(b"")],
        [v(b"s\\"), v(b""), v(b"")],
        [v(b"s\\"), v(b"b\\"), v(b"l\\")],
        [v(b""), v(b"b\\"), v(b"l\\")],
        [v(b""), v(b""), v(b"l\\")],
        [v(b"q\\"), v(b"r\\"), v(b"")],
        [far, v(b"b\\"), v(b"l\\")],
    ];
    for (k, folders) in folder_sets.into_iter().enumerate() {
        let mut s = script();
        s.construct(READER);
        for n in [&b"t\\a.txt"[..], b"t\\b.txt", b"t\\c.txt", b"t\\d.txt", b"C:\\d.txt", b"C:\\e.txt", b"t\\e.txt", b"", b"x:"] {
            s.find(T(n), buffer).fopen(T(n), buffer);
            s.open(READER, T(n), T(b"K")).read(READER, 1);
        }
        cases.push((format!("search path {k}"), Case { folders, ..Case::new(search_files.clone(), &s) }));
    }
    // The key indexes: a file's keys at their offsets, which open seeks to; an offset in the middle of a
    // line, past the key, past the end, and negative; indexes of other files; a key given with its `#`.
    let offset = find_from(&base, b"#CITY_NAME", 0) as i64;
    let second_dup = find_from(&base, b"#DUP", find_from(&base, b"#DUP", 0) + 1) as i64;
    let idx = vec![
        (
            v(b"t\\a.txt"),
            vec![(offset, v(b"CITY_NAME")), (offset + 3, v(b"MID")), (base.len() as i64 + 40, v(b"PAST")), (second_dup, v(b"DUP")), (-5, v(b"NEG")), (offset, v(b"#HASH"))],
        ),
        (v(b"t\\b.txt"), vec![(0, v(b"CITY"))]),
        (v(b"T\\A.TXT"), vec![(5, v(b"CITY"))]),
    ];
    let mut s = script();
    s.construct(READER);
    for k in [&b"CITY_NAME"[..], b"MID", b"PAST", b"DUP", b"NEG", b"#HASH", b"HASH", b"CITY", b"NONE"] {
        s.open(READER, T(b"t\\a"), T(k)).read(READER, 2);
    }
    s.open(READER, T(b"t\\b"), T(b"CITY")).read(READER, 1).open(READER, T(b"T\\A"), T(b"CITY"));
    cases.push(("key indexes".to_owned(), Case { indexes: idx, ..Case::new(files_.clone(), &s) }));
    // Reads that fail short of the end, in open's search and in read_line; and the streams without a
    // buffer, which read a byte at a time. The errors are the platform's (files_stubs::FAIL_ERRORS).
    for (after, error) in [(1, f_::ERROR_ACCESS_DENIED), (2, 1), (3, f_::ERROR_DISK_FULL)] {
        let mut s = script();
        s.construct(READER).open(READER, T(b"t\\a"), T(b"AFTER_SPLIT")).read(READER, 2);
        s.open(READER, T(b"t\\a"), T(b"CITY")).read_all(READER, 60).read(READER, 2).open(READER, T(b"t\\a"), T(b"CITY"));
        cases.push((format!("read {after} fails with {error}"), Case { read_fails: (after, error), ..Case::new(vec![base_file(b"t\\a.txt")], &s) }));
    }
    let small: &[u8] = b"#A\r\none\r\n#B\r\ntwo\r\n";
    let mut s = script();
    s.construct(READER).open(READER, T(b"t\\a"), T(b"B")).read(READER, 2).open(READER, Null, T(b"A"));
    s.read_all(READER, 5);
    cases.push(("unbuffered".to_owned(), Case { allocations: 0, ..Case::new(vec![file(b"t\\a.txt", small, small.len())], &s) }));
    // Keys as long as their buffer holds: a longer one would run into open's return address.
    let longest = 0x4e;
    let mut longs: Vec<Vec<u8>> = (0x3e..=longest).step_by(4).map(|n| vec![b'L'; n]).collect();
    longs.push(vec![b'M'; longest]);
    let mut data = Vec::new();
    for k in &longs {
        data.push(b'#');
        data.extend_from_slice(k);
        data.extend_from_slice(b"\r\nline\r\n");
    }
    let mut s = script();
    s.construct(READER);
    let (other, first) = (vec![b'N'; longest], longs[0].clone());
    for k in longs.iter().chain([&other, &first]) {
        s.open(READER, T(b"t\\a"), T(k)).read(READER, 1);
    }
    cases.push(("long keys".to_owned(), Case::new(vec![file(b"t\\a.txt", &data, data.len())], &s)));
    // The mapped file: opened (sequential or not), along the search path, not found, its mapping or view
    // failing, opened again, closed twice.
    for (k, (map_fails, view_fails)) in [(false, false), (true, false), (false, true)].into_iter().enumerate() {
        let mut s = script();
        for (path, seq) in [(&b"t\\b.txt"[..], 1), (b"t\\a.x", 0), (b"t\\none", 1), (b"t\\d.txt", 0), (b"C:\\d.txt", 7), (b"t\\c.txt", 1)] {
            s.mopen(MAPPED_A, T(path), seq).mopen(MAPPED_B, T(path), seq ^ 1).mclose(MAPPED_B);
        }
        s.mclose(MAPPED_A).mclose(MAPPED_A).mclose(MAPPED_B);
        let mut fl = files_.clone();
        fl.extend_from_slice(&search_files[2..5]);
        cases.push((format!("mapped files {k}"), Case { folders: [Vec::new(), Vec::new(), v(b"l\\")], map_fails, view_fails, ..Case::new(fl, &s) }));
        // Made: new, over a file, empty (which has no view), longer than the file's room, failing to be
        // made; and its methods.
        let mut s = script();
        s.mconstruct(MAPPED_A).mconstruct(MAPPED_B);
        for (path, size) in [(&b"new.sav"[..], 0x40), (b"t\\b.txt", 8), (b"e.sav", 0), (b"f.sav", 0x3000), (b"", 0x10)] {
            s.mcreate(MAPPED_A, T(path), size, k as i64 & 1);
            s.mopen(MAPPED_B, T(path), 1).mclose(MAPPED_A).mclose(MAPPED_B);
        }
        s.mcreate(MAPPED_B, T(b"g.sav"), 0x20, 0).mdestruct(MAPPED_B).mdestruct(MAPPED_A);
        cases.push((format!("mapped files made {k}"), Case { map_fails, view_fails, ..Case::new(files_.clone(), &s) }));
    }
    cases
}

fn corpus_wanted(p: &str) -> bool {
    p.ends_with(".txt")
}

/// The text test's tests, of the hand-written functions and of the recompiled ones: the copies use the
/// named globals at their relocated places.
fn text_tests(core: &mut Gen) -> Vec<Test> {
    let by_name = by_name(core, "text", &NAMES);
    if by_name.is_empty() {
        return Vec::new();
    }
    let vas: Vec<i64> = DRIVEN.iter().map(|n| by_name[*n].entry as i64).collect();
    let p = core.prepare(&vas, "text", &[], &[]);
    let deps = core.closure_copies(&p.closure, &vas);
    assert!(!p.copied.iter().any(|f| core.infos[f].has_x87), "text: the reader uses the x87, which its test does not set up");
    let img = &core.prog.img;
    let names = core.names.globals.clone();
    let place = |n: &str| *names.get(&n.to_owned()).unwrap();
    let mut init: OrdMap<i64, Vec<u8>> = OrdMap::default();
    for (a, d) in core.init_of(&p.copied) {
        init.insert(a, d);
    }
    // The strings open passes, whose addresses the copies take as immediates, with their bytes.
    for n in ["str_txt", "str_rt", "str_hash", "str_seeking_to"] {
        let raw = img.read(place(n), 0x40);
        let size = raw.iter().position(|b| *b == 0).unwrap_or(raw.len()) as i64 + 1;
        init.insert(game_place(place(n)), img.read(place(n), size).to_vec());
    }
    // The ctype table, which _pctype points into, at its relocated place.
    let ctype = img.u32(place("_pctype"));
    let at: Arc<Places> = core.globals_at.clone();
    let places = Arc::new(Pl {
        pioinfo: at["__pioinfo"],
        nhandle: at["_nhandle"],
        iob: at["_iob"],
        piob: at["__piob"],
        nstream: at["_nstream"],
        pctype: at["_pctype"],
        search_buffer: at["search_path_buffer"],
        folders: [at["search_path_folder"], at["search_path_base"], at["search_path_last"]],
        indexes: at["text_indexes"],
        text_buffer: at["text_buffer"],
        pool_vtable: at["string_pool_vtable"],
        reader: at["text_reader"],
        ctype: (game_place(ctype), game_place(ctype - 2), img.read(ctype - 2, 0x202).to_vec()),
    });
    let init = globals_init(init.items);
    let slots = import_slots(core.slots_of(&p));
    let helpers = [core.guest("TEXT_note", &g(6, l(&["ret"]))), core.guest("TEXT_hash", &g(2, hash_guest_body()).unrecorded())];

    // The bits of ecx and edx that each driven function keeps.
    let kept: HashMap<&str, (i64, i64, i64)> = DRIVEN.iter().map(|n| (*n, kept_bits(&by_name[*n]))).collect();
    let mut own_copies: Vec<Snip> = Vec::new();
    for (n, va) in DRIVEN.iter().zip(&vas) {
        let s = copy_snippet(EXE, *va, &core.infos[va], &format!("X_{n}"), "O").share();
        core.hand_written.insert(s.name.clone(), format!("civ3_tested_{n}"));
        own_copies.push(s);
    }
    let hand: HashMap<&str, String> = DRIVEN.iter().zip(&own_copies).map(|(n, s)| (*n, s.name.clone())).collect();
    let rec: HashMap<&str, String> = DRIVEN.iter().zip(&vas).map(|(n, va)| (*n, core.root_copy(*va).name.clone())).collect();
    let sides = [("hand-written", driver("TEXT_drive_hand_written", &hand, &kept), own_copies), ("recompiled", driver("TEXT_drive_recompiled", &rec, &kept), Vec::new())];

    let mut rng = Random::from_str("text:gog");
    let reader = at["text_reader"];
    let mut cases: Vec<(String, Case)> = edge_cases(&mut rng, &at).into_iter().map(|(n, c)| (format!("edge case {n}"), c)).collect();
    let dir = core.data_dir.join("text");
    for f in corpus::scan(&core.corpus, corpus_wanted, |_| true) {
        cases.push((f.name.clone(), corpus_case(&f, &dir, reader)));
    }

    let mut tests = Vec::new();
    for (desc, case) in cases {
        let (case, pl) = (Arc::new(case), places.clone());
        let mut spec = Spec::new(Vec::new(), at.clone());
        spec.thread = true;
        spec.recorded = true;
        spec.heap_size = 0x8000;
        spec.then = Some(Arc::new(move |rng, _lay, st, _index, _world| {
            setup(rng, st, &case, &pl);
            Ok(())
        }));
        let (args, _) = make_args(core.reg, spec);
        for (who, drv, extra) in &sides {
            let ret = format!("R_TEXT_{}", tests.len());
            let mut d = vec![drv.clone()];
            d.extend(extra.iter().cloned());
            d.extend(deps.iter().cloned());
            d.extend(p.stub_of.iter().map(|(_, s)| s.clone()));
            d.extend(helpers.iter().cloned());
            let snip = caller(&drv.name, &ret, d);
            let maker = Arc::new(StateGen { cons: vec![init.clone(), slots.clone()], x87: None, df: false, indexed: vec![args.clone()] });
            tests.push(dedicated_test(snip, "text", format!("{who} {desc}"), maker, 1, ret, &p, format!("overrides:text:{desc}"), &core.keeps, LIMITS));
        }
    }
    tests
}

pub fn module() -> Module {
    Module {
        name: "text",
        dedicated: vec![Dedicated { group: "text", names: &NAMES, make: text_tests }],
        ..Module::default()
    }
}
