//! The recompiler's metadata of the game's binaries: tools/tester/data holds
//! the trimmed Ghidra metadata of Civ3Conquests.exe and jgl.dll (`recomp
//! trim-ghidra`), each recorded with the MD5 of the file it was made from.
//! CMakeLists.txt checks the install's Civ3Conquests.exe the same way.
//!
//! A `.meta` file is `C3RM`, the MD5's 32 hex digits at offset 4 (where
//! CMakeLists.txt reads them), and then, each number a LEB128: the program's
//! name; the functions, each its entry, a flags byte (bit 0 a name follows,
//! bit 1 it never returns) and its name; the computed jumps, each its address
//! and its targets. `recomp dump` prints it a line per function and jump.

use crate::bail;
use crate::pe::Image;
use crate::util::{RecompileError, Res, basename, data_dir, path_str, read_file};
use crate::value::{Reader, put_uleb};

pub const MAGIC: &[u8; 4] = b"C3RM";

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct MetaFunction {
    pub entry: u32,
    pub name: Option<String>,
    pub noreturn: bool,
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Computed {
    pub at: u32,
    pub targets: Vec<u32>,
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Metadata {
    pub program: String,
    pub md5: String,
    pub functions: Vec<MetaFunction>,
    pub computed: Vec<Computed>,
}

impl Metadata {
    pub fn encode(&self) -> Vec<u8> {
        let mut out = Vec::with_capacity(1 << 16);
        out.extend_from_slice(MAGIC);
        out.extend_from_slice(format!("{:<32}", self.md5).as_bytes());
        put_uleb(&mut out, self.program.len() as u64);
        out.extend_from_slice(self.program.as_bytes());
        put_uleb(&mut out, self.functions.len() as u64);
        for f in &self.functions {
            put_uleb(&mut out, f.entry as u64);
            out.push(f.name.is_some() as u8 | (f.noreturn as u8) << 1);
            if let Some(n) = &f.name {
                put_uleb(&mut out, n.len() as u64);
                out.extend_from_slice(n.as_bytes());
            }
        }
        put_uleb(&mut out, self.computed.len() as u64);
        for c in &self.computed {
            put_uleb(&mut out, c.at as u64);
            put_uleb(&mut out, c.targets.len() as u64);
            for t in &c.targets {
                put_uleb(&mut out, *t as u64);
            }
        }
        out
    }

    pub fn decode(data: &[u8]) -> Res<Metadata> {
        if data.len() < 36 || &data[..4] != MAGIC {
            bail!("not a metadata file of the recompiler");
        }
        let md5 = String::from_utf8_lossy(&data[4..36]).trim_end().to_string();
        let mut r = Reader::new(&data[36..]);
        let program = r.text()?;
        let mut functions = Vec::new();
        for _ in 0..r.uleb()? {
            let entry = r.uleb()? as u32;
            let flags = r.byte()?;
            let name = if flags & 1 != 0 {
                Some(r.text()?)
            } else {
                None
            };
            functions.push(MetaFunction {
                entry,
                name,
                noreturn: flags & 2 != 0,
            });
        }
        let mut computed = Vec::new();
        for _ in 0..r.uleb()? {
            let at = r.uleb()? as u32;
            let mut targets = Vec::new();
            for _ in 0..r.uleb()? {
                targets.push(r.uleb()? as u32);
            }
            computed.push(Computed { at, targets });
        }
        Ok(Metadata {
            program,
            md5,
            functions,
            computed,
        })
    }

    pub fn load(path: &str) -> Res<Metadata> {
        Metadata::decode(&read_file(path)?).map_err(|e| RecompileError(format!("{path}: {e}")))
    }

    /// A line per function and jump, for reviewing a change to the file.
    pub fn to_text(&self) -> String {
        let mut out = format!("program: {}\nmd5: {}\nfunctions:\n", self.program, self.md5);
        for f in &self.functions {
            out.push_str(&format!("  {:#x}", f.entry));
            if let Some(n) = &f.name {
                out.push_str(&format!(" {n}"));
            }
            if f.noreturn {
                out.push_str(" noreturn");
            }
            out.push('\n');
        }
        out.push_str("computed:\n");
        for c in &self.computed {
            let targets: Vec<String> = c.targets.iter().map(|t| format!("{t:#x}")).collect();
            out.push_str(&format!("  {:#x}: {}\n", c.at, targets.join(" ")));
        }
        out
    }
}

/// The metadata of a game binary; an error if it is not the file the metadata
/// was made from.
pub fn metadata_for(img: &Image) -> Res<Metadata> {
    let name = basename(&img.path);
    let path = data_dir().join(format!("{name}.meta"));
    if path.exists() {
        let meta = Metadata::load(&path_str(&path))?;
        if meta.md5 == img.md5 {
            return Ok(meta);
        }
    }
    bail!(
        "{} (MD5 {}) is not the {name} of Civilization III Complete (GOG, Conquests 1.22) that tools/tester/data has metadata for",
        img.path,
        img.md5
    )
}

/// The function entries of Ghidra's exports that are none: code in the middle of a function,
/// which only that function's own jumps enter, by program. The recompiler would take each for a
/// function of its own, and its parent's jumps into it for tail jumps.
const NOT_ENTRIES: &[(&str, u32)] = &[
    // The middle of graphsy slot 0x12c (0x1003d4c0, jgl/graphsy_pump.cpp's graphsy_pump_other):
    // the choice of the earliest message after the three peeks, which only that function's
    // `jne`s at 0x1003d4f3, 0x1003d50a and 0x1003d521 enter, on its frame (it pops the edi that
    // 0x1003d4d8 pushed and frees the 0x54 bytes that 0x1003d4c0 took).
    ("jgl.dll", 0x1003d528),
];

/// `recomp trim-ghidra`: the metadata of a Ghidra export
/// (tools/ghidra/ExportForRecomp.java), a line per tab-separated record, so
/// that the build does not depend on Ghidra. The analysed binary's MD5 is
/// recorded so that the recompiler can refuse any other file.
pub fn trim_ghidra(export: &str, binary_md5: &str) -> Res<Metadata> {
    let mut meta = Metadata {
        md5: binary_md5.to_string(),
        ..Metadata::default()
    };
    let hex = |t: &str| -> Res<u32> {
        match u32::from_str_radix(t.trim_start_matches("0x"), 16) {
            Ok(v) => Ok(v),
            Err(_) => bail!("{t} is not an address of the export"),
        }
    };
    for line in export.lines() {
        let f: Vec<&str> = line.split('\t').collect();
        match f[0] {
            "program" => meta.program = f[1].to_string(),
            "function" => {
                let name = f[2];
                if NOT_ENTRIES.contains(&(meta.program.as_str(), hex(f[1])?)) {
                    continue;
                }
                meta.functions.push(MetaFunction {
                    entry: hex(f[1])?,
                    name: (!name.starts_with("FUN_") && !name.starts_with("thunk_FUN_"))
                        .then(|| name.to_string()),
                    noreturn: f[3] == "true",
                });
            }
            "computed" => {
                if f[2] == "jump" && f.len() > 3 {
                    let targets = f[3..].iter().map(|t| hex(t)).collect::<Res<Vec<u32>>>()?;
                    meta.computed.push(Computed {
                        at: hex(f[1])?,
                        targets,
                    });
                }
            }
            "" => {}
            kind => bail!("{kind} is not a record of a Ghidra export"),
        }
    }
    Ok(meta)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn round_trip() {
        let m = Metadata {
            program: "x.exe".into(),
            md5: "31c147c03035714c28e3512e5b71cfc6".into(),
            functions: vec![
                MetaFunction {
                    entry: 0x401040,
                    name: None,
                    noreturn: false,
                },
                MetaFunction {
                    entry: 0x401050,
                    name: Some("__setjmp3".into()),
                    noreturn: true,
                },
            ],
            computed: vec![Computed {
                at: 0x4068e9,
                targets: vec![0x4068f0, 0x406913],
            }],
        };
        let data = m.encode();
        assert_eq!(&data[4..36], m.md5.as_bytes());
        assert_eq!(Metadata::decode(&data).unwrap(), m);
    }

    #[test]
    fn trims_an_export() {
        let export = "program\tx.exe\nfunction\t0x401000\tFUN_00401000\tfalse\nfunction\t0x401010\tthunk_FUN_1\ttrue\n\
                      function\t0x401020\tmain\tfalse\ncomputed\t0x401030\tjump\t0x401040\t0x401050\n\
                      computed\t0x401060\tcall\t0x401040\ncomputed\t0x401070\tjump\n";
        let m = trim_ghidra(export, "abc").unwrap();
        assert_eq!(m.program, "x.exe");
        assert_eq!(m.md5, "abc");
        assert_eq!(
            m.functions,
            vec![
                MetaFunction {
                    entry: 0x401000,
                    name: None,
                    noreturn: false
                },
                MetaFunction {
                    entry: 0x401010,
                    name: None,
                    noreturn: true
                },
                MetaFunction {
                    entry: 0x401020,
                    name: Some("main".into()),
                    noreturn: false
                },
            ]
        );
        assert_eq!(
            m.computed,
            vec![Computed {
                at: 0x401030,
                targets: vec![0x401040, 0x401050]
            }]
        );
    }
}
