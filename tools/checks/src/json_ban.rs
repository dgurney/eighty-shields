//! No JSON in the tooling. Large JSON files made the checkpoint receipts
//! slow, so keep the exceptions explicit. Editors and agent harnesses require
//! JSON for .vscode/ settings, .claude/settings.json, .codex/hooks.json,
//! and .mcp.json. Cargo lockfiles may contain serde_json for the MCP server's
//! JSON-RPC libraries. Only the scenario editor's lockfile may also contain
//! it for GPUI and its build dependencies.
//!
//! It fails on a file with "json" in its extension, on a JSON module that a
//! Python import or a script's Python one-liner names, on "json" in a
//! Cargo.toml or in the name of a crate of a Cargo.lock (except as above),
//! on a JSON crate's path in Rust (`serde_json::`), and on a C or
//! C++ include of a JSON header or a JSON library's name. Tools that speak only
//! JSON can still be used through their own filters (`gh --json ... --jq`,
//! jq), which no code here imports. Docs (*.md) may mention JSON.
//!
//! The files are those a commit can hold (`files::list`). Every match is
//! without regard to ASCII case.

use std::path::Path;

use crate::files;

/// This file, whose tests name what the rule bans.
const SELF: &str = "tools/checks/src/json_ban.rs";

fn allowed_json(rel: &str) -> bool {
	rel.starts_with(".vscode/")
		|| matches!(
			rel,
			".claude/settings.json" | ".codex/hooks.json" | ".mcp.json"
		)
}

const JSON_CRATE: &str = "serde_json";
const MCP_JSON_USERS: [&str; 3] = ["rmcp", "rmcp-macros", "schemars"];
// GPUI requires serde_json even without optional features. Cargo also
// locks its Apple backends and their binding generator on other platforms.
const GPUI_JSON_USERS: [&str; 5] = [
	"gpui",
	"gpui_http_client",
	"gpui_platform_apple",
	"gpui_platform_macos",
	"cbindgen",
];

fn is_word(c: char) -> bool {
	c.is_ascii_alphanumeric() || c == '_'
}

fn is_space(c: char) -> bool {
	matches!(c, ' ' | '\t' | '\n' | '\x0b' | '\x0c' | '\r')
}

fn is_name(c: char) -> bool {
	is_word(c) || c == '.'
}

/// The end of the run of characters from `at` that `class` takes.
fn run(line: &str, at: usize, class: fn(char) -> bool) -> usize {
	let rest = &line[at.min(line.len())..];
	at + rest
		.char_indices()
		.find(|&(_, c)| !class(c))
		.map_or(rest.len(), |(i, _)| i)
}

fn spaces(line: &str, at: usize) -> usize {
	run(line, at, is_space)
}

/// Whether a word starts at `at`: no word character before it.
fn word_starts(line: &str, at: usize) -> bool {
	line[..at].chars().next_back().is_none_or(|c| !is_word(c))
}

/// Whether a word ends at `at`: no word character there.
fn word_ends(line: &str, at: usize) -> bool {
	line[at..].chars().next().is_none_or(|c| !is_word(c))
}

/// The words of `line`: its maximal runs of word characters, with where each
/// ends.
fn words(line: &str) -> impl Iterator<Item = (&str, usize)> {
	let mut at = 0;
	std::iter::from_fn(move || {
		let offset = line[at..].find(is_word)?;
		at += offset;
		let end = run(line, at, is_word);
		let word = &line[at..end];
		at = end;
		Some((word, end))
	})
}

/// A line's code: what comes before a comment that starts with `marker`.
fn code_of<'a>(line: &'a str, marker: &str) -> &'a str {
	match line.find(marker) {
		Some(at) => &line[..at],
		None => line,
	}
}

/// A Python import of a module with json in its name (json, simplejson,
/// orjson, ujson, json5, ...): by import, from-import, __import__ or
/// importlib, where the statement starts the line or follows white space, a
/// semicolon, a quote or a parenthesis.
fn python_import(line: &str) -> bool {
	let starts = |at: usize| {
		line[..at]
			.chars()
			.next_back()
			.is_none_or(|c| is_space(c) || matches!(c, ';' | '\'' | '"' | '('))
	};
	let import = line.match_indices("import").any(|(at, _)| {
		if !starts(at) {
			return false;
		}
		// The modules after it, by commas, each with its alias: one of them
		// has json in its name.
		let mut i = at + 6;
		if spaces(line, i) == i {
			return false;
		}
		i = spaces(line, i);
		loop {
			let end = run(line, i, is_name);
			let name = &line[i..end];
			if name.contains("json") {
				return true;
			}
			if name.is_empty() {
				return false;
			}
			let mut next = spaces(line, end);
			if !line[next..].starts_with(',') {
				// Its alias.
				if next == end || !line[next..].starts_with("as") {
					return false;
				}
				let alias = spaces(line, next + 2);
				if alias == next + 2 {
					return false;
				}
				let alias_end = run(line, alias, is_word);
				if alias_end == alias {
					return false;
				}
				next = spaces(line, alias_end);
				if !line[next..].starts_with(',') {
					return false;
				}
			}
			i = spaces(line, next + 1);
		}
	});
	let from = || {
		line.match_indices("from").any(|(at, _)| {
			if !starts(at) {
				return false;
			}
			let i = spaces(line, at + 4);
			if i == at + 4 {
				return false;
			}
			// A module whose last part has json in its name, then its import.
			let end = run(line, i, is_name);
			let name = &line[i..end];
			let last = name.rsplit('.').next().unwrap();
			let after = spaces(line, end);
			last.contains("json")
				&& after > end
				&& line[after..].starts_with("import")
				&& word_ends(line, after + 6)
		})
	};
	let call = || {
		["__import__", "import_module"].iter().any(|function| {
			line.match_indices(function).any(|(at, _)| {
				if !word_starts(line, at) {
					return false;
				}
				let i = at + function.len();
				if !line[i..].starts_with('(') {
					return false;
				}
				let i = spaces(line, i + 1);
				if !line[i..].starts_with(['\'', '"']) {
					return false;
				}
				line[i + 1..run(line, i + 1, is_name)].contains("json")
			})
		})
	};
	import || from() || call()
}

/// A locked crate's name: a package's `name = "..."` line.
fn locked_name(line: &str) -> Option<&str> {
	let i = spaces(line, 0);
	if !line[i..].starts_with("name") {
		return None;
	}
	let i = spaces(line, i + 4);
	if !line[i..].starts_with('=') {
		return None;
	}
	quoted_word(line, spaces(line, i + 1))
}

/// A package's dependency in a lock: a line of its list, the crate's name
/// quoted, with its version where the lock holds two.
fn locked_dependency(line: &str) -> Option<&str> {
	let word = quoted_word(line, spaces(line, 0))?;
	Some(word.split(' ').next().unwrap())
}

/// The text between the quote at `at` and the next.
fn quoted_word(line: &str, at: usize) -> Option<&str> {
	let text = line[at..].strip_prefix('"')?;
	Some(&text[..text.find('"')?])
}

/// Check both the locked crate and each package that depends on it.
fn lock_findings(rel: &str, lower: &str, out: &mut Vec<String>) {
	let editor = rel == "tools/scenario-editor/Cargo.lock";
	let mut package = "";
	for (n, line) in lower.split('\n').enumerate() {
		let at = format!("{rel}:{}: ", n + 1);
		if let Some(name) = locked_name(line) {
			package = name;
			if name.contains("json") && name != JSON_CRATE {
				out.push(format!("{at}a JSON crate locked"));
			}
		} else if locked_dependency(line) == Some(JSON_CRATE)
			&& !MCP_JSON_USERS.contains(&package)
			&& !(editor && GPUI_JSON_USERS.contains(&package))
		{
			out.push(format!("{at}serde_json locked for {package}"));
		}
	}
}

/// Whether `line` at `at` has a quote of `quotes` and json before the next
/// quote of `ends`.
fn quoted(line: &str, at: usize, quotes: &[char], ends: &[char]) -> bool {
	let Some(rest) = line.get(at..) else {
		return false;
	};
	if !rest.starts_with(quotes) {
		return false;
	}
	let text = &rest[1..];
	let end = text.find(ends).unwrap_or(text.len());
	text[..end].contains("json")
}

/// A JSON crate's path in Rust, or its extern crate.
fn rust_json(code: &str) -> bool {
	words(code).any(|(word, end)| word.contains("json") && code[end..].starts_with("::"))
		|| code.match_indices("extern").any(|(at, _)| {
			if !word_starts(code, at) {
				return false;
			}
			let i = spaces(code, at + 6);
			if i == at + 6 || !code[i..].starts_with("crate") {
				return false;
			}
			let name = spaces(code, i + 5);
			name > i + 5 && code[name..run(code, name, is_word)].contains("json")
		})
}

/// A C or C++ include or import of a header with json in its path.
fn cpp_include(line: &str) -> bool {
	let i = spaces(line, 0);
	if !line[i..].starts_with('#') {
		return false;
	}
	let i = spaces(line, i + 1);
	let directive = ["include", "import"]
		.into_iter()
		.find(|d| line[i..].starts_with(d));
	let Some(directive) = directive else {
		return false;
	};
	let i = spaces(line, i + directive.len());
	quoted(line, i, &['<', '"'], &['>', '"'])
}

/// A JSON library's name, as a word.
fn cpp_library(code: &str) -> bool {
	const LIBRARIES: [&str; 7] = [
		"nlohmann",
		"rapidjson",
		"simdjson",
		"cjson",
		"yyjson",
		"jsoncpp",
		"picojson",
	];
	words(code).any(|(word, _)| LIBRARIES.contains(&word))
}

/// What is wrong with the file at `rel` (relative, with '/'), whose bytes
/// are `text`.
pub fn findings(rel: &str, text: &[u8]) -> Vec<String> {
	let mut out = Vec::new();
	let name = rel.rsplit('/').next().unwrap();
	let ext = match name.rfind('.') {
		Some(dot) if dot > 0 => name[dot + 1..].to_ascii_lowercase(),
		_ => String::new(),
	};
	if ext.contains("json") && !allowed_json(rel) {
		out.push(format!("{rel}: a JSON file"));
	}
	if rel == SELF || ext == "md" || text.contains(&0) {
		return out;
	}
	let lower = String::from_utf8_lossy(text).to_ascii_lowercase();
	// Every rule needs json or a library's name; most files have neither.
	if !lower.contains("json") && !lower.contains("nlohmann") {
		return out;
	}
	let cargo_toml = name == "Cargo.toml";
	if name == "Cargo.lock" {
		lock_findings(rel, &lower, &mut out);
	}
	let rust = ext == "rs";
	let cpp = matches!(ext.as_str(), "c" | "cc" | "cpp" | "h" | "hpp" | "m" | "mm");
	for (n, line) in lower.split('\n').enumerate() {
		let at = format!("{rel}:{}: ", n + 1);
		if python_import(line) {
			out.push(format!("{at}a JSON module imported"));
		}
		if cargo_toml && code_of(line, "#").contains("json") {
			out.push(format!("{at}JSON in a Cargo manifest"));
		}
		if rust && rust_json(code_of(line, "//")) {
			out.push(format!("{at}a JSON crate used"));
		}
		if cpp && (cpp_include(line) || cpp_library(code_of(line, "//"))) {
			out.push(format!("{at}a JSON library in C or C++"));
		}
	}
	out
}

/// The findings of the repository at `root`.
pub fn scan(root: &Path) -> Result<Vec<String>, String> {
	let mut out = Vec::new();
	for rel in files::list(root)? {
		if let Some(text) = files::read(root, &rel) {
			out.extend(findings(&rel, &text));
		}
	}
	Ok(out)
}

#[cfg(test)]
mod tests {
	use super::*;
	use std::fs;

	#[test]
	fn the_repository_has_no_json() {
		let found = scan(&files::repository()).unwrap();
		assert!(
			found.is_empty(),
			"{}\n{} findings: JSON is banned in the tooling except for tool configuration \
			 and the listed MCP and GPUI dependencies ({SELF})",
			found.join("\n"),
			found.len()
		);
	}

	/// A repository without git, made for the scanner.
	struct Made {
		root: tempfile::TempDir,
	}

	impl Made {
		fn put(&self, rel: &str, text: &[u8]) {
			let path = self.root.path().join(rel);
			fs::create_dir_all(path.parent().unwrap()).unwrap();
			fs::write(path, text).unwrap();
		}

		fn remove(&self, rel: &str) {
			fs::remove_file(self.root.path().join(rel)).unwrap();
		}

		#[track_caller]
		fn expect(&self, what: &str, want: usize) {
			let got = scan(self.root.path()).unwrap_or_else(|e| vec![format!("error: {e}")]);
			assert_eq!(
				got.len(),
				want,
				"{what}: {} findings, not {want}:\n{}",
				got.len(),
				got.join("\n")
			);
		}
	}

	fn made() -> Made {
		let made = Made {
			root: tempfile::tempdir().unwrap(),
		};
		// The configuration files, and what may mention JSON.
		made.put(".gitignore", b"# ignored\n/build*/\ntools/tester/target/\n");
		made.put(".vscode/settings.json", b"{}\n");
		made.put(".vscode/launch.json", b"{}\n");
		made.put(".claude/settings.json", b"{}\n");
		made.put(".codex/hooks.json", b"{}\n");
		made.put(".mcp.json", b"{}\n");
		made.put("docs/testing.md", b"import json was the old way\n");
		made.put(
			"tools/a.sh",
			b"gh issue view 1 --json state --jq .state\njq -r .status\n",
		);
		made.put("tools/b.py", b"import os\nfrom pathlib import Path\n");
		made.put(
			"Cargo.lock",
			b"[[package]]\nname = \"rmcp\"\ndependencies = [\n \"serde\",\n \"serde_json\",\n]\n\n\
			  [[package]]\nname = \"schemars\"\ndependencies = [\n \"serde_json 1.0.156\",\n]\n\n\
			  [[package]]\nname = \"serde_json\"\nversion = \"1.0.156\"\n",
		);
		made
	}

	#[test]
	fn gpui_dependencies_are_only_allowed_in_the_editor_lock() {
		let lock = "tools/scenario-editor/Cargo.lock";
		let dependency = |package: &str| {
			format!("[[package]]\nname = \"{package}\"\ndependencies = [\n \"serde_json\",\n]\n")
		};
		for package in GPUI_JSON_USERS {
			let entry = dependency(package);
			assert!(findings(lock, entry.as_bytes()).is_empty());
			assert_eq!(findings("Cargo.lock", entry.as_bytes()).len(), 1);
		}
		assert_eq!(
			findings(lock, dependency("scenario-editor").as_bytes()).len(),
			1
		);
	}

	#[test]
	fn the_allowed_files_pass_and_an_import_fails() {
		let made = made();
		made.put("tools/b.py", b"import jsonish_lookalike_is_still_json\n");
		made.expect("allowed files and one import", 1);
	}

	#[test]
	fn ignored_outputs_and_binaries_pass() {
		let made = made();
		made.put("saves/game.SAV", b"import json\0");
		// Ignored outputs: a build's and cargo's.
		made.put("build/compile_commands.json", b"[]\n");
		made.put("build-clang/x.json", b"[]\n");
		made.put("tools/tester/target/release/x.json", b"{}\n");
		made.expect("ignored outputs and binaries", 0);
	}

	#[test]
	fn each_banned_form_fails() {
		let made = made();
		made.expect("the allowed files", 0);
		let banned: [(&str, &[u8]); 16] = [
			("tools/receipt.json", b"{}\n"),
			("tools/other/target/receipt.json", b"{}\n"),
			("tools/data.jsonl", b"{}\n"),
			(".claude/settings.local.json", b"{}\n"),
			("vcpkg.json", b"{}\n"),
			("tools/c.py", b"import os, json\n"),
			("tools/d.py", b"from json import loads\n"),
			("tools/e.py", b"import orjson as j\n"),
			("tools/f.py", b"m = importlib.import_module('ujson')\n"),
			("tools/g.sh", b"python3 -c 'import json, sys'\n"),
			(
				"tools/tester/crates/x/Cargo.toml",
				b"[dependencies]\nserde_json = \"1\"\n",
			),
			(
				"tools/tester/Cargo.lock",
				b"[[package]]\nname = \"simd-json\"\n",
			),
			(
				"tools/tester/Cargo.lock",
				b"[[package]]\nname = \"civ3-golden\"\ndependencies = [\n \"serde_json\",\n]\n",
			),
			(
				"tools/tester/crates/x/src/lib.rs",
				b"let v = serde_json::from_str(s);\n",
			),
			("hle/src/x.cpp", b"#include <nlohmann/json.hpp>\n"),
			("hle/src/y.cpp", b"rapidjson::Document d;\n"),
		];
		for (rel, text) in banned {
			let kept = fs::read(made.root.path().join(rel)).ok();
			made.put(rel, text);
			made.expect(rel, 1);
			match kept {
				Some(kept) => made.put(rel, &kept),
				None => made.remove(rel),
			}
		}
	}

	#[test]
	fn a_nested_gitignore_fails() {
		let made = made();
		made.put("tools/.gitignore", b"*.json\n");
		made.expect("a nested .gitignore", 1);
	}

	#[test]
	fn the_import_forms() {
		for line in [
			"import json",
			"import json.decoder",
			"x = 1; import json",
			"import os as o, sys, json",
			"IMPORT JSON",
			"from simplejson import dumps",
			"from json import",
			"from a.b.json5 import x",
			"__import__( \"json\")",
			"importlib.import_module(\"x.orjson\")",
		] {
			assert!(python_import(&line.to_ascii_lowercase()), "{line}");
		}
		for line in [
			"reimport json",
			"import os, sys",
			"import os as json",
			"from json importer import x",
			"my__import__('json')",
			"import_module(x, 'json')",
		] {
			assert!(!python_import(&line.to_ascii_lowercase()), "{line}");
		}
	}
}
