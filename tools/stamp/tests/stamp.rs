//! civ3-stamp against git and tools/hooks/inputs-tree.sh, on repositories
//! and copies made for each test: the commit stamp is
//! `git rev-parse --short HEAD`'s where the tree has a .git of its own and
//! "unknown" elsewhere, the stamps' file is written only when they change,
//! and on Unix, where the script runs, the inputs key is the script's for
//! every kind of tree and change it keys.

use std::path::{Path, PathBuf};
use std::process::Command;

use tempfile::TempDir;

/// A scratch directory with a home of its own, so that git, the script and
/// the tool read only the test's git configuration, none of the user's or
/// the system's.
struct Scratch {
	dir: TempDir,
}

impl Scratch {
	fn new() -> Scratch {
		let dir = tempfile::Builder::new()
			.prefix("stamp-")
			.tempdir_in(env!("CARGO_TARGET_TMPDIR"))
			.unwrap();
		std::fs::create_dir_all(dir.path().join("home/.config")).unwrap();
		Scratch { dir }
	}

	fn path(&self, rel: &str) -> PathBuf {
		self.dir.path().join(rel)
	}

	fn home(&self) -> PathBuf {
		self.path("home")
	}

	fn command(&self, program: impl AsRef<std::ffi::OsStr>) -> Command {
		let mut cmd = Command::new(program);
		cmd.env("HOME", self.home())
			.env("XDG_CONFIG_HOME", self.home().join(".config"))
			.env("GIT_CONFIG_NOSYSTEM", "1")
			.env("GIT_AUTHOR_NAME", "test")
			.env("GIT_AUTHOR_EMAIL", "test@example.invalid")
			.env("GIT_COMMITTER_NAME", "test")
			.env("GIT_COMMITTER_EMAIL", "test@example.invalid");
		for var in [
			"GIT_DIR",
			"GIT_WORK_TREE",
			"GIT_COMMON_DIR",
			"GIT_INDEX_FILE",
			"GIT_OBJECT_DIRECTORY",
			"GIT_ALTERNATE_OBJECT_DIRECTORIES",
			"GIT_CONFIG_GLOBAL",
		] {
			cmd.env_remove(var);
		}
		cmd
	}

	/// Runs git in `dir` and returns its output.
	fn git(&self, dir: &Path, args: &[&str]) -> String {
		run(self.command("git").arg("-C").arg(dir).args(args))
	}

	/// A repository at `rel` whose first commit holds `files`.
	fn repo(&self, rel: &str, files: &[(&str, &str)]) -> PathBuf {
		let repo = self.path(rel);
		std::fs::create_dir_all(&repo).unwrap();
		self.git(&repo, &["init", "-q", "-b", "main"]);
		for (name, text) in files {
			write(&repo, name, text);
		}
		self.commit(&repo, "start");
		repo
	}

	fn commit(&self, repo: &Path, message: &str) {
		self.git(repo, &["add", "-A"]);
		self.git(repo, &["commit", "-q", "--allow-empty", "-m", message]);
	}

	/// `git archive HEAD` of `repo`, unpacked at `to`.
	fn archive(&self, repo: &Path, to: &Path) {
		let tar = to.with_extension("tar");
		self.git(repo, &["archive", "-o", tar.to_str().unwrap(), "HEAD"]);
		std::fs::create_dir_all(to).unwrap();
		run(Command::new("tar").arg("-xf").arg(&tar).arg("-C").arg(to));
		std::fs::remove_file(tar).unwrap();
	}

	/// The tool's stamps for `source`, written to `out`.
	fn stamp(&self, source: &Path, out: &Path) -> String {
		run(self
			.command(env!("CARGO_BIN_EXE_civ3-stamp"))
			.arg(source)
			.arg(out));
		std::fs::read_to_string(out).unwrap()
	}

	fn tool_key(&self, dir: &Path) -> String {
		run(self
			.command(env!("CARGO_BIN_EXE_civ3-stamp"))
			.arg("--inputs-key")
			.arg(dir))
	}
}

fn run(cmd: &mut Command) -> String {
	let out = cmd.output().unwrap();
	assert!(
		out.status.success(),
		"{cmd:?}: {}{}",
		String::from_utf8_lossy(&out.stdout),
		String::from_utf8_lossy(&out.stderr)
	);
	String::from_utf8(out.stdout).unwrap().trim().to_owned()
}

fn write(dir: &Path, rel: &str, text: &str) {
	let path = dir.join(rel);
	std::fs::create_dir_all(path.parent().unwrap()).unwrap();
	std::fs::write(path, text).unwrap();
}

/// The stamp that the constant `name` holds in a stamps' file.
fn stamp_of<'a>(stamps: &'a str, name: &str) -> &'a str {
	let from = &stamps[stamps.find(&format!("const {name}: &str = \"")).unwrap()..];
	let open = from.find('"').unwrap() + 1;
	let close = open + from[open..].find('"').unwrap();
	&from[open..close]
}

fn commit_stamp(stamps: &str) -> &str {
	stamp_of(stamps, "COMMIT")
}

#[test]
fn a_tree_without_git_has_no_commit() {
	let scratch = Scratch::new();
	let copy = scratch.path("copy");
	write(&copy, "a.txt", "hello\n");
	let stamps = scratch.stamp(&copy, &scratch.path("copy.rs"));
	assert_eq!(commit_stamp(&stamps), "unknown");
	assert_eq!(stamp_of(&stamps, "INPUTS_KEY"), scratch.tool_key(&copy));
	assert_eq!(scratch.tool_key(&copy).len(), 40);
}

#[test]
fn a_checkout_has_its_short_hash() {
	let scratch = Scratch::new();
	let repo = scratch.repo("repo", &[("a.txt", "hello\n")]);
	let stamps = scratch.stamp(&repo, &scratch.path("repo.rs"));
	let hash = scratch.git(&repo, &["rev-parse", "--short", "HEAD"]);
	assert_eq!(hash.len(), 7, "a tiny repository's abbreviation");
	assert_eq!(commit_stamp(&stamps), hash);
	scratch.git(&repo, &["config", "core.abbrev", "12"]);
	let stamps = scratch.stamp(&repo, &scratch.path("repo.rs"));
	assert_eq!(
		commit_stamp(&stamps),
		scratch.git(&repo, &["rev-parse", "--short", "HEAD"])
	);
	assert_eq!(commit_stamp(&stamps).len(), 12);
}

#[test]
fn this_checkout_has_gits_short_hash() {
	let scratch = Scratch::new();
	let source = Path::new(env!("CARGO_MANIFEST_DIR")).join("../..");
	let stamps = scratch.stamp(&source, &scratch.path("source.rs"));
	let expected = if source.join(".git").exists() {
		let hash = scratch.git(&source, &["rev-parse", "--short", "HEAD"]);
		let dirty = !scratch
			.git(
				&source,
				&[
					"status",
					"--porcelain",
					"--untracked-files=all",
					"--",
					".",
					":(top,glob,exclude)**/*.md",
				],
			)
			.is_empty();
		if dirty { format!("{hash}-dirty") } else { hash }
	} else {
		"unknown".to_owned()
	};
	assert_eq!(commit_stamp(&stamps), expected);
}

#[test]
fn a_dirty_checkout_marks_its_commit() {
	let scratch = Scratch::new();
	let repo = scratch.repo(
		"repo",
		&[
			("a.txt", "hello\n"),
			("README.md", "readme\n"),
			(".gitignore", "*.tmp\n"),
		],
	);
	let out = scratch.path("repo.rs");
	let hash = scratch.git(&repo, &["rev-parse", "--short", "HEAD"]);
	assert_eq!(commit_stamp(&scratch.stamp(&repo, &out)), hash);

	// Modifying, staging, or reverting a tracked input flips -dirty.
	write(&repo, "a.txt", "changed\n");
	assert_eq!(
		commit_stamp(&scratch.stamp(&repo, &out)),
		format!("{hash}-dirty")
	);
	scratch.git(&repo, &["add", "a.txt"]);
	assert_eq!(
		commit_stamp(&scratch.stamp(&repo, &out)),
		format!("{hash}-dirty")
	);
	scratch.commit(&repo, "update a");
	let hash = scratch.git(&repo, &["rev-parse", "--short", "HEAD"]);
	assert_eq!(commit_stamp(&scratch.stamp(&repo, &out)), hash);

	// Deleting a tracked input or adding an untracked input marks dirty.
	std::fs::remove_file(repo.join("a.txt")).unwrap();
	assert_eq!(
		commit_stamp(&scratch.stamp(&repo, &out)),
		format!("{hash}-dirty")
	);
	write(&repo, "a.txt", "changed\n");
	assert_eq!(commit_stamp(&scratch.stamp(&repo, &out)), hash);
	write(&repo, "new.txt", "new\n");
	assert_eq!(
		commit_stamp(&scratch.stamp(&repo, &out)),
		format!("{hash}-dirty")
	);
	std::fs::remove_file(repo.join("new.txt")).unwrap();
	assert_eq!(commit_stamp(&scratch.stamp(&repo, &out)), hash);

	// Ignored files and Markdown files are no build inputs.
	write(&repo, "scratch.tmp", "ignored\n");
	write(&repo, "README.md", "edited\n");
	write(&repo, "notes.md", "untracked\n");
	assert_eq!(commit_stamp(&scratch.stamp(&repo, &out)), hash);
}

#[test]
fn unchanged_stamps_leave_the_file_alone() {
	let scratch = Scratch::new();
	let repo = scratch.repo("repo", &[("a.txt", "hello\n")]);
	let out = scratch.path("repo.rs");
	let first = scratch.stamp(&repo, &out);
	let old = std::time::SystemTime::UNIX_EPOCH + std::time::Duration::from_secs(1_000_000_000);
	std::fs::File::options()
		.write(true)
		.open(&out)
		.unwrap()
		.set_modified(old)
		.unwrap();
	assert_eq!(scratch.stamp(&repo, &out), first);
	assert_eq!(std::fs::metadata(&out).unwrap().modified().unwrap(), old);
	write(&repo, "a.txt", "changed\n");
	assert_ne!(
		scratch.stamp(&repo, &out),
		first,
		"a change to the tree changes the key"
	);
	assert_ne!(std::fs::metadata(&out).unwrap().modified().unwrap(), old);
}

#[test]
fn a_subdirectory_without_its_own_git_has_no_commit() {
	let s = Scratch::new();
	let repo = s.repo("repo", &[("sub/a.txt", "hello\n")]);
	let stamps = s.stamp(&repo.join("sub"), &s.path("sub.rs"));
	assert_eq!(commit_stamp(&stamps), "unknown");
}

#[test]
fn a_linked_worktree_has_its_short_hash() {
	let scratch = Scratch::new();
	let repo = scratch.repo("repo", &[("a.txt", "hello\n")]);
	let worktree = scratch.path("worktree");
	scratch.git(
		&repo,
		&[
			"worktree",
			"add",
			"-q",
			"--detach",
			worktree.to_str().unwrap(),
			"HEAD",
		],
	);
	let stamps = scratch.stamp(&worktree, &scratch.path("worktree.rs"));
	assert_eq!(
		commit_stamp(&stamps),
		scratch.git(&repo, &["rev-parse", "--short", "HEAD"])
	);
}

#[test]
fn an_archive_copy_has_no_commit_and_its_commits_key() {
	let scratch = Scratch::new();
	let repo = scratch.repo(
		"repo",
		&[("a.txt", "hello\n"), ("docs/notes.md", "notes\n")],
	);
	let copy = scratch.path("copy");
	scratch.archive(&repo, &copy);
	let stamps = scratch.stamp(&copy, &scratch.path("copy.rs"));
	assert_eq!(commit_stamp(&stamps), "unknown");
	assert_eq!(scratch.tool_key(&copy), scratch.tool_key(&repo));
}

#[test]
fn a_build_watches_what_can_change_its_stamps() {
	let s = Scratch::new();
	let repo = s.repo(
		"repo",
		&[
			("Cargo.toml", "[workspace]\n"),
			("README.md", "readme\n"),
			("src/lib.rs", "// lib\n"),
			("src/deep/a.rs", "// a\n"),
			("tools/run.sh", "#!/bin/sh\n"),
			("tools/test/b.sh", "#!/bin/sh\n"),
			(".gitignore", "/tools/out/\n"),
		],
	);
	write(&repo, "tools/out/x.o", "object\n");
	let watched = civ3_stamp::stamps(&repo).watched;
	let has = |rel: &str| watched.contains(&repo.join(rel));
	for rel in [
		"src",
		"tools/test",
		"tools/run.sh",
		"Cargo.toml",
		".gitignore",
		".git/HEAD",
		".git/refs/heads/main",
	] {
		assert!(has(rel), "{rel} in {watched:?}");
	}
	for rel in [
		"",
		"tools",
		"tools/out",
		"tools/out/x.o",
		"src/lib.rs",
		"README.md",
	] {
		assert!(!has(rel), "{rel} not in {watched:?}");
	}
}

/// The inputs key against the script's.
#[cfg(unix)]
mod agreement {
	use std::os::unix::fs::{PermissionsExt, symlink};

	use super::*;

	impl Scratch {
		/// inputs-tree.sh run in `dir`.
		fn script(&self, dir: &Path, args: &[&std::ffi::OsStr]) -> String {
			let script = Path::new(env!("CARGO_MANIFEST_DIR")).join("../hooks/inputs-tree.sh");
			run(self
				.command("bash")
				.current_dir(dir)
				.arg(script)
				.args(args)
				.env("TMPDIR", self.path("")))
		}

		/// The key of `dir`, which the tool and the script agree on.
		fn key(&self, dir: &Path) -> String {
			let script = self.script(dir, &["--worktree".as_ref(), dir.as_os_str()]);
			assert_eq!(
				self.tool_key(dir),
				script,
				"the tool's key of {} is the script's",
				dir.display()
			);
			script
		}

		/// The key of HEAD's commit in `repo`.
		fn commit_key(&self, repo: &Path) -> String {
			self.script(repo, &["HEAD".as_ref()])
		}
	}

	fn chmod(path: &Path, mode: u32) {
		std::fs::set_permissions(path, std::fs::Permissions::from_mode(mode)).unwrap();
	}

	/// A repository of the kinds of file a tree holds: nested, executable,
	/// a link, binary, Markdown and its ignore file.
	fn sample(s: &Scratch, rel: &str) -> PathBuf {
		let repo = s.repo(
			rel,
			&[
				("src/lib.rs", "fn main() {}\n"),
				("src/a-b.rs", "// sorts before src/\n"),
				("src.txt", "sorts after src/\n"),
				("tools/run.sh", "#!/bin/sh\n"),
				("docs/notes.md", "# notes\n"),
				("README.md", "readme\n"),
				("data/deep/er/table.txt", "1\t2\r\n3\t4\r\n"),
				(".gitignore", "/build*/\n*.log\n"),
			],
		);
		chmod(&repo.join("tools/run.sh"), 0o755);
		std::fs::write(repo.join("data/blob.bin"), b"\0\x01\r\n\xff").unwrap();
		symlink("src/lib.rs", repo.join("link")).unwrap();
		s.commit(&repo, "kinds");
		repo
	}

	#[test]
	fn a_clean_checkout_has_its_commits_key() {
		let s = Scratch::new();
		let repo = sample(&s, "repo");
		assert_eq!(s.key(&repo), s.commit_key(&repo));
	}

	#[test]
	fn each_change_to_a_checkout_changes_the_key() {
		let scratch = Scratch::new();
		let repo = sample(&scratch, "repo");
		let mut keys = vec![scratch.key(&repo)];
		let mut change = |what: &str, f: &dyn Fn()| {
			f();
			let key = scratch.key(&repo);
			assert!(!keys.contains(&key), "{what} changes the key");
			keys.push(key);
		};
		change("a modified file", &|| {
			write(&repo, "src/lib.rs", "fn main() { loop {} }\n")
		});
		change("an untracked file", &|| {
			write(&repo, "src/new.rs", "// new\n")
		});
		change("a deleted file", &|| {
			std::fs::remove_file(repo.join("src.txt")).unwrap()
		});
		change("an executable bit", &|| {
			chmod(&repo.join("src/a-b.rs"), 0o755)
		});
		change("a lost executable bit", &|| {
			chmod(&repo.join("tools/run.sh"), 0o644)
		});
		change("a link's new target", &|| {
			std::fs::remove_file(repo.join("link")).unwrap();
			symlink("src/new.rs", repo.join("link")).unwrap();
		});
		change("a file that became a link", &|| {
			std::fs::remove_file(repo.join("data/blob.bin")).unwrap();
			symlink("../src", repo.join("data/blob.bin")).unwrap();
		});
		change("a deleted directory", &|| {
			std::fs::remove_dir_all(repo.join("data/deep")).unwrap()
		});
		let before = scratch.key(&repo);
		write(&repo, "README.md", "more\n");
		write(&repo, "src/more.md", "new notes\n");
		std::fs::remove_file(repo.join("docs/notes.md")).unwrap();
		assert_eq!(scratch.key(&repo), before, "Markdown is no input");
		scratch.commit(&repo, "all of it");
		assert_eq!(scratch.commit_key(&repo), before);
	}

	#[test]
	fn ignored_files_are_no_input_but_tracked_ones_are() {
		let scratch = Scratch::new();
		let repo = sample(&scratch, "repo");
		let clean = scratch.key(&repo);
		write(&repo, "build/out.o", "object\n");
		write(&repo, "build-release/deep/out.o", "object\n");
		write(&repo, "run.log", "log\n");
		write(&repo, "src/.gitignore", "*.tmp\n!keep.tmp\n");
		let with_ignore_file = scratch.key(&repo);
		assert_ne!(
			with_ignore_file, clean,
			"an untracked .gitignore is an input"
		);
		write(&repo, "src/scratch.tmp", "scratch\n");
		write(&repo, "src/sub/deeper.tmp", "scratch\n");
		assert_eq!(
			scratch.key(&repo),
			with_ignore_file,
			"ignored files are no input"
		);
		write(&repo, "src/keep.tmp", "kept\n");
		let kept = scratch.key(&repo);
		assert_ne!(
			kept, with_ignore_file,
			"a negated pattern's file is an input"
		);
		// A tracked file that an ignore file names stays an input.
		write(&repo, "build/tracked.txt", "tracked\n");
		scratch.git(&repo, &["add", "-f", "build/tracked.txt"]);
		scratch.commit(&repo, "tracked under build/");
		let tracked = scratch.key(&repo);
		assert_ne!(tracked, kept);
		write(&repo, "build/tracked.txt", "changed\n");
		let changed = scratch.key(&repo);
		assert_ne!(
			changed, tracked,
			"a change to an ignored tracked file is one"
		);
		write(&repo, "build/untracked.txt", "untracked\n");
		assert_eq!(
			scratch.key(&repo),
			changed,
			"an untracked file beside it is still ignored"
		);
	}

	#[test]
	fn info_exclude_and_the_users_excludes_are_read() {
		let scratch = Scratch::new();
		let repo = sample(&scratch, "repo");
		let clean = scratch.key(&repo);
		write(&repo, "local.scratch", "mine\n");
		write(&repo, "global.scratch", "mine\n");
		write(&repo, "configured.scratch", "mine\n");
		assert_ne!(scratch.key(&repo), clean);
		write(&repo, ".git/info/exclude", "local.scratch\n");
		// The default excludes file, while core.excludesFile is unset.
		write(&scratch.home(), ".config/git/ignore", "global.scratch\n");
		let unconfigured = scratch.key(&repo);
		assert_ne!(unconfigured, clean);
		write(
			&scratch.home(),
			".gitconfig",
			"[core]\n\texcludesFile = ~/excludes\n",
		);
		write(&scratch.home(), "excludes", "configured.scratch\n");
		let configured = scratch.key(&repo);
		assert_ne!(
			configured, unconfigured,
			"a configured excludes file replaces the default one"
		);
		write(
			&scratch.home(),
			"excludes",
			"configured.scratch\nglobal.scratch\n",
		);
		assert_eq!(scratch.key(&repo), clean);
	}

	#[test]
	fn a_linked_worktree_reads_the_common_exclude() {
		let scratch = Scratch::new();
		let repo = sample(&scratch, "repo");
		let worktree = scratch.path("worktree");
		scratch.git(
			&repo,
			&[
				"worktree",
				"add",
				"-q",
				"--detach",
				worktree.to_str().unwrap(),
				"HEAD",
			],
		);
		assert_eq!(scratch.key(&worktree), scratch.key(&repo));
		write(&repo, ".git/info/exclude", "*.scratch\n");
		write(&worktree, "x.scratch", "mine\n");
		assert_eq!(scratch.key(&worktree), scratch.key(&repo));
		write(&worktree, "src/lib.rs", "fn main() { loop {} }\n");
		assert_ne!(scratch.key(&worktree), scratch.key(&repo));
	}

	#[test]
	fn a_copy_without_git_reads_only_its_own_ignore_files() {
		let scratch = Scratch::new();
		let repo = sample(&scratch, "repo");
		let commit = scratch.commit_key(&repo);
		let copy = scratch.path("copy");
		scratch.archive(&repo, &copy);
		assert_eq!(scratch.key(&copy), commit);
		write(&copy, "build/out.o", "object\n");
		assert_eq!(scratch.key(&copy), commit, "its own .gitignore holds");
		// None of the user's ignore files apply to a copy.
		write(&scratch.home(), ".config/git/ignore", "*.scratch\n");
		write(&copy, "x.scratch", "mine\n");
		assert_ne!(scratch.key(&copy), commit);
		std::fs::remove_file(copy.join("x.scratch")).unwrap();
		// A copy inside a checkout is no part of it, nor it of the checkout.
		let inner = repo.join("inner");
		scratch.archive(&repo, &inner);
		assert_eq!(scratch.key(&inner), commit);
		write(&repo, ".git/info/exclude", "/inner/\n");
		assert_eq!(scratch.key(&repo), commit);
	}

	#[test]
	fn line_endings_and_modes_that_git_leaves_to_the_index_keep_the_key() {
		let scratch = Scratch::new();
		let repo = sample(&scratch, "repo");
		write(
			&repo,
			".gitattributes",
			"*.dat binary\n*.crlf text eol=crlf\n",
		);
		write(&repo, "table.dat", "a\r\nb\r\n");
		write(&repo, "notes.crlf", "a\nb\n");
		scratch.commit(&repo, "attributes");
		let clean = scratch.key(&repo);
		// A Windows checkout: CRLF in text files, no executable bits.
		scratch.git(&repo, &["config", "core.autocrlf", "true"]);
		scratch.git(&repo, &["config", "core.fileMode", "false"]);
		write(&repo, "src/lib.rs", "fn main() {}\r\n");
		write(&repo, "src.txt", "sorts after src/\r\n");
		write(&repo, "notes.crlf", "a\r\nb\r\n");
		chmod(&repo.join("tools/run.sh"), 0o644);
		chmod(&repo.join("src/lib.rs"), 0o755);
		// A link checked out as a file of its target's name (core.symlinks).
		scratch.git(&repo, &["config", "core.symlinks", "false"]);
		std::fs::remove_file(repo.join("link")).unwrap();
		write(&repo, "link", "src/lib.rs");
		assert_eq!(scratch.key(&repo), clean);
		// A new file's CRLF become LF; a committed file's CRLF stay.
		write(&repo, "new.txt", "new\n");
		let new = scratch.key(&repo);
		write(&repo, "new.txt", "new\r\n");
		assert_eq!(scratch.key(&repo), new);
		write(&repo, "data/deep/er/table.txt", "1\t2\r\n3\t4\r\n5\r\n");
		assert_ne!(scratch.key(&repo), new);
	}

	#[test]
	fn an_embedded_repository_is_its_commit() {
		let scratch = Scratch::new();
		let repo = sample(&scratch, "repo");
		let clean = scratch.key(&repo);
		let inner = scratch.repo("repo/vendor/inner", &[("x.txt", "x\n")]);
		let embedded = scratch.key(&repo);
		assert_ne!(embedded, clean);
		write(&inner, "x.txt", "changed\n");
		assert_eq!(scratch.key(&repo), embedded, "only its commit counts");
		scratch.commit(&inner, "moved on");
		assert_ne!(scratch.key(&repo), embedded);
	}

	#[test]
	fn a_repository_without_commits_keys_what_it_holds() {
		let scratch = Scratch::new();
		let repo = scratch.path("repo");
		std::fs::create_dir_all(&repo).unwrap();
		scratch.git(&repo, &["init", "-q", "-b", "main"]);
		assert_eq!(
			scratch.key(&repo),
			"4b825dc642cb6eb9a060e54bf8d69288fbee4904"
		);
		write(&repo, "a.txt", "hello\n");
		write(&repo, ".gitignore", "*.o\n");
		write(&repo, "b.o", "object\n");
		scratch.key(&repo);
	}

	#[test]
	fn this_checkout_has_the_scripts_key() {
		let s = Scratch::new();
		let source = Path::new(env!("CARGO_MANIFEST_DIR")).join("../..");
		s.key(&source.canonicalize().unwrap());
	}
}
