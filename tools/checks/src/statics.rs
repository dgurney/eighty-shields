//! The game's state lives in its owner states, which the game passes to
//! the code that uses them, never in statics: a static with interior
//! mutability (a lock, a cell, a lazy or once value, an atomic) or a
//! `static mut` is state that no owner state holds, and a thread-local is
//! the same per thread.
//!
//! It fails on such a static and on `thread_local!` (or `lazy_static!`) in
//! the game crates' code (`crates/{base,derive,jgl,engine,game,ui,app}/src`):
//! everything but a module, item or statement under `#[cfg(test)]` or
//! `#[test]`, and a module named `testing`, the test helpers. A static's
//! interior mutability is what its declared type names; a type that hides
//! it behind an alias or a struct of its own passes.
//!
//! The statics in `ALLOWED` hold no state, each for the reason beside it.
//! Growing that list takes editing this file, and an entry that matches
//! nothing fails, so the list holds only what is there.

use std::collections::BTreeSet;
use std::fs;
use std::path::{Path, PathBuf};

/// The crates whose code the rule covers.
const CRATES: [&str; 7] = ["base", "derive", "jgl", "engine", "game", "ui", "app"];

/// The statics allowed, by file and name.
pub const ALLOWED: &[(&str, &str)] = &[
	// The player of zeros that `player` lends for an owner past the 32
	// players: made once and never written, a constant that Player's
	// Default, not being const, cannot make at compile time.
	("crates/game/src/state.rs", "zeros"),
	// The records of zeros that `record` lends for an index past its
	// table, one per record type: made once and never written, as `zeros`.
	("crates/game/src/state.rs", "blank"),
	// CIV3R_SCAN_MEMO, read once: the process's configuration of the path
	// search's memos, which no walk or save sees, not the game's state.
	("crates/game/src/combat/enemy_scan.rs", "mode"),
];

/// Type names whose values change through a shared reference.
const INTERIOR: [&str; 16] = [
	"Mutex",
	"FairMutex",
	"RwLock",
	"ReentrantMutex",
	"Condvar",
	"Once",
	"OnceLock",
	"OnceCell",
	"LazyLock",
	"LazyCell",
	"Lazy",
	"Cell",
	"RefCell",
	"UnsafeCell",
	"SyncUnsafeCell",
	"Barrier",
];

#[derive(Clone, Debug, PartialEq)]
enum Kind {
	Ident(String),
	Punct(u8),
	// A plain string literal's text, escapes as written.
	Str(String),
	// Another literal or a lifetime: nothing the rule reads.
	Other,
}

#[derive(Clone, Debug)]
struct Token {
	kind: Kind,
	line: usize,
}

impl Token {
	fn is(&self, punct: u8) -> bool {
		self.kind == Kind::Punct(punct)
	}

	fn ident(&self) -> Option<&str> {
		match &self.kind {
			Kind::Ident(name) => Some(name),
			_ => None,
		}
	}
}

fn ident_byte(b: u8) -> bool {
	b.is_ascii_alphanumeric() || b == b'_' || b >= 0x80
}

/// The length of the UTF-8 character that starts with `b`.
fn char_len(b: u8) -> usize {
	match b {
		0xf0.. => 4,
		0xe0.. => 3,
		0xc0.. => 2,
		_ => 1,
	}
}

/// The tokens of Rust source: identifiers, punctuation and plain string
/// literals (which a `#[path]` names its file with), each with its line;
/// comments left out, and the contents of other literals unread.
fn lex(text: &[u8]) -> Vec<Token> {
	let mut out = Vec::new();
	let mut line = 1;
	let mut i = 0;
	let at = |i: usize| text.get(i).copied().unwrap_or(0);
	// Skips to the end of a quoted literal from its opening quote at `i`,
	// with escapes unless raw: the index after its closing quote.
	let quoted = |mut i: usize, raw_hashes: Option<usize>, line: &mut usize| {
		i += 1;
		while i < text.len() {
			match text[i] {
				b'\n' => *line += 1,
				b'\\' if raw_hashes.is_none() => {
					if at(i + 1) == b'\n' {
						*line += 1;
					}
					i += 1;
				}
				b'"' => {
					let hashes = raw_hashes.unwrap_or(0);
					if text[i + 1..]
						.iter()
						.take(hashes)
						.filter(|&&b| b == b'#')
						.count() == hashes
					{
						return i + 1 + hashes;
					}
				}
				_ => {}
			}
			i += 1;
		}
		i
	};
	while i < text.len() {
		let b = text[i];
		let start_line = line;
		match b {
			b'\n' => {
				line += 1;
				i += 1;
			}
			_ if b.is_ascii_whitespace() => i += 1,
			b'/' if at(i + 1) == b'/' => {
				while i < text.len() && text[i] != b'\n' {
					i += 1;
				}
			}
			b'/' if at(i + 1) == b'*' => {
				// Block comments nest.
				let mut depth = 0;
				while i < text.len() {
					if text[i] == b'/' && at(i + 1) == b'*' {
						depth += 1;
						i += 2;
					} else if text[i] == b'*' && at(i + 1) == b'/' {
						depth -= 1;
						i += 2;
						if depth == 0 {
							break;
						}
					} else {
						if text[i] == b'\n' {
							line += 1;
						}
						i += 1;
					}
				}
			}
			b'"' => {
				let start = i + 1;
				i = quoted(i, None, &mut line);
				out.push(Token {
					kind: Kind::Str(
						String::from_utf8_lossy(&text[start..(i - 1).max(start)]).into_owned(),
					),
					line: start_line,
				});
			}
			b'\'' => {
				// A character literal, or a lifetime or label.
				let next = at(i + 1);
				if next == b'\\' {
					// Past the escaped character, which may be a quote.
					i += 3;
					while i < text.len() && text[i] != b'\'' {
						i += 1;
					}
					i += 1;
				} else {
					let after = i + 1 + char_len(next);
					if at(after) == b'\'' {
						i = after + 1;
					} else {
						i += 1;
						while i < text.len() && ident_byte(text[i]) {
							i += 1;
						}
					}
				}
				out.push(Token {
					kind: Kind::Other,
					line: start_line,
				});
			}
			_ if b.is_ascii_digit() => {
				while i < text.len()
					&& (ident_byte(text[i]) || (text[i] == b'.' && at(i + 1).is_ascii_digit()))
				{
					i += 1;
				}
				out.push(Token {
					kind: Kind::Other,
					line: start_line,
				});
			}
			_ if ident_byte(b) => {
				let start = i;
				while i < text.len() && ident_byte(text[i]) {
					i += 1;
				}
				let word = &text[start..i];
				// Raw and byte strings, byte characters, and raw identifiers.
				let prefix = matches!(word, b"r" | b"b" | b"br" | b"c" | b"cr");
				let raw = word.ends_with(b"r");
				if prefix && at(i) == b'"' {
					i = quoted(i, raw.then_some(0), &mut line);
					out.push(Token {
						kind: Kind::Other,
						line: start_line,
					});
					continue;
				}
				if prefix && raw && at(i) == b'#' {
					let hashes = text[i..].iter().take_while(|&&b| b == b'#').count();
					if at(i + hashes) == b'"' {
						i = quoted(i + hashes, Some(hashes), &mut line);
						out.push(Token {
							kind: Kind::Other,
							line: start_line,
						});
						continue;
					}
					if word == b"r" && hashes == 1 {
						let name_start = i + 1;
						i = name_start;
						while i < text.len() && ident_byte(text[i]) {
							i += 1;
						}
						out.push(Token {
							kind: Kind::Ident(
								String::from_utf8_lossy(&text[name_start..i]).into_owned(),
							),
							line: start_line,
						});
						continue;
					}
				}
				if word == b"b" && at(i) == b'\'' {
					// A byte character: the quote's arm reads it.
					out.push(Token {
						kind: Kind::Other,
						line: start_line,
					});
					continue;
				}
				out.push(Token {
					kind: Kind::Ident(String::from_utf8_lossy(word).into_owned()),
					line: start_line,
				});
			}
			_ => {
				out.push(Token {
					kind: Kind::Punct(b),
					line: start_line,
				});
				i += 1;
			}
		}
	}
	out
}

/// The index of the token that closes the bracket opened at `open`, or the
/// end.
fn closing(tokens: &[Token], open: usize, end: usize) -> usize {
	let mut depth = 0;
	for (k, token) in tokens.iter().enumerate().take(end).skip(open) {
		match token.kind {
			Kind::Punct(b'(' | b'[' | b'{') => depth += 1,
			Kind::Punct(b')' | b']' | b'}') => {
				depth -= 1;
				if depth == 0 {
					return k;
				}
			}
			_ => {}
		}
	}
	end
}

/// The end of the item or statement that starts at `from`: after its `;`
/// or its block's `}`, or at the bracket that closes what holds it.
fn item_end(tokens: &[Token], from: usize, end: usize) -> usize {
	let mut k = from;
	while k < end {
		match tokens[k].kind {
			Kind::Punct(b';') => return k + 1,
			Kind::Punct(b'{') => return closing(tokens, k, end) + 1,
			Kind::Punct(b'(' | b'[') => k = closing(tokens, k, end) + 1,
			Kind::Punct(b')' | b']' | b'}') => return k,
			_ => k += 1,
		}
	}
	end
}

/// Whether a `cfg` predicate holds only where tests are built: `test`, or
/// an `all` with such a predicate in it.
fn test_predicate(tokens: &[Token]) -> bool {
	match tokens.first().and_then(Token::ident) {
		Some("test") => tokens.len() == 1,
		Some("all") if tokens.get(1).is_some_and(|t| t.is(b'(')) => {
			let close = closing(tokens, 1, tokens.len());
			let mut start = 2;
			let mut k = 2;
			while k <= close {
				if k == close || (tokens[k].is(b',')) {
					if test_predicate(&tokens[start..k]) {
						return true;
					}
					start = k + 1;
					k += 1;
				} else if tokens[k].is(b'(') {
					k = closing(tokens, k, close) + 1;
				} else {
					k += 1;
				}
			}
			false
		}
		_ => false,
	}
}

/// Whether an attribute's tokens (inside its brackets) make what it is on
/// test code: `test`, or `cfg` of a test predicate.
fn test_attribute(tokens: &[Token]) -> bool {
	match tokens.first().and_then(Token::ident) {
		Some("test") => tokens.len() == 1,
		Some("cfg") if tokens.get(1).is_some_and(|t| t.is(b'(')) && tokens.len() > 3 => {
			test_predicate(&tokens[2..tokens.len() - 1])
		}
		_ => false,
	}
}

/// Where a file's child modules are: beside a crate root or `mod.rs`, else
/// in the folder of the file's name.
fn module_dir(file: &Path, crate_root: bool) -> PathBuf {
	let parent = file.parent().unwrap();
	if crate_root || file.file_name().is_some_and(|n| n == "mod.rs") {
		parent.to_owned()
	} else {
		parent.join(file.file_stem().unwrap())
	}
}

struct Scan<'a> {
	root: &'a Path,
	allowed: &'a [(&'a str, &'a str)],
	used: BTreeSet<(String, String)>,
	visited: BTreeSet<PathBuf>,
	findings: Vec<String>,
}

impl Scan<'_> {
	fn rel(&self, file: &Path) -> String {
		file.strip_prefix(self.root)
			.unwrap_or(file)
			.to_string_lossy()
			.replace('\\', "/")
	}

	fn file(&mut self, file: &Path, crate_root: bool, test: bool) {
		if !self.visited.insert(file.to_owned()) {
			return;
		}
		let Ok(text) = fs::read(file) else {
			let rel = self.rel(file);
			self.findings.push(format!("{rel}: cannot read it"));
			return;
		};
		let tokens = lex(&text);
		let dir = module_dir(file, crate_root);
		self.items(file, &tokens, 0, tokens.len(), &dir, &dir, test);
	}

	/// The module `name` declared in `file`, its file in `dir` unless a
	/// `#[path]` names it: relative to the declaring file's folder, or to
	/// its inline modules' folder where an inline module holds it.
	fn child(
		&mut self,
		at: (&Path, &Path),
		dir: &Path,
		name: &str,
		path: Option<&str>,
		test: bool,
	) {
		let (file, top) = at;
		let candidates = match path {
			Some(path) if dir == top => vec![file.parent().unwrap().join(path)],
			Some(path) => vec![dir.join(path)],
			None => vec![
				dir.join(format!("{name}.rs")),
				dir.join(name).join("mod.rs"),
			],
		};
		match candidates.iter().find(|c| c.is_file()) {
			Some(child) => self.file(child, false, test),
			None => {
				let rel = self.rel(file);
				self.findings
					.push(format!("{rel}: module {name} has no file the check finds"));
			}
		}
	}

	/// The items of `tokens[from..end]` of `file`, whose child modules are
	/// in `dir` (`top` outside its inline modules): test code where `test`.
	#[allow(clippy::too_many_arguments)]
	fn items(
		&mut self,
		file: &Path,
		tokens: &[Token],
		from: usize,
		end: usize,
		top: &Path,
		dir: &Path,
		mut test: bool,
	) {
		let is = |k: usize, punct: u8| k < end && tokens[k].is(punct);
		let mut i = from;
		while i < end {
			// An inner attribute: of what holds it.
			if is(i, b'#') && is(i + 1, b'!') && is(i + 2, b'[') {
				let close = closing(tokens, i + 2, end);
				test |= test_attribute(&tokens[i + 3..close]);
				i = close + 1;
				continue;
			}
			// The outer attributes of the item or statement after them.
			let attributes = i;
			let mut test_item = false;
			let mut path = None;
			while is(i, b'#') && is(i + 1, b'[') {
				let close = closing(tokens, i + 1, end);
				let attribute = &tokens[i + 2..close];
				test_item |= test_attribute(attribute);
				if let [first, eq, value] = attribute
					&& first.ident() == Some("path")
					&& eq.is(b'=') && let Kind::Str(value) = &value.kind
				{
					path = Some(value.clone());
				}
				i = close + 1;
			}
			if i >= end {
				break;
			}
			if test_item && !test {
				let item = item_end(tokens, i, end);
				self.items(file, tokens, attributes, item, top, dir, true);
				i = item;
				continue;
			}
			// Its visibility.
			let mut at = i;
			if tokens[at].ident() == Some("pub") {
				at += 1;
				if is(at, b'(') {
					at = closing(tokens, at, end) + 1;
				}
			}
			let token = &tokens[at.min(end - 1)];
			match token.ident() {
				Some("mod") => {
					let name = tokens.get(at + 1).and_then(Token::ident).map(str::to_owned);
					if let Some(name) = name {
						let child_test = test || name == "testing";
						if is(at + 2, b';') {
							self.child((file, top), dir, &name, path.as_deref(), child_test);
							i = at + 3;
							continue;
						}
						if is(at + 2, b'{') {
							let close = closing(tokens, at + 2, end);
							let inner = dir.join(&name);
							self.items(file, tokens, at + 3, close, top, &inner, child_test);
							i = close + 1;
							continue;
						}
					}
				}
				Some("static") if !test => self.statik(file, tokens, at, end),
				Some(name @ ("thread_local" | "lazy_static")) if !test && is(at + 1, b'!') => {
					let rel = self.rel(file);
					self.findings.push(format!(
						"{rel}:{}: {name}! keeps state outside the owner states",
						token.line
					));
					i = item_end(tokens, at + 2, end);
					continue;
				}
				_ => {}
			}
			i = at + 1;
		}
	}

	/// A static declared at `at`, outside test code.
	fn statik(&mut self, file: &Path, tokens: &[Token], at: usize, end: usize) {
		let mutable = tokens.get(at + 1).and_then(Token::ident) == Some("mut");
		let name_at = at + 1 + usize::from(mutable);
		let Some(name) = tokens.get(name_at).and_then(Token::ident) else {
			return;
		};
		if !tokens.get(name_at + 1).is_some_and(|t| t.is(b':')) {
			return;
		}
		// The declared type: to its `=` or `;`, outside brackets.
		let mut k = name_at + 2;
		let mut kinds = Vec::new();
		while k < end && !tokens[k].is(b'=') && !tokens[k].is(b';') {
			if tokens[k].is(b'(') || tokens[k].is(b'[') {
				let close = closing(tokens, k, end);
				kinds.extend(tokens[k..close].iter().filter_map(Token::ident));
				k = close;
			} else if let Some(ident) = tokens[k].ident() {
				kinds.push(ident);
			}
			k += 1;
		}
		let interior = kinds
			.iter()
			.find(|t| INTERIOR.contains(t) || t.starts_with("Atomic"));
		let why = match (mutable, interior) {
			(true, _) => "a static mut".to_owned(),
			(false, Some(kind)) => format!("a static with a {kind}"),
			(false, None) => return,
		};
		let rel = self.rel(file);
		if self.allowed.contains(&(rel.as_str(), name)) {
			self.used.insert((rel, name.to_owned()));
			return;
		}
		self.findings.push(format!(
			"{rel}:{}: {name}, {why}, keeps state outside the owner states",
			tokens[at].line
		));
	}
}

/// Every `.rs` file below `dir`.
fn sources(dir: &Path, out: &mut Vec<PathBuf>) {
	let Ok(entries) = fs::read_dir(dir) else {
		return;
	};
	for entry in entries.flatten() {
		let path = entry.path();
		if entry.file_type().is_ok_and(|t| t.is_dir()) {
			sources(&path, out);
		} else if path.extension().is_some_and(|e| e == "rs") {
			out.push(path);
		}
	}
}

/// The findings of the game crates in the repository at `root`, with the
/// statics of `allowed` allowed.
pub fn scan(root: &Path, allowed: &[(&str, &str)]) -> Vec<String> {
	let mut scan = Scan {
		root,
		allowed,
		used: BTreeSet::new(),
		visited: BTreeSet::new(),
		findings: Vec::new(),
	};
	for name in CRATES {
		let src = root.join("crates").join(name).join("src");
		let mut roots = vec![src.join("lib.rs"), src.join("main.rs")];
		let mut bins = Vec::new();
		sources(&src.join("bin"), &mut bins);
		roots.extend(bins);
		for file in roots.iter().filter(|f| f.is_file()) {
			scan.file(file, true, false);
		}
		// A file no module declares is checked as the crate's code.
		let mut all = Vec::new();
		sources(&src, &mut all);
		all.sort();
		for file in all {
			scan.file(&file, false, false);
		}
	}
	for (file, name) in allowed {
		if !scan.used.contains(&(file.to_string(), name.to_string())) {
			scan.findings.push(format!(
				"{file}: the allowed static {name} is not there: drop it from the list"
			));
		}
	}
	scan.findings
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn the_game_crates_keep_no_state_in_statics() {
		let found = scan(&crate::files::repository(), ALLOWED);
		assert!(
			found.is_empty(),
			"{}\n{} findings: the game's state belongs in its owner states (tools/checks/src/statics.rs)",
			found.join("\n"),
			found.len()
		);
	}

	/// A repository of the game crates made for the scanner.
	struct Made {
		root: tempfile::TempDir,
	}

	impl Made {
		fn new() -> Self {
			let made = Made {
				root: tempfile::tempdir().unwrap(),
			};
			made.put("crates/game/src/lib.rs", "");
			made
		}

		fn put(&self, rel: &str, text: &str) {
			let path = self.root.path().join(rel);
			fs::create_dir_all(path.parent().unwrap()).unwrap();
			fs::write(path, text).unwrap();
		}

		fn scan(&self) -> Vec<String> {
			scan(self.root.path(), &[])
		}
	}

	/// The findings of `text` as a game crate's root.
	fn findings(text: &str) -> Vec<String> {
		let made = Made::new();
		made.put("crates/game/src/lib.rs", text);
		made.scan()
	}

	#[test]
	fn each_banned_form_fails() {
		for text in [
			"static A: Mutex<u8> = Mutex::new(0);",
			"pub static A: std::sync::RwLock<Vec<u8>> = RwLock::new(Vec::new());",
			"pub(crate) static A: OnceLock<u8> = OnceLock::new();",
			"static A: LazyLock<Player> = LazyLock::new(Player::default);",
			"static A: AtomicU32 = AtomicU32::new(0);",
			"static A: [AtomicBool; 4] = [const { AtomicBool::new(false) }; 4];",
			"static A: parking_lot::ReentrantMutex<()> = ReentrantMutex::new(());",
			"static A: (u8, Condvar) = (0, Condvar::new());",
			"static mut A: u32 = 0;",
			"thread_local! { static A: Cell<u8> = const { Cell::new(0) }; }",
			"fn f() -> u8 { static A: OnceLock<u8> = OnceLock::new(); *A.get_or_init(|| 1) }",
			"impl X { fn f(&self) { static A: Mutex<u8> = Mutex::new(0); } }",
			"mod inner { static A: Mutex<u8> = Mutex::new(0); }",
			"#[cfg(feature = \"testing\")] static A: Mutex<u8> = Mutex::new(0);",
			"#[cfg(any(test, unix))] static A: Mutex<u8> = Mutex::new(0);",
			"#[cfg(not(test))] static A: Mutex<u8> = Mutex::new(0);",
			"lazy_static! { static ref A: u8 = 0; }",
		] {
			assert_eq!(findings(text).len(), 1, "{text}: {:?}", findings(text));
		}
	}

	#[test]
	fn test_code_and_constants_pass() {
		for text in [
			"#[cfg(test)] mod tests { static A: Mutex<u8> = Mutex::new(0); }",
			"#[cfg(test)]\nstatic A: Mutex<u8> = Mutex::new(0);",
			"#[cfg(all(test, unix))] static A: Mutex<u8> = Mutex::new(0);",
			"#[test]\nfn t() { static A: Mutex<u8> = Mutex::new(0); }",
			"impl X {\n\t#[cfg(test)]\n\tfn f() { static A: Mutex<u8> = Mutex::new(0); }\n}",
			"fn f() { #[cfg(test)] static A: Mutex<u8> = Mutex::new(0); }",
			"#[cfg(test)] mod tests { thread_local! { static A: Cell<u8> = Cell::new(0); } }",
			"mod testing { static A: Mutex<u8> = Mutex::new(0); }",
			"static NAMES: &[&str] = &[\"Mutex\", \"static A: Mutex<u8>\"];",
			"static TABLE: [u32; 4] = [1, 2, 3, 4];",
			"fn f() -> &'static str { \"x\" }",
			"const C: Cell<u8> = Cell::new(0);",
			"// static A: Mutex<u8> = Mutex::new(0);\n/* static B: Mutex<u8> /* nested */ = x; */",
			"fn f() { let c = '\"'; let d = '\\''; let e = b'\"'; }\nstatic A: u8 = 0;",
			"const S: &str = r#\"static A: Mutex<u8> = \"# ;",
			"fn f<'a>(x: &'a u8) -> &'a u8 { x }",
			"/// static A: Mutex<u8>\nfn f() {}",
		] {
			assert_eq!(findings(text), Vec::<String>::new(), "{text}");
		}
	}

	#[test]
	fn test_modules_in_files_pass() {
		let made = Made::new();
		made.put(
			"crates/game/src/lib.rs",
			"pub mod testing;\n#[cfg(test)]\nmod tests;\npub mod a;\n",
		);
		made.put(
			"crates/game/src/testing.rs",
			"pub mod rules;\nstatic A: Mutex<u8> = Mutex::new(0);",
		);
		made.put(
			"crates/game/src/testing/rules.rs",
			"static running: Mutex<usize> = Mutex::new(0);",
		);
		made.put(
			"crates/game/src/tests.rs",
			"mod deep;\nstatic A: Mutex<u8> = Mutex::new(0);",
		);
		made.put(
			"crates/game/src/tests/deep.rs",
			"static A: Mutex<u8> = Mutex::new(0);",
		);
		made.put(
			"crates/game/src/a.rs",
			"#[cfg(test)]\nmod system_tests;\nmod b;\n",
		);
		made.put(
			"crates/game/src/a/system_tests.rs",
			"static OUT: Mutex<String> = Mutex::new(String::new());",
		);
		made.put(
			"crates/game/src/a/b/mod.rs",
			"mod c;\n#[cfg(test)]\n#[path = \"helpers_tests.rs\"]\nmod helpers;\n",
		);
		made.put(
			"crates/game/src/a/b/helpers_tests.rs",
			"static A: Mutex<u8> = Mutex::new(0);",
		);
		made.put(
			"crates/game/src/a/b/c.rs",
			"static A: Mutex<u8> = Mutex::new(0);",
		);
		let found = made.scan();
		assert_eq!(found.len(), 1, "{found:?}");
		assert!(
			found[0].starts_with("crates/game/src/a/b/c.rs:1: A"),
			"{found:?}"
		);
	}

	#[test]
	fn the_allowed_statics_pass_and_stale_ones_fail() {
		let made = Made::new();
		made.put(
			"crates/game/src/lib.rs",
			"fn f() { static mode: OnceLock<u8> = OnceLock::new(); }",
		);
		let root = made.root.path();
		assert!(scan(root, &[("crates/game/src/lib.rs", "mode")]).is_empty());
		let stale = scan(
			root,
			&[
				("crates/game/src/lib.rs", "mode"),
				("crates/game/src/lib.rs", "gone"),
			],
		);
		assert_eq!(stale.len(), 1, "{stale:?}");
	}
}
