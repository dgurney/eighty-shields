//! A minimal PE32 image: mapped as the Windows loader places it at its
//! preferred base, so addresses are those the original code uses at runtime.

use crate::bail;
use crate::util::{Res, read_file};
use md5::{Digest, Md5};

pub fn fnv1a64(data: &[u8]) -> u64 {
    let mut h = 0xCBF29CE484222325u64;
    for b in data {
        h = (h ^ *b as u64).wrapping_mul(0x100000001B3);
    }
    h
}

#[derive(Clone, Debug)]
pub struct Section {
    pub name: String,
    pub va: u32,
    pub vsize: u32,
    pub raw_size: u32,
    pub executable: bool,
    pub writable: bool,
}

impl Section {
    pub fn new(
        name: &str,
        va: u32,
        vsize: u32,
        raw_size: u32,
        executable: bool,
        writable: bool,
    ) -> Self {
        Section {
            name: name.to_string(),
            va,
            vsize,
            raw_size,
            executable,
            writable,
        }
    }

    pub fn end(&self) -> u64 {
        self.va as u64 + self.vsize as u64
    }
}

#[derive(Clone, Debug)]
pub struct Import {
    pub dll: String,
    /// The symbol's name, or `#<ordinal>`.
    pub name: String,
    pub iat: u32,
}

impl Import {
    pub fn new(dll: &str, name: &str, iat: u32) -> Self {
        Import {
            dll: dll.to_string(),
            name: name.to_string(),
            iat,
        }
    }
}

#[derive(Clone, Debug, Default)]
pub struct Image {
    pub path: String,
    pub md5: String,
    pub file_size: u64,
    pub fnv1a: u64,
    pub base: u32,
    pub size: u32,
    pub entry: u32,
    pub is_dll: bool,
    pub mem: Vec<u8>,
    pub sections: Vec<Section>,
    pub imports: Vec<Import>,
    /// In the file's order; a name seen twice keeps its first place and its last address.
    pub exports: Vec<(String, u32)>,
    /// The addresses of the HIGHLOW fixups, sorted.
    pub relocs: Vec<u32>,
}

fn latin1(b: &[u8]) -> String {
    b.iter().map(|c| *c as char).collect()
}

/// The name of an import by ordinal: WSOCK32.dll's exports keep their numbers,
/// and the exe imports them by those. The HLE implements them by name.
fn ordinal_name(dll: &str, ordinal: u32) -> String {
    if !dll.eq_ignore_ascii_case("wsock32.dll") {
        return format!("#{ordinal}");
    }
    let name = match ordinal {
        1 => "accept",
        2 => "bind",
        3 => "closesocket",
        4 => "connect",
        5 => "getpeername",
        6 => "getsockname",
        7 => "getsockopt",
        8 => "htonl",
        9 => "htons",
        10 => "inet_addr",
        11 => "inet_ntoa",
        12 => "ioctlsocket",
        13 => "listen",
        14 => "ntohl",
        15 => "ntohs",
        16 => "recv",
        17 => "recvfrom",
        18 => "select",
        19 => "send",
        20 => "sendto",
        21 => "setsockopt",
        22 => "shutdown",
        23 => "socket",
        51 => "gethostbyaddr",
        52 => "gethostbyname",
        53 => "getprotobyname",
        54 => "getprotobynumber",
        55 => "getservbyname",
        56 => "getservbyport",
        57 => "gethostname",
        111 => "WSAGetLastError",
        112 => "WSASetLastError",
        115 => "WSAStartup",
        116 => "WSACleanup",
        151 => "__WSAFDIsSet",
        _ => return format!("ord{ordinal}"),
    };
    name.to_string()
}

/// The file's fields, by file offset.
struct File<'a>(&'a [u8]);

impl File<'_> {
    fn u16(&self, off: usize) -> Res<u32> {
        match self.0.get(off..off + 2) {
            Some(b) => Ok(u16::from_le_bytes(b.try_into().unwrap()) as u32),
            None => bail!("the PE file ends before offset {off:#x}"),
        }
    }

    fn u32(&self, off: usize) -> Res<u32> {
        match self.0.get(off..off + 4) {
            Some(b) => Ok(u32::from_le_bytes(b.try_into().unwrap())),
            None => bail!("the PE file ends before offset {off:#x}"),
        }
    }
}

impl Image {
    pub fn load(path: &str) -> Res<Image> {
        let raw = read_file(path)?;
        let f = File(&raw);
        if f.u16(0)? != 0x5A4D {
            bail!("{path} is not a PE file");
        }
        let nt = f.u32(0x3C)? as usize;
        if f.u32(nt)? != 0x4550 {
            bail!("{path} is not a PE file");
        }
        let nsections = f.u16(nt + 6)? as usize;
        let optional_size = f.u16(nt + 20)? as usize;
        let characteristics = f.u16(nt + 22)?;
        let opt = nt + 24;
        let (entry_rva, base) = (f.u32(opt + 16)?, f.u32(opt + 28)?);
        let (file_alignment, size, headers) = (
            f.u32(opt + 36)?,
            f.u32(opt + 56)?,
            f.u32(opt + 60)? as usize,
        );
        let ndirs = f.u32(opt + 92)? as usize;
        let dir = |k: usize| -> Res<(u32, u32)> {
            if k >= ndirs {
                return Ok((0, 0));
            }
            Ok((f.u32(opt + 96 + 8 * k)?, f.u32(opt + 100 + 8 * k)?))
        };
        let mut mem = vec![0u8; size as usize];
        let n = headers.min(raw.len()).min(mem.len());
        mem[..n].copy_from_slice(&raw[..n]);
        // Sections in address order, as pefile sorts them.
        let mut heads = Vec::with_capacity(nsections);
        for k in 0..nsections {
            let s = opt + optional_size + 40 * k;
            let name = raw.get(s..s + 8).unwrap_or(&[]);
            let end = name.iter().rposition(|c| *c != 0).map_or(0, |e| e + 1);
            heads.push((
                f.u32(s + 12)?,
                latin1(&name[..end]),
                f.u32(s + 8)?,
                f.u32(s + 16)?,
                f.u32(s + 20)?,
                f.u32(s + 36)?,
            ));
        }
        heads.sort_by_key(|h| h.0);
        let mut sections = Vec::with_capacity(nsections);
        for (rva, name, vsize, raw_size, pointer, flags) in heads {
            // pefile rounds a pointer down to the hard-coded file alignment.
            let start = if file_alignment < 0x200 {
                pointer
            } else {
                pointer / 0x200 * 0x200
            } as usize;
            let end = (start + raw_size as usize).min(raw.len());
            let data = raw.get(start..end).unwrap_or(&[]);
            let keep = if vsize != 0 { vsize } else { raw_size } as usize;
            let data = &data[..data.len().min(keep)];
            mem[rva as usize..rva as usize + data.len()].copy_from_slice(data);
            sections.push(Section {
                name,
                va: base + rva,
                vsize: vsize.max(raw_size),
                raw_size,
                executable: flags & 0x20000000 != 0,
                writable: flags & 0x80000000 != 0,
            });
        }
        let at = |rva: u32| -> Res<u32> {
            match mem.get(rva as usize..rva as usize + 4) {
                Some(b) => Ok(u32::from_le_bytes(b.try_into().unwrap())),
                None => bail!("an RVA past the image in {path}: {rva:#x}"),
            }
        };
        let cstring = |rva: u32| -> &[u8] {
            let tail = mem.get(rva as usize..).unwrap_or(&[]);
            &tail[..tail.iter().position(|c| *c == 0).unwrap_or(tail.len())]
        };

        let mut imports = Vec::new();
        let (import_rva, _) = dir(1)?;
        if import_rva != 0 {
            let mut d = import_rva;
            loop {
                let (lookup, name, thunk) = (at(d)?, at(d + 12)?, at(d + 16)?);
                if lookup == 0 && name == 0 && thunk == 0 && at(d + 4)? == 0 && at(d + 8)? == 0 {
                    break;
                }
                let dll = latin1(cstring(name));
                let table = if lookup != 0 { lookup } else { thunk };
                let mut k = 0;
                loop {
                    let v = at(table + 4 * k)?;
                    if v == 0 {
                        break;
                    }
                    let name = if v & 0x80000000 != 0 {
                        ordinal_name(&dll, v & 0xFFFF)
                    } else {
                        latin1(cstring((v & 0x7FFFFFFF) + 2))
                    };
                    imports.push(Import {
                        dll: dll.clone(),
                        name,
                        iat: base + thunk + 4 * k,
                    });
                    k += 1;
                }
                d += 20;
            }
        }

        let mut exports: Vec<(String, u32)> = Vec::new();
        let mut add_export =
            |name: String, va: u32| match exports.iter_mut().find(|(n, _)| *n == name) {
                Some(e) => e.1 = va,
                None => exports.push((name, va)),
            };
        let (export_rva, _) = dir(0)?;
        if export_rva != 0 {
            let (ordinal_base, nfunctions, nnames) = (
                at(export_rva + 16)?,
                at(export_rva + 20)?,
                at(export_rva + 24)?,
            );
            let (functions, names, ordinals) = (
                at(export_rva + 28)?,
                at(export_rva + 32)?,
                at(export_rva + 36)?,
            );
            let mut named = Vec::new();
            for k in 0..nnames {
                let ordinal = at(ordinals + 2 * k)? & 0xFFFF;
                let address = at(functions + 4 * ordinal)?;
                if address == 0 {
                    continue;
                }
                let name = latin1(cstring(at(names + 4 * k)?));
                add_export(name, base.wrapping_add(address));
                named.push(ordinal_base + ordinal);
            }
            for k in 0..nfunctions {
                if !named.contains(&(k + ordinal_base)) {
                    let address = at(functions + 4 * k)?;
                    if address != 0 {
                        add_export(format!("#{}", ordinal_base + k), base.wrapping_add(address));
                    }
                }
            }
        }

        let mut relocs = Vec::new();
        let (reloc_rva, reloc_size) = dir(5)?;
        if reloc_rva != 0 {
            let (mut d, end) = (reloc_rva, reloc_rva + reloc_size);
            while d + 8 <= end {
                let (page, block) = (at(d)?, at(d + 4)?);
                if block < 8 {
                    break;
                }
                let words = mem.get(d as usize + 8..(d + block) as usize).unwrap_or(&[]);
                for w in words.chunks_exact(2) {
                    let w = u16::from_le_bytes([w[0], w[1]]) as u32;
                    if w >> 12 == 3 {
                        relocs.push(base + page + (w & 0xFFF));
                    }
                }
                d += block;
            }
        }
        relocs.sort_unstable();

        Ok(Image {
            path: path.to_string(),
            md5: format!("{:x}", Md5::digest(&raw)),
            file_size: raw.len() as u64,
            fnv1a: fnv1a64(&raw),
            base,
            size,
            entry: base.wrapping_add(entry_rva),
            is_dll: characteristics & 0x2000 != 0,
            mem,
            sections,
            imports,
            exports,
            relocs,
        })
    }

    pub fn contains(&self, va: u64) -> bool {
        self.base as u64 <= va && va < self.base as u64 + self.size as u64
    }

    pub fn section_of(&self, va: u64) -> Option<&Section> {
        self.sections
            .iter()
            .find(|s| s.va as u64 <= va && va < s.end())
    }

    pub fn is_code(&self, va: u64) -> bool {
        self.section_of(va).is_some_and(|s| s.executable)
    }

    /// `n` bytes of the image, by a Python slice's rules: what lies outside
    /// is cut off, and an address below the base counts from the end.
    pub fn read(&self, va: u64, n: u64) -> &[u8] {
        let off = va as i64 - self.base as i64;
        let len = self.mem.len() as i64;
        let clamp = |v: i64| if v < 0 { (v + len).max(0) } else { v.min(len) };
        let (lo, hi) = (clamp(off), clamp(off + n as i64));
        if hi <= lo {
            &[]
        } else {
            &self.mem[lo as usize..hi as usize]
        }
    }

    /// The dword at `va`, which must be in the image.
    pub fn u32(&self, va: u64) -> u32 {
        let off = (va - self.base as u64) as usize;
        u32::from_le_bytes(self.mem[off..off + 4].try_into().unwrap())
    }

    pub fn try_u32(&self, va: u64) -> Option<u32> {
        let off = va.checked_sub(self.base as u64)? as usize;
        Some(u32::from_le_bytes(
            self.mem.get(off..off + 4)?.try_into().unwrap(),
        ))
    }

    pub fn code_sections(&self) -> impl Iterator<Item = &Section> {
        self.sections.iter().filter(|s| s.executable)
    }

    /// The sections that may hold code pointers: not code, relocations or
    /// resources (resource text like UTF-16 "AB" can look like a .text address).
    pub fn data_sections(&self) -> impl Iterator<Item = &Section> {
        self.sections
            .iter()
            .filter(|s| !s.executable && s.name != ".reloc" && s.name != ".rsrc")
    }

    /// The exports' addresses.
    pub fn export_addresses(&self) -> impl Iterator<Item = u32> + '_ {
        self.exports.iter().map(|(_, va)| *va)
    }
}
