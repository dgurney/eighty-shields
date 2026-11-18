//! The modules whose functions hand-written code replaces: Civ3Conquests.exe and
//! jgl.dll (docs/ARCHITECTURE.md, "Hand-written functions"). Each has a folder of
//! hand-written code with its overrides.toml, the prefix of its generated names
//! and the areas file of the progress report (report.rs).

use crate::bail;
use crate::util::{Res, basename, data_dir, path_str, repo_root};

#[derive(Debug, PartialEq, Eq)]
pub struct Module {
    /// The image's file name.
    pub file: &'static str,
    /// The prefix of the generated code's names: `<prefix>_<address>`, and the
    /// hand-written `<prefix>_<name>`.
    pub prefix: &'static str,
    /// The macros' prefix (`CIV3_CDECL`, `JGL_CDECL`).
    pub macros: &'static str,
    /// The folder of the repository that holds its hand-written code and
    /// overrides.toml.
    pub folder: &'static str,
    /// Where in that folder its C runtime's hand-written functions are: a
    /// folder, with its slash, or a file.
    pub crt: &'static str,
    /// Its areas file in tools/tester/data.
    pub areas: &'static str,
}

pub const EXE: Module = Module {
    file: "Civ3Conquests.exe",
    prefix: "civ3",
    macros: "CIV3",
    folder: "civ3",
    crt: "crt/",
    areas: "areas.toml",
};

pub const JGL: Module = Module {
    file: "jgl.dll",
    prefix: "jgl",
    macros: "JGL",
    folder: "jgl",
    crt: "crt.cpp",
    areas: "jgl-areas.toml",
};

pub const MODULES: [&Module; 2] = [&EXE, &JGL];

impl Module {
    /// The module of the image at `path`, by its file name.
    pub fn of(path: &str) -> Res<&'static Module> {
        let name = basename(path);
        match MODULES.iter().find(|m| m.file.eq_ignore_ascii_case(name)) {
            Some(m) => Ok(m),
            None => bail!(
                "{path} is none of the modules ({})",
                MODULES.map(|m| m.file).join(", ")
            ),
        }
    }

    /// The module that an areas file says it describes (`module`; the exe's
    /// has none).
    pub fn of_areas(table: &toml::Table) -> Res<&'static Module> {
        match table.get("module") {
            None => Ok(&EXE),
            Some(toml::Value::String(s)) => Module::of(s),
            Some(other) => bail!("an areas file's `module` is {other:?}, not a file name"),
        }
    }

    pub fn is_exe(&self) -> bool {
        *self == EXE
    }

    /// Its folder of hand-written code.
    pub fn src(&self) -> String {
        path_str(&repo_root().join(self.folder))
    }

    /// Its overrides.toml, which a module without hand-written code yet lacks.
    pub fn overrides(&self) -> String {
        path_str(&repo_root().join(self.folder).join("overrides.toml"))
    }

    pub fn areas_path(&self) -> String {
        path_str(&data_dir().join(self.areas))
    }
}
