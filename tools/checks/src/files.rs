//! The repository's files as a commit can hold them: those git lists,
//! tracked and untracked but not ignored. Without git (a source snapshot),
//! the walk of the tree leaves out what the top .gitignore ignores, of the
//! forms it uses.

use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

/// The repository this crate is in.
pub fn repository() -> PathBuf {
	Path::new(env!("CARGO_MANIFEST_DIR")).join("../..")
}

/// The files to check, relative to `root` with '/': git's list, or the
/// walk's without git.
pub fn list(root: &Path) -> Result<Vec<String>, String> {
	if root.join(".git").exists() {
		let output = Command::new("git")
			.arg("-C")
			.arg(root)
			.args([
				"ls-files",
				"-z",
				"--cached",
				"--others",
				"--exclude-standard",
			])
			.output()
			.map_err(|e| format!("can't run git: {e}"))?;
		if !output.status.success() {
			return Err("git ls-files failed".into());
		}
		return Ok(output
			.stdout
			.split(|&b| b == 0)
			.filter(|name| !name.is_empty())
			.map(|name| String::from_utf8_lossy(name).into_owned())
			.collect());
	}
	let ignores = ignores(root)?;
	let mut out = Vec::new();
	walk(root, "", &ignores, &mut out)?;
	Ok(out)
}

/// A file's bytes, where it is a regular file: not a tracked file deleted
/// in the work tree, nor a link, whose bytes git keeps as its target's
/// name.
pub fn read(root: &Path, rel: &str) -> Option<Vec<u8>> {
	let path = root.join(rel);
	if !fs::symlink_metadata(&path).is_ok_and(|m| m.is_file()) {
		return None;
	}
	fs::read(path).ok()
}

/// Whether `text` matches the glob `pattern`, whose * and ? stay within a
/// name.
fn glob(pattern: &str, text: &str) -> bool {
	let mut pattern_chars = pattern.chars();
	let Some(first) = pattern_chars.next() else {
		return text.is_empty();
	};
	let rest = pattern_chars.as_str();
	if first == '*' {
		for (k, ch) in text.char_indices() {
			if glob(rest, &text[k..]) {
				return true;
			}
			if ch == '/' {
				return false;
			}
		}
		return glob(rest, "");
	}
	let mut text_chars = text.chars();
	match text_chars.next() {
		Some(t) => {
			(if first == '?' { t != '/' } else { first == t }) && glob(rest, text_chars.as_str())
		}
		None => false,
	}
}

struct Ignore {
	pattern: String,
	anchored: bool,
	dirs: bool,
}

/// The top .gitignore's patterns: comments, names and paths, anchored where
/// they have a '/' before their end, with * and ?. Other forms, which the
/// walk would get wrong, are an error.
fn ignores(root: &Path) -> Result<Vec<Ignore>, String> {
	let text = fs::read_to_string(root.join(".gitignore")).unwrap_or_default();
	let mut out = Vec::new();
	for line in text.lines() {
		if line.is_empty() || line.starts_with('#') {
			continue;
		}
		if line.starts_with('!') || line.contains("**") || line.contains('[') || line.contains('\\')
		{
			return Err(format!(
				".gitignore's {line} is a form the walk doesn't read"
			));
		}
		let (pattern, dirs) = match line.strip_suffix('/') {
			Some(pattern) => (pattern, true),
			None => (line, false),
		};
		let anchored = pattern.contains('/');
		let pattern = pattern.strip_prefix('/').unwrap_or(pattern);
		out.push(Ignore {
			pattern: pattern.to_owned(),
			anchored,
			dirs,
		});
	}
	Ok(out)
}

fn ignored(ignores: &[Ignore], rel: &str, dir: bool) -> bool {
	let name = rel.rsplit('/').next().unwrap();
	ignores
		.iter()
		.any(|ig| (dir || !ig.dirs) && glob(&ig.pattern, if ig.anchored { rel } else { name }))
}

fn walk(root: &Path, dir: &str, ignores: &[Ignore], out: &mut Vec<String>) -> Result<(), String> {
	let entries = fs::read_dir(root.join(dir)).map_err(|e| format!("{dir}: {e}"))?;
	for entry in entries {
		let entry = entry.map_err(|e| format!("{dir}: {e}"))?;
		let name = entry.file_name().to_string_lossy().into_owned();
		let rel = if dir.is_empty() {
			name.clone()
		} else {
			format!("{dir}/{name}")
		};
		// A link to a directory is a file here, as it is to git.
		let is_dir = entry.file_type().is_ok_and(|t| t.is_dir());
		if ignored(ignores, &rel, is_dir) {
			continue;
		}
		if is_dir {
			walk(root, &rel, ignores, out)?;
			continue;
		}
		if name == ".gitignore" && rel != ".gitignore" {
			return Err(format!("{rel}: the walk reads only the top .gitignore"));
		}
		out.push(rel);
	}
	Ok(())
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn globs_stay_within_a_name() {
		assert!(glob("build*", "build-clang"));
		assert!(glob("*.sav", "x.sav"));
		assert!(!glob("*.sav", "dir/x.sav"));
		assert!(glob("a?c", "abc"));
		assert!(!glob("a?c", "a/c"));
		assert!(glob("tools/tester/target", "tools/tester/target"));
		assert!(!glob("tools/*/target", "tools/a/b/target"));
	}
}
