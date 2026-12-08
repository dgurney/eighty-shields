//! The inputs key: the id of the git tree of what is on disk in a source
//! tree, without its Markdown, the same that `tools/hooks/inputs-tree.sh
//! --worktree` gives. A checkout's key is that of its HEAD's tree after
//! `git add -A`: tracked files as they are on disk (ignored ones too),
//! deleted ones gone, and untracked ones that no ignore file names, each
//! through the clean side of git's filters and with the mode git would give
//! it. A copy without git of its own (a `git archive` copy, Boat's snapshot)
//! holds what a commit gave it, so it is read with only its own .gitignore
//! files and none of the user's git configuration, as the script reads it.

use std::collections::BTreeSet;
use std::path::{Path, PathBuf};

use gix::ObjectId;
use gix::bstr::{BStr, BString, ByteSlice};
use gix::filter::plumbing as filter;
use gix::index::entry::Mode;
use gix::objs::tree::EntryKind;
use gix::worktree::stack::state;

use crate::Error;

/// The source tree in a directory.
pub enum Source {
	Checkout(Box<gix::Repository>),
	Copy(PathBuf),
}

impl Source {
	pub fn open(dir: &Path) -> Result<Source, Error> {
		// Only the directory's own .git, a directory or a linked worktree's
		// file: a copy inside a checkout is no part of it.
		if dir.join(".git").exists() {
			let repo = gix::open(dir).map_err(|e| format!("{}: {e}", dir.display()))?;
			Ok(Source::Checkout(Box::new(repo)))
		} else {
			Ok(Source::Copy(dir.to_owned()))
		}
	}

	/// HEAD's short hash, as `git rev-parse --short HEAD` gives it: of
	/// `core.abbrev` digits, or as many as the repository's packed objects
	/// call for and no fewer than 7, more where that is ambiguous.
	pub fn commit(&self) -> Option<String> {
		let Source::Checkout(repo) = self else {
			return None;
		};
		Some(repo.head_id().ok()?.shorten().ok()?.to_string())
	}

	pub fn inputs_key(&self) -> Result<ObjectId, Error> {
		Ok(self.inputs()?.key)
	}

	/// The inputs key, and the paths whose change can change it or the
	/// commit, for a build to take the stamps again only when one changes.
	pub fn inputs(&self) -> Result<Inputs, Error> {
		let mut tree = match self {
			Source::Checkout(repo) => Tree::checkout(repo)?,
			Source::Copy(dir) => Tree::copy(dir)?,
		};
		let mut entries = tree.entries()?;
		entries.retain(|(path, _)| !is_markdown(path.as_ref()));
		let dirty =
			matches!(self, Source::Checkout(_)) && entries_differ_from_index(&entries, &tree.index);
		let tracked = (tree.index.entries().iter())
			.map(|e| e.path(&tree.index).to_owned())
			.filter(|path| !is_markdown(path.as_ref()));
		let inputs: BTreeSet<BString> = entries
			.iter()
			.map(|(path, _)| path.clone())
			.chain(tracked)
			.collect();
		let mut watched = watched_tree(&tree.workdir, &inputs, &tree.ignored)?;
		if let Source::Checkout(repo) = self {
			watched.extend(watched_git(repo)?);
		}
		Ok(Inputs {
			key: tree_id(&entries)?,
			dirty,
			watched,
		})
	}
}

/// The inputs key of a tree, whether its inputs differ from HEAD, and where
/// its changes show.
pub struct Inputs {
	pub key: ObjectId,
	pub dirty: bool,
	pub watched: Vec<PathBuf>,
}

fn entries_differ_from_index(entries: &[Entry], index: &gix::index::State) -> bool {
	let mut head: Vec<Entry> = (index.entries().iter())
		.filter_map(|e| {
			let path = e.path(index);
			(!is_markdown(path)).then(|| (path.to_owned(), (mode_kind(e.mode), e.id)))
		})
		.collect();
	head.sort_by(|a, b| a.0.cmp(&b.0));
	entries != head
}

fn mode_kind(mode: Mode) -> EntryKind {
	match mode {
		Mode::FILE_EXECUTABLE => EntryKind::BlobExecutable,
		Mode::SYMLINK => EntryKind::Link,
		Mode::COMMIT => EntryKind::Commit,
		_ => EntryKind::Blob,
	}
}

/// The tree's inputs as a build watches them: a directory with no ignored
/// path in it as a whole (its new and deleted files among its changes), else
/// each input in it. A directory that holds an ignored one, such as the
/// root's build outputs, can't be watched whole, as every build changes
/// what is in it: a new file at its own level shows at the next change that
/// is watched.
fn watched_tree(
	workdir: &Path,
	inputs: &BTreeSet<BString>,
	ignored: &[BString],
) -> Result<Vec<PathBuf>, Error> {
	let mut tainted = BTreeSet::new();
	for path in ignored {
		let mut dir = path.as_bstr();
		while let Some(slash) = dir.rfind_byte(b'/') {
			dir = dir[..slash].as_bstr();
			tainted.insert(dir.to_owned());
		}
	}
	let mut watched = BTreeSet::new();
	for path in inputs {
		let whole = (path.find_iter("/"))
			.map(|slash| path[..slash].as_bstr())
			.find(|dir| !tainted.contains(*dir));
		watched.insert(whole.unwrap_or(path.as_bstr()).to_owned());
	}
	(watched.iter())
		.map(|rel| Ok(workdir.join(gix::path::from_bstr(rel.as_bstr())?)))
		.collect()
}

/// What of a checkout's git decides its commit and how its files are read:
/// HEAD and the branch it names, the configuration files and the excludes.
fn watched_git(repo: &gix::Repository) -> Result<Vec<PathBuf>, Error> {
	let common = repo.common_dir();
	let mut paths = vec![
		repo.git_dir().join("HEAD"),
		common.join("packed-refs"),
		common.join("info"),
	];
	if let Some(name) = repo.head_name()? {
		// A packed branch's loose file is made where it moves.
		let branch = common.join(gix::path::from_bstr(name.as_bstr())?);
		match branch.exists() {
			true => paths.push(branch),
			false => paths.extend(branch.parent().map(Path::to_owned)),
		}
	}
	let config = repo.config_snapshot();
	paths.extend((config.plumbing().sections()).filter_map(|s| s.meta().path.clone()));
	for key in ["core.excludesFile", "core.attributesFile"] {
		paths.extend(config.trusted_path(key)?);
	}
	let xdg = std::env::var_os("XDG_CONFIG_HOME")
		.map(PathBuf::from)
		.or_else(|| gix::path::env::home_dir().map(|home| home.join(".config")));
	paths.extend(xdg.map(|dir| dir.join("git")));
	paths.retain(|path| path.exists());
	paths.sort();
	paths.dedup();
	Ok(paths)
}

/// The paths that are no input: what no build step and no test of the gate
/// reads, which inputs-tree.sh names as `:(top,glob)**/*.md`.
fn is_markdown(path: &BStr) -> bool {
	let name = path.rsplit_str("/").next().unwrap_or(path);
	name.ends_with(b".md")
}

type Entry = (BString, (EntryKind, ObjectId));

/// What `git add -A` reads a tree's files with.
struct Tree<'a> {
	workdir: PathBuf,
	/// HEAD's tree, which `git add -A` starts from: it decides what is
	/// tracked, and the modes and line endings of files that git's
	/// configuration leaves to the index.
	index: gix::index::State,
	excludes: gix::worktree::Stack,
	attributes: gix::worktree::Stack,
	filter: filter::Pipeline,
	caps: gix_fs::Capabilities,
	objects: &'a dyn gix::objs::Find,
	git_dir: PathBuf,
	current_dir: PathBuf,
	/// The ignored paths the walk found, a directory whole.
	ignored: Vec<BString>,
}

impl<'a> Tree<'a> {
	fn checkout(repo: &'a gix::Repository) -> Result<Tree<'a>, Error> {
		let head = repo.head_tree_id_or_empty()?.detach();
		let index = repo.index_from_tree(&head)?.into();
		let excludes = repo
			.excludes(
				&index,
				None,
				state::ignore::Source::WorktreeThenIdMappingIfNotSkipped,
			)?
			.detach();
		let attributes = repo
			.attributes_only(&index, state::attributes::Source::WorktreeThenIdMapping)?
			.detach();
		let filter = filter::Pipeline::new(
			repo.command_context()?,
			repo.object_hash(),
			gix::filter::Pipeline::options(repo)?,
		);
		Ok(Tree {
			workdir: repo
				.workdir()
				.ok_or("a checkout without a worktree")?
				.to_owned(),
			index,
			excludes,
			attributes,
			filter,
			caps: repo.filesystem_options()?,
			objects: &repo.objects,
			git_dir: gix::path::realpath(repo.git_dir())?,
			current_dir: repo.current_dir().to_owned(),
			ignored: Vec::new(),
		})
	}

	fn copy(dir: &Path) -> Result<Tree<'static>, Error> {
		// What `git init` finds of this host's file systems.
		let caps = gix_fs::Capabilities::default();
		let case = if caps.ignore_case {
			gix::glob::pattern::Case::Fold
		} else {
			gix::glob::pattern::Case::Sensitive
		};
		let excludes = gix::worktree::Stack::new(
			dir,
			gix::worktree::stack::State::IgnoreStack(state::Ignore::new(
				Default::default(),
				Default::default(),
				None,
				state::ignore::Source::WorktreeThenIdMappingIfNotSkipped,
				Default::default(),
			)),
			case,
			Vec::new(),
			Vec::new(),
		);
		let attributes = gix::worktree::Stack::new(
			dir,
			gix::worktree::stack::State::AttributesStack(state::Attributes::new(
				Default::default(),
				None,
				state::attributes::Source::WorktreeThenIdMapping,
				Default::default(),
			)),
			case,
			Vec::new(),
			Vec::new(),
		);
		Ok(Tree {
			workdir: dir.to_owned(),
			index: gix::index::State::new(gix::hash::Kind::Sha1),
			excludes,
			attributes,
			filter: filter::Pipeline::new(
				Default::default(),
				gix::hash::Kind::Sha1,
				Default::default(),
			),
			caps,
			objects: &gix::objs::find::Never,
			git_dir: dir.join(".git"),
			current_dir: std::env::current_dir()?,
			ignored: Vec::new(),
		})
	}

	/// The entries `git add -A` leaves in the index, by path.
	fn entries(&mut self) -> Result<Vec<Entry>, Error> {
		let mut out = std::collections::BTreeMap::new();
		let tracked: Vec<(BString, Mode, ObjectId)> = (self.index.entries().iter())
			.map(|e| (e.path(&self.index).to_owned(), e.mode, e.id))
			.collect();
		for (path, mode, id) in tracked {
			let full = self.workdir.join(gix::path::from_bstr(path.as_bstr())?);
			// A tracked file gone from the disk is deleted.
			let Ok(meta) = std::fs::symlink_metadata(&full) else {
				continue;
			};
			if mode == Mode::COMMIT && meta.is_dir() {
				// A submodule's directory without its repository is one
				// not checked out, which keeps its commit.
				let id = embedded_head(&full)?.unwrap_or(id);
				out.insert(path, (EntryKind::Commit, id));
			} else if let Some(entry) = self.disk_entry(path.as_bstr(), &full, &meta, Some(mode))? {
				out.insert(path, entry);
			}
		}
		for (path, kind) in self.untracked()? {
			let full = self.workdir.join(gix::path::from_bstr(path.as_bstr())?);
			match kind {
				// An embedded repository, as git adds one: its HEAD's commit.
				gix_dir::entry::Kind::Repository => {
					let id = embedded_head(&full)?
						.ok_or_else(|| format!("{}: no commit checked out", full.display()))?;
					out.insert(path, (EntryKind::Commit, id));
				}
				gix_dir::entry::Kind::File | gix_dir::entry::Kind::Symlink => {
					let meta = std::fs::symlink_metadata(&full)?;
					if let Some(entry) = self.disk_entry(path.as_bstr(), &full, &meta, None)? {
						out.insert(path, entry);
					}
				}
				gix_dir::entry::Kind::Directory | gix_dir::entry::Kind::Untrackable => {}
			}
		}
		Ok(out.into_iter().collect())
	}

	/// The untracked files, links and repositories that no ignore file
	/// names, as `git add -A` finds them; the ignored paths it passes are
	/// kept in `ignored`.
	fn untracked(&mut self) -> Result<Vec<(BString, gix_dir::entry::Kind)>, Error> {
		let mut pathspec = gix_pathspec::Search::from_specs(None, None, &self.workdir)?;
		let icase = self
			.caps
			.ignore_case
			.then(|| self.index.prepare_icase_backing());
		let mut found = gix_dir::walk::delegate::Collect::default();
		gix_dir::walk(
			&self.workdir,
			gix_dir::walk::Context {
				should_interrupt: None,
				git_dir_realpath: &self.git_dir,
				current_dir: &self.current_dir,
				index: &self.index,
				ignore_case_index_lookup: icase.as_ref(),
				pathspec: &mut pathspec,
				pathspec_attributes: &mut |_, _, _, _| false,
				excludes: Some(&mut self.excludes),
				objects: self.objects,
				explicit_traversal_root: Some(&self.workdir),
			},
			gix_dir::walk::Options {
				precompose_unicode: self.caps.precompose_unicode,
				ignore_case: self.caps.ignore_case,
				emit_untracked: gix_dir::walk::EmissionMode::Matching,
				emit_ignored: Some(gix_dir::walk::EmissionMode::CollapseDirectory),
				..Default::default()
			},
			&mut found,
		)?;
		let mut untracked = Vec::new();
		for (e, _) in found.unorded_entries {
			match e.status {
				gix_dir::entry::Status::Untracked => {
					untracked.extend(e.disk_kind.map(|k| (e.rela_path, k)))
				}
				gix_dir::entry::Status::Ignored(_) => self.ignored.push(e.rela_path),
				gix_dir::entry::Status::Pruned | gix_dir::entry::Status::Tracked => {}
			}
		}
		Ok(untracked)
	}

	/// The entry `git add` makes of the file or link at `path`, whose index
	/// entry has `index_mode`: git's `ce_mode_from_stat`, which keeps the
	/// index's mode where `core.fileMode` or `core.symlinks` say the disk's
	/// can't be trusted.
	fn disk_entry(
		&mut self,
		path: &BStr,
		full: &Path,
		meta: &std::fs::Metadata,
		index_mode: Option<Mode>,
	) -> Result<Option<(EntryKind, ObjectId)>, Error> {
		if meta.is_symlink() {
			let target = std::fs::read_link(full)?;
			let target = gix::path::to_unix_separators_on_windows(gix::path::into_bstr(target)?);
			return Ok(Some((EntryKind::Link, blob_id(&target)?)));
		}
		if !meta.is_file() {
			return Ok(None);
		}
		let kind = if !self.caps.symlink && index_mode == Some(Mode::SYMLINK) {
			EntryKind::Link
		} else if !self.caps.executable_bit {
			match index_mode {
				Some(Mode::FILE_EXECUTABLE) => EntryKind::BlobExecutable,
				_ => EntryKind::Blob,
			}
		} else if executable(meta) {
			EntryKind::BlobExecutable
		} else {
			EntryKind::Blob
		};
		let file = std::fs::File::open(full).map_err(|e| format!("{}: {e}", full.display()))?;
		let rela = gix::path::from_bstr(path)?;
		let (index, objects) = (&self.index, self.objects);
		let attributes = self.attributes.at_path(rela.as_ref(), None, objects)?;
		let mut clean = self.filter.convert_to_git(
			file,
			rela.as_ref(),
			&mut |_, out| {
				attributes.matching_attributes(out);
			},
			// git keeps a file's CRLF where the index's version has them.
			&mut |buf| {
				let Some(entry) = index.entry_by_path(path) else {
					return Ok(None);
				};
				let blob = objects.try_find(&entry.id, buf)?;
				Ok(blob.filter(|b| b.kind == gix::objs::Kind::Blob).map(|_| ()))
			},
		)?;
		let mut data = Vec::new();
		std::io::Read::read_to_end(&mut clean, &mut data)?;
		Ok(Some((kind, blob_id(&data)?)))
	}
}

/// The commit of the repository embedded at `dir`, if it has one checked out.
fn embedded_head(dir: &Path) -> Result<Option<ObjectId>, Error> {
	if !dir.join(".git").exists() {
		return Ok(None);
	}
	let repo = gix::open(dir).map_err(|e| format!("{}: {e}", dir.display()))?;
	Ok(repo.head_id().ok().map(gix::Id::detach))
}

#[cfg(unix)]
fn executable(meta: &std::fs::Metadata) -> bool {
	use std::os::unix::fs::PermissionsExt;
	meta.permissions().mode() & 0o100 != 0
}

#[cfg(not(unix))]
fn executable(_: &std::fs::Metadata) -> bool {
	false
}

fn blob_id(data: &[u8]) -> Result<ObjectId, Error> {
	Ok(gix::objs::compute_hash(
		gix::hash::Kind::Sha1,
		gix::objs::Kind::Blob,
		data,
	)?)
}

/// The id of the tree of `entries`, sorted by path, as `git write-tree`
/// writes it.
fn tree_id(entries: &[Entry]) -> Result<ObjectId, Error> {
	let mut tree = gix::objs::Tree::empty();
	let mut i = 0;
	while i < entries.len() {
		let (path, (kind, id)) = &entries[i];
		let Some(slash) = path.find_byte(b'/') else {
			tree.entries.push(gix::objs::tree::Entry {
				mode: (*kind).into(),
				filename: path.clone(),
				oid: *id,
			});
			i += 1;
			continue;
		};
		let dir = &path[..=slash];
		let end = i + entries[i..]
			.iter()
			.take_while(|(p, _)| p.starts_with(dir))
			.count();
		let inner: Vec<Entry> = entries[i..end]
			.iter()
			.map(|(p, e)| (p[slash + 1..].into(), *e))
			.collect();
		tree.entries.push(gix::objs::tree::Entry {
			mode: EntryKind::Tree.into(),
			filename: path[..slash].into(),
			oid: tree_id(&inner)?,
		});
		i = end;
	}
	tree.entries.sort();
	let mut buf = Vec::new();
	gix::objs::WriteTo::write_to(&tree, &mut buf)?;
	Ok(gix::objs::compute_hash(
		gix::hash::Kind::Sha1,
		gix::objs::Kind::Tree,
		&buf,
	)?)
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn markdown_is_a_name_ending_in_md() {
		assert!(is_markdown("README.md".into()));
		assert!(is_markdown("docs/a/b.md".into()));
		assert!(is_markdown(".md".into()));
		assert!(!is_markdown("notes.md/data.txt".into()));
		assert!(!is_markdown("README.MD".into()));
		assert!(!is_markdown("a.mdx".into()));
	}

	#[test]
	fn the_empty_tree_is_gits() {
		assert_eq!(
			tree_id(&[]).unwrap().to_string(),
			"4b825dc642cb6eb9a060e54bf8d69288fbee4904"
		);
	}
}
