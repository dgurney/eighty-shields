//! Both script prompts and the Civilopedia contain inline links. Lay out
//! the original words once so the hit regions follow the wrapped text.
use super::paint::{Align, Assets, INK, UMBER};
use super::pieces::inset;
use super::{Action, Layout};
use civ3_window::Rect;

struct Run {
	area: Rect,
	label: String,
	bold: bool,
	link: Action,
	target_right: i32,
}

// Spaces, commas, and ordinary text can share a link's tap target.
// Only add space when two targets would collide, as in a list of
// short resource names. Measure and place with the same rule.
#[derive(Default)]
struct LineWidth {
	text: i32,
	targets: i32,
}

impl LineWidth {
	fn place(&mut self, word: &Run) -> i32 {
		let mut x = if self.text == 0 {
			0
		} else {
			self.text + word.area.left
		};
		let w = word.area.width();
		if word.link != Action::None {
			x = x.max(self.targets);
			let pad = (44 - w).max(0);
			self.targets = (x - pad / 2).max(self.targets) + w + pad;
		}
		self.text = x + w;
		x
	}

	fn width(&self) -> i32 {
		self.text.max(self.targets)
	}
}

// Keep punctuation next to a link and avoid a single word stranded
// under a centred paragraph. For equally short arrangements prefer
// an even right edge, then a break between complete links.
fn arrange(words: &mut [Run], width: i32, mut top: i32) -> i32 {
	// Before placement a word's left edge is the space preceding
	// it. A zero joins a fragment such as the comma after a link.
	#[derive(Clone, Copy, Default)]
	struct Line {
		height: i32,
		ragged: i64,
		end: usize,
	}
	let n = words.len();
	let mut best = vec![Line::default(); n + 1];
	for start in (0..n).rev() {
		let mut span = LineWidth::default();
		let mut height = 23;
		for i in start..n {
			let word = &words[i];
			span.place(word);
			let length = span.width();
			if length > width && best[start].end != 0 {
				break;
			}
			if word.link != Action::None {
				height = 44;
			}
			let end = i + 1;
			if end < n && words[end].area.left == 0 {
				continue;
			}
			let split = end < n && word.link != Action::None && word.link == words[end].link;
			let ragged = best[end].ragged
				+ i64::from(width - length).pow(2)
				+ if split { i64::from(width).pow(2) } else { 0 };
			let total = height + best[end].height;
			let previous = best[start];
			if previous.end == 0 || (total, ragged) < (previous.height, previous.ragged) {
				best[start] = Line {
					height: total,
					ragged,
					end,
				};
			}
		}
	}
	let mut start = 0;
	while start < n {
		let line = best[start];
		let height = line.height - best[line.end].height;
		let mut span = LineWidth::default();
		for word in &mut words[start..line.end] {
			let x = span.place(word);
			word.area = Rect::sized(x, top, word.area.width(), height);
			word.target_right = span.targets;
		}
		top += height;
		start = line.end;
	}
	top
}

#[derive(Default)]
pub(super) struct Paragraphs {
	runs: Vec<Run>,
	pub height: i32,
}

impl Paragraphs {
	pub fn layout(
		assets: &mut Assets,
		lines: impl IntoIterator<Item = String>,
		width: i32,
		mut destination: impl FnMut(&str) -> Action,
	) -> Self {
		let mut runs = Vec::new();
		let mut top = 0;
		let mut gap = 0;
		for raw in lines {
			let mut rest = raw.trim_matches(['^', ' ', '\t']);
			if rest.is_empty() {
				if top > 0 {
					gap = 10;
				}
				continue;
			}
			top += gap;
			gap = 5;
			let start = runs.len();
			let mut space = false;
			let mut bold = false;
			while !rest.is_empty() {
				if let Some(tail) = rest.strip_prefix(['{', '[']) {
					bold = true;
					rest = tail;
					continue;
				}
				if let Some(tail) = rest.strip_prefix(['}', ']']) {
					bold = false;
					rest = tail;
					continue;
				}
				let mut link = Action::None;
				let fragment;
				if let Some((arg, tail)) =
					rest.strip_prefix("$LINK<").and_then(|s| s.split_once('>'))
				{
					let (label, key) = arg.split_once('=').unwrap_or((arg, arg));
					link = destination(key);
					fragment = label;
					rest = tail;
				} else {
					let end = rest
						.char_indices()
						.skip(1)
						.find(|(i, c)| {
							matches!(c, '{' | '[' | '}' | ']') || rest[*i..].starts_with("$LINK<")
						})
						.map_or(rest.len(), |p| p.0);
					fragment = &rest[..end];
					rest = &rest[end..];
				}
				space |= fragment.starts_with(char::is_whitespace);
				// Keep a linked name such as a technology together when
				// it fits on one line. This also keeps its entire tap area.
				let together =
					link != Action::None && assets.measure(fragment.trim(), 16, bold) <= width;
				for word in fragment
					.trim()
					.split(|c: char| !together && c.is_whitespace())
					.filter(|s| !s.is_empty())
				{
					let w = assets.measure(word, 16, bold);
					let area = Rect::sized(if space { 5 } else { 0 }, 0, w.min(width), 0);
					runs.push(Run {
						area,
						label: word.to_string(),
						bold,
						link,
						target_right: 0,
					});
					space = true;
				}
				space = fragment.ends_with(char::is_whitespace);
			}
			top = arrange(&mut runs[start..], width, top);
		}
		Self { runs, height: top }
	}

	pub fn draw(&self, page: &mut Layout, bounds: Rect, center: bool) {
		for line in self.runs.chunk_by(|x, y| x.area.top == y.area.top) {
			let last = line.last().unwrap();
			let x = if center {
				let padding = (bounds.width() - last.area.right) / 2;
				bounds.left + padding.min(bounds.width() - last.target_right)
			} else {
				bounds.left
			};
			let y = bounds.top + line[0].area.top;
			let h = line[0].area.height();
			let row = Rect::sized(bounds.left, y, bounds.width(), h);
			if row.intersect(page.clip).height() < h {
				continue;
			}

			// A phrase split by markup is still one link.
			for group in line.chunk_by(|a, b| a.link == b.link) {
				if group[0].link == Action::None {
					continue;
				}
				let first = &group[0];
				let last = group.last().unwrap();
				let start = x + first.area.left;
				let label = Rect::sized(start, y, x + last.area.right - start, h);
				let left = first.target_right - first.area.width().max(44);
				let hit = Rect::sized(x + left, y, last.target_right - left, h);
				if page.hit(hit, group[0].link) {
					page.fill(inset(label, -2, 2), 0x66cc8921);
				}
				page.fill(
					Rect::sized(start, y + h / 2 + 10, label.width(), 1),
					0xff0a4299,
				);
			}
			for run in line {
				let area = Rect::sized(x + run.area.left, y, run.area.width(), h);
				let color = if run.link != Action::None {
					0xff0a4299
				} else if run.bold {
					UMBER
				} else {
					INK
				};
				page.label(area, &run.label, 16, run.bold, color, Align::Left);
			}
		}
	}
}
#[cfg(test)]
mod tests {
	use super::*;
	use crate::phone::book::Command;
	use civ3_window::phone::Device;

	#[test]
	fn adjacent_resource_names_have_distinct_targets_even_at_line_breaks() {
		for width in 76..=160 {
			let mut page = Layout::new(
				Device {
					width,
					height: 160,
					safe: Rect::sized(0, 0, width, 160),
				},
				Action::None,
			);
			let word = |gap, w, link| Run {
				area: Rect::sized(gap, 0, w, 0),
				label: String::new(),
				bold: false,
				link,
				target_right: 0,
			};
			let link = |id| Action::Book(Command::View(id));
			let mut runs = vec![
				word(0, 34, link(1)),
				word(0, 5, Action::None),
				word(5, 28, link(2)),
				word(0, 5, Action::None),
				word(5, 41, link(3)),
			];
			let height = arrange(&mut runs, width, 0);
			assert_eq!(runs[1].area.left, runs[0].area.right);
			assert_eq!(runs[3].area.left, runs[2].area.right);
			let text = Paragraphs { runs, height };
			for center in [false, true] {
				page.clear_hits();
				text.draw(&mut page, Rect::sized(0, 0, width, height), center);
				assert_eq!(page.hits.len(), 3);
				for (i, &(target, action)) in page.hits.iter().enumerate() {
					assert_eq!(action, link(i as i32 + 1));
					assert!(target.width() >= 44 && target.height() >= 44);
					for &(prev, _) in &page.hits[..i] {
						assert!(target.intersect(prev).empty());
					}
				}
			}
		}
	}
}
