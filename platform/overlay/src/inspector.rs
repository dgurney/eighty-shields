use std::ops::Range;

use crate::model::contains_nocase;

const MATCH_LIMIT: usize = 100_000;

pub(crate) struct Dump {
	text: String,
	// The value walk is depth first. A branch occupies a contiguous range.
	lines: Vec<(usize, usize, usize)>,
}

impl Dump {
	pub fn new(text: String) -> Self {
		let mut lines = Vec::new();
		let mut offset = 0;
		for line in text.split_inclusive('\n') {
			if let Some(eq) = line.find(" = ") {
				lines.push((
					offset,
					offset + eq,
					offset + line.trim_end_matches('\n').len(),
				));
			}
			offset += line.len();
		}
		Self { text, lines }
	}

	pub fn len(&self) -> usize {
		self.lines.len()
	}

	pub fn path(&self, index: usize) -> &str {
		let (start, eq, _) = self.lines[index];
		&self.text[start..eq]
	}

	pub fn value(&self, index: usize) -> &str {
		let (_, eq, end) = self.lines[index];
		&self.text[eq + 3..end]
	}

	pub fn line(&self, index: usize) -> &str {
		let (start, _, end) = self.lines[index];
		&self.text[start..end]
	}

	pub fn root(&self) -> Node {
		Node {
			lines: 0..self.len(),
			prefix: 0,
			children: None,
		}
	}

	pub fn search(&self, filter: &str) -> (Vec<usize>, bool) {
		let mut matches = (0..self.len()).filter(|&i| {
			contains_nocase(self.path(i), filter) || contains_nocase(self.value(i), filter)
		});
		let shown = matches.by_ref().take(MATCH_LIMIT).collect();
		(shown, matches.next().is_some())
	}
}

pub(crate) struct Node {
	pub lines: Range<usize>,
	pub prefix: usize,
	children: Option<Vec<Node>>,
}

fn component(rest: &str) -> &str {
	let name = rest.strip_prefix('.').unwrap_or(rest);
	let end = if name.starts_with('[') {
		name.find(']').map_or(name.len(), |i| i + 1)
	} else {
		name.find(['.', '[']).unwrap_or(name.len())
	};
	&rest[..rest.len() - name.len() + end]
}

impl Node {
	pub fn children(&mut self, dump: &Dump) -> &mut [Node] {
		self.children.get_or_insert_with(|| {
			let mut children = Vec::new();
			let mut lines = self.lines.clone().peekable();
			while let Some(start) = lines.next() {
				let rest = &dump.path(start)[self.prefix..];
				if rest.is_empty() {
					continue;
				}
				let name = component(rest);
				while lines
					.next_if(|&i| {
						let rest = &dump.path(i)[self.prefix..];
						rest.strip_prefix(name)
							.is_some_and(|tail| tail.is_empty() || tail.starts_with(['.', '[']))
					})
					.is_some()
				{}
				let end = lines.peek().copied().unwrap_or(self.lines.end);
				children.push(Node {
					lines: start..end,
					prefix: self.prefix + name.len(),
					children: None,
				});
			}
			children
		})
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn groups_depth_first_paths_without_merging_similar_names() {
		let dump = Dump::new(
			concat!(
				"not a value\n",
				"players[1].gold = 0x17\n",
				"players[1].name = \"Hi = there\"\n",
				"players[12].gold = 0x59\n",
				"players_other = 0x43",
			)
			.into(),
		);
		let mut root = dump.root();
		let children = root.children(&dump);
		assert_eq!(children.len(), 2);
		assert_eq!(children[0].lines, 0..3);
		assert_eq!(children[1].lines, 3..4);
		let players = children[0].children(&dump);
		assert_eq!(players[0].lines, 0..2);
		assert_eq!(players[1].lines, 2..3);
		assert_eq!(players[0].children(&dump)[1].lines, 1..2);
		assert_eq!(dump.line(1), "players[1].name = \"Hi = there\"");
		assert_eq!(dump.search("NAME"), (vec![1], false));
		assert_eq!(dump.search("HI = THere"), (vec![1], false));
	}

	#[test]
	fn caps_search_at_one_hundred_thousand_matches() {
		let dump = Dump::new("x = needle\n".repeat(MATCH_LIMIT + 1));
		let (matches, capped) = dump.search("needle");
		assert_eq!(matches.len(), MATCH_LIMIT);
		assert!(capped);
		assert_eq!(dump.search("missing"), (vec![], false));
	}
}
