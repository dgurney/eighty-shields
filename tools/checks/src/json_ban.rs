//! No JSON in the tooling. Large JSON files made the checkpoint receipts
//! slow, and an allowance that an agent can argue for is where the next one
//! comes from, so the ban has no exceptions beyond two that the protocols of
//! other programs dictate, named here. One is the configuration files whose
//! format their tools dictate: .vscode/'s (the editor's), and
//! .claude/settings.json, .codex/hooks.json and .mcp.json (the agent
//! harnesses', the last naming the game's MCP server for them). The
//! other is the crate that the MCP server's library (platform/mcp's rmcp,
//! with the schemars that writes its tools' schemas) speaks the protocol's
//! JSON-RPC with: the lock may hold serde_json as a dependency of those
//! crates and of no other. Growing either list takes editing this file.
//!
//! It fails on a file with "json" in its extension, on a JSON module that a
//! Python import or a script's Python one-liner names, on "json" in a
//! Cargo.toml or in the name of a crate of a Cargo.lock (but for the MCP
//! server's), on a JSON crate's path in Rust (`serde_json::`), and on a C or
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

/// The JSON crate of the MCP server's library, and the crates that may
/// depend on it: rmcp, its macros, and the schemars that writes its tools'
/// schemas.
const MCP_JSON_CRATE: &[u8] = b"serde_json";
const MCP_JSON_USERS: [&[u8]; 3] = [b"rmcp", b"rmcp-macros", b"schemars"];

fn is_word(b: u8) -> bool {
	b.is_ascii_alphanumeric() || b == b'_'
}

fn is_space(b: u8) -> bool {
	matches!(b, b' ' | b'\t' | b'\n' | b'\x0b' | b'\x0c' | b'\r')
}

fn is_name(b: u8) -> bool {
	is_word(b) || b == b'.'
}

fn contains(hay: &[u8], needle: &[u8]) -> bool {
	find(hay, needle, 0).is_some()
}

fn find(hay: &[u8], needle: &[u8], from: usize) -> Option<usize> {
	(from..=hay.len().saturating_sub(needle.len())).find(|&i| hay[i..].starts_with(needle))
}

/// Each place in `line` where `needle` starts.
fn places<'a>(line: &'a [u8], needle: &'a [u8]) -> impl Iterator<Item = usize> + 'a {
	let mut from = 0;
	std::iter::from_fn(move || {
		let at = find(line, needle, from)?;
		from = at + 1;
		Some(at)
	})
}

/// The end of the run of bytes from `at` that `class` takes.
fn run(line: &[u8], at: usize, class: fn(u8) -> bool) -> usize {
	at + line[at.min(line.len())..]
		.iter()
		.take_while(|&&b| class(b))
		.count()
}

fn spaces(line: &[u8], at: usize) -> usize {
	run(line, at, is_space)
}

/// Whether a word starts at `at`: no word byte before it.
fn word_starts(line: &[u8], at: usize) -> bool {
	at == 0 || !is_word(line[at - 1])
}

/// Whether a word ends at `at`: no word byte there.
fn word_ends(line: &[u8], at: usize) -> bool {
	line.get(at).is_none_or(|&b| !is_word(b))
}

/// The words of `line`: its maximal runs of word bytes, with where each
/// ends.
fn words(line: &[u8]) -> impl Iterator<Item = (&[u8], usize)> {
	let mut at = 0;
	std::iter::from_fn(move || {
		while at < line.len() && !is_word(line[at]) {
			at += 1;
		}
		if at == line.len() {
			return None;
		}
		let end = run(line, at, is_word);
		let word = &line[at..end];
		at = end;
		Some((word, end))
	})
}

/// A line's code: what comes before a comment that starts with `marker`.
fn code_of<'a>(line: &'a [u8], marker: &[u8]) -> &'a [u8] {
	match find(line, marker, 0) {
		Some(at) => &line[..at],
		None => line,
	}
}

/// A Python import of a module with json in its name (json, simplejson,
/// orjson, ujson, json5, ...): by import, from-import, __import__ or
/// importlib, where the statement starts the line or follows white space, a
/// semicolon, a quote or a parenthesis.
fn python_import(line: &[u8]) -> bool {
	let starts = |at: usize| at == 0 || is_space(line[at - 1]) || b";'\"(".contains(&line[at - 1]);
	let import = places(line, b"import").any(|at| {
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
			if contains(name, b"json") {
				return true;
			}
			if name.is_empty() {
				return false;
			}
			let mut next = spaces(line, end);
			if line.get(next) != Some(&b',') {
				// Its alias.
				if next == end || !line[next..].starts_with(b"as") {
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
				if line.get(next) != Some(&b',') {
					return false;
				}
			}
			i = spaces(line, next + 1);
		}
	});
	let from = || {
		places(line, b"from").any(|at| {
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
			let last = name.rsplit(|&b| b == b'.').next().unwrap();
			let after = spaces(line, end);
			contains(last, b"json")
				&& after > end
				&& line[after..].starts_with(b"import")
				&& word_ends(line, after + 6)
		})
	};
	let call = || {
		[b"__import__".as_slice(), b"import_module"]
			.iter()
			.any(|function| {
				places(line, function).any(|at| {
					if !word_starts(line, at) {
						return false;
					}
					let i = at + function.len();
					if line.get(i) != Some(&b'(') {
						return false;
					}
					let i = spaces(line, i + 1);
					if !matches!(line.get(i), Some(b'\'' | b'"')) {
						return false;
					}
					contains(&line[i + 1..run(line, i + 1, is_name)], b"json")
				})
			})
	};
	import || from() || call()
}

/// A locked crate's name: a package's `name = "..."` line.
fn locked_name(line: &[u8]) -> Option<&[u8]> {
	let i = spaces(line, 0);
	if !line[i..].starts_with(b"name") {
		return None;
	}
	let i = spaces(line, i + 4);
	if line.get(i) != Some(&b'=') {
		return None;
	}
	quoted_word(line, spaces(line, i + 1))
}

/// A package's dependency in a lock: a line of its list, the crate's name
/// quoted, with its version where the lock holds two.
fn locked_dependency(line: &[u8]) -> Option<&[u8]> {
	let word = quoted_word(line, spaces(line, 0))?;
	let end = word.iter().position(|&b| b == b' ').unwrap_or(word.len());
	Some(&word[..end])
}

/// The text between the quote at `at` and the next.
fn quoted_word(line: &[u8], at: usize) -> Option<&[u8]> {
	if line.get(at) != Some(&b'"') {
		return None;
	}
	let text = &line[at + 1..];
	Some(&text[..text.iter().position(|&b| b == b'"')?])
}

/// A lock's JSON crates: every one but the MCP server's, and that one
/// where a crate other than its users depends on it.
fn lock_findings(rel: &str, lower: &[u8], out: &mut Vec<String>) {
	let mut package: &[u8] = b"";
	for (n, line) in lower.split(|&b| b == b'\n').enumerate() {
		let at = format!("{rel}:{}: ", n + 1);
		if let Some(name) = locked_name(line) {
			package = name;
			if contains(name, b"json") && name != MCP_JSON_CRATE {
				out.push(format!("{at}a JSON crate locked"));
			}
		} else if locked_dependency(line) == Some(MCP_JSON_CRATE)
			&& !MCP_JSON_USERS.contains(&package)
		{
			out.push(format!(
				"{at}the MCP server's JSON crate locked for {}",
				String::from_utf8_lossy(package)
			));
		}
	}
}

/// Whether `line` at `at` has a quote of `quotes` and json before the next
/// quote of `ends`.
fn quoted(line: &[u8], at: usize, quotes: &[u8], ends: &[u8]) -> bool {
	if !line.get(at).is_some_and(|b| quotes.contains(b)) {
		return false;
	}
	let text = &line[at + 1..];
	let end = text
		.iter()
		.position(|b| ends.contains(b))
		.unwrap_or(text.len());
	contains(&text[..end], b"json")
}

/// A JSON crate's path in Rust, or its extern crate.
fn rust_json(code: &[u8]) -> bool {
	words(code).any(|(word, end)| contains(word, b"json") && code[end..].starts_with(b"::"))
		|| places(code, b"extern").any(|at| {
			if !word_starts(code, at) {
				return false;
			}
			let i = spaces(code, at + 6);
			if i == at + 6 || !code[i..].starts_with(b"crate") {
				return false;
			}
			let name = spaces(code, i + 5);
			name > i + 5 && contains(&code[name..run(code, name, is_word)], b"json")
		})
}

/// A C or C++ include or import of a header with json in its path.
fn cpp_include(line: &[u8]) -> bool {
	let i = spaces(line, 0);
	if line.get(i) != Some(&b'#') {
		return false;
	}
	let i = spaces(line, i + 1);
	let directive = [b"include".as_slice(), b"import"]
		.into_iter()
		.find(|d| line[i..].starts_with(d));
	let Some(directive) = directive else {
		return false;
	};
	let i = spaces(line, i + directive.len());
	quoted(line, i, b"<\"", b">\"")
}

/// A JSON library's name, as a word.
fn cpp_library(code: &[u8]) -> bool {
	const LIBRARIES: [&[u8]; 7] = [
		b"nlohmann",
		b"rapidjson",
		b"simdjson",
		b"cjson",
		b"yyjson",
		b"jsoncpp",
		b"picojson",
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
	let lower = text.to_ascii_lowercase();
	// Every rule needs json or a library's name; most files have neither.
	if !contains(&lower, b"json") && !contains(&lower, b"nlohmann") {
		return out;
	}
	let cargo_toml = name == "Cargo.toml";
	if name == "Cargo.lock" {
		lock_findings(rel, &lower, &mut out);
	}
	let rust = ext == "rs";
	let cpp = matches!(ext.as_str(), "c" | "cc" | "cpp" | "h" | "hpp" | "m" | "mm");
	for (n, line) in lower.split(|&b| b == b'\n').enumerate() {
		let at = format!("{rel}:{}: ", n + 1);
		if python_import(line) {
			out.push(format!("{at}a JSON module imported"));
		}
		if cargo_toml && contains(code_of(line, b"#"), b"json") {
			out.push(format!("{at}JSON in a Cargo manifest"));
		}
		if rust && rust_json(code_of(line, b"//")) {
			out.push(format!("{at}a JSON crate used"));
		}
		if cpp && (cpp_include(line) || cpp_library(code_of(line, b"//"))) {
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
			"{}\n{} findings: JSON is banned in the tooling, with no exceptions beyond the \
			 configuration files its tools dictate and the MCP server's JSON-RPC crate \
			 ({SELF}, AGENTS.md)",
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
			assert!(
				python_import(line.to_ascii_lowercase().as_bytes()),
				"{line}"
			);
		}
		for line in [
			"reimport json",
			"import os, sys",
			"import os as json",
			"from json importer import x",
			"my__import__('json')",
			"import_module(x, 'json')",
		] {
			assert!(
				!python_import(line.to_ascii_lowercase().as_bytes()),
				"{line}"
			);
		}
	}
}
