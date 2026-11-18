//! The marks of tools/tester/data/reached.toml that make_args applies to a function's
//! inputs: values outside the record that the game reaches all the same, each with
//! its evidence (civ3_recomp::reached reads and checks the table). The placed ones are
//! the generators' (`State::mark_reached`).

use civ3_recomp::reached::{Form, Mark, marks};

/// The why of a global that any value of passes, whichever function reads it
/// (`g:<global>`).
pub fn input(w: &str) -> Option<&'static str> {
    marks().get(w).filter(|m| m.form == Form::Global).map(|m| m.why.as_str())
}

/// The mark of an input of the kind `base`, whichever function's (`kind:<kind>`).
pub fn kind(base: &str) -> Option<&'static Mark> {
    marks().get(&format!("kind:{base}"))
}

/// The mark of one function's input (`<function>:<input>`).
pub fn arg(function: &str, input: &str) -> Option<&'static Mark> {
    marks().get(&format!("{function}:{input}")).filter(|m| m.form == Form::Arg)
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::collections::BTreeSet;
    use std::path::Path;

    fn sources(dir: &Path, out: &mut Vec<String>) {
        for e in std::fs::read_dir(dir).unwrap().flatten() {
            let p = e.path();
            if p.is_dir() {
                sources(&p, out);
            } else if p.extension().is_some_and(|x| x == "rs") {
                out.push(std::fs::read_to_string(&p).unwrap());
            }
        }
    }

    /// The generators name a placed mark with `Placed` and its name: each is one of
    /// reached.toml's, and each of reached.toml's is a generator's.
    #[test]
    fn the_placed_marks_are_the_generators() {
        let crates = Path::new(env!("CARGO_MANIFEST_DIR")).parent().unwrap();
        let mut texts = Vec::new();
        for e in std::fs::read_dir(crates).unwrap().flatten() {
            if e.file_name().to_string_lossy().starts_with("gen") {
                sources(&e.path().join("src"), &mut texts);
            }
        }
        let mut used = BTreeSet::new();
        for t in &texts {
            for (k, _) in t.match_indices("Placed(\"") {
                let rest = &t[k + "Placed(\"".len()..];
                used.insert(rest[..rest.find('"').unwrap()].to_owned());
            }
        }
        let marks: BTreeSet<String> = marks().keys().filter_map(|k| k.strip_prefix("placed:")).map(str::to_owned).collect();
        let unknown: Vec<&String> = used.difference(&marks).collect();
        let unused: Vec<&String> = marks.difference(&used).collect();
        assert!(unknown.is_empty(), "generators name marks that reached.toml has not: {unknown:?}");
        assert!(unused.is_empty(), "reached.toml has placed marks that no generator names: {unused:?}");
    }
}
