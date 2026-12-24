//! Both script prompts and the Civilopedia contain inline links. Lay out
//! the original words once so the hit regions follow the wrapped text.
use super::paint::{Align, Assets, BLACK, Face, INK};
use super::pieces::inset;
use super::{Action, Layout};
use civ3_window::Rect;

// A style can span lines. Links use their own font and return to the
// default face at the end, even when they started inside an emphasis.
pub(super) fn fragments<'a>(
	mut rest: &'a str,
	face: &mut Face,
) -> impl Iterator<Item = (&'a str, Face, Option<&'a str>)> {
	std::iter::from_fn(move || {
		while let Some(&c) = rest.as_bytes().first() {
			if b"{}[]$~".contains(&c) && rest.as_bytes().get(1) == Some(&c) {
				let literal = &rest[..1];
				rest = &rest[2..];
				return Some((literal, *face, None));
			}
			if let Some((arg, tail)) = rest.strip_prefix("$LINK<").and_then(|s| s.split_once('>')) {
				let (label, key) = arg.split_once('=').unwrap_or((arg, arg));
				rest = tail;
				*face = Face::Regular;
				return Some((label, *face, Some(key)));
			}
			*face = match c {
				b'{' => Face::Bold,
				b'[' => Face::Italic,
				b'}' | b']' => Face::Regular,
				_ => {
					let end = rest
						.char_indices()
						.skip(1)
						.find(|&(_, c)| matches!(c, '{' | '[' | '}' | ']' | '$' | '~'))
						.map_or(rest.len(), |(i, _)| i);
					let (part, tail) = rest.split_at(end);
					rest = tail;
					return Some((part, *face, None));
				}
			};
			rest = &rest[1..];
		}
		None
	})
}

pub(super) fn plain(label: &str) -> String {
	fragments(label, &mut Face::Regular)
		.map(|(s, _, _)| s)
		.collect()
}

struct Run {
	area: Rect,
	label: String,
	face: Face,
	link: Action,
	target_right: i32,
}

impl Run {
	fn target_left(&self) -> i32 {
		self.target_right - self.area.width().max(44)
	}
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

pub(super) const INTRO_LINE: i32 = 19;

// Keep punctuation next to a link and avoid a single word stranded
// under a centred paragraph. For equally short arrangements prefer
// an even right edge, then a break between complete links.
fn arrange(words: &mut [Run], width: i32, mut top: i32, source: Source) -> i32 {
	let introduction = source == Source::Introduction;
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
		let mut height = if introduction { INTRO_LINE } else { 23 };
		for i in start..n {
			let word = &words[i];
			span.place(word);
			let length = span.width();
			if length > width && best[start].end != 0 {
				break;
			}
			if !introduction && word.link != Action::None {
				height = 44;
			}
			let end = i + 1;
			if end < n && words[end].area.left == 0 {
				continue;
			}
			// The introduction fills each line from the left until
			// the next whole word no longer fits, like the desktop.
			if introduction {
				best[start].end = end;
				best[start].height = height + best[end].height;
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
	source: Source,
	runs: Vec<Run>,
	pub height: i32,
}

#[derive(Clone, Copy, Default, PartialEq, Eq)]
pub(super) enum Source {
	Introduction,
	#[default]
	Prompt,
	Article,
	Plain,
}

impl Source {
	fn font_size(self) -> i32 {
		// At double resolution the introduction's 15-point face
		// matches the advances of the desktop's hinted text.
		if self == Self::Introduction { 15 } else { 16 }
	}
}

impl Paragraphs {
	pub fn layout(
		assets: &mut Assets,
		lines: impl IntoIterator<Item = String>,
		width: i32,
		source: Source,
		mut destination: impl FnMut(&str) -> Action,
	) -> Self {
		let introduction = source == Source::Introduction;
		let size = source.font_size();
		let mut runs = Vec::new();
		let mut top = 0;
		let mut gap = 0;
		let mut face = Face::Regular;
		for raw in lines {
			// A popup ends its text flow at a paragraph break. The
			// Civilopedia keeps drawing successive paragraphs on one surface.
			if source != Source::Article {
				face = Face::Regular;
			}
			let rest = raw.trim_matches(['^', ' ', '\t']);
			if rest.is_empty() {
				if top > 0 {
					gap = if introduction { INTRO_LINE } else { 10 };
				}
				continue;
			}
			top += gap;
			gap = if introduction { 0 } else { 5 };
			let start = runs.len();
			let mut space = false;
			for (fragment, face, key) in fragments(rest, &mut face) {
				let face = if source == Source::Plain {
					Face::Regular
				} else {
					face
				};
				let link = key.map_or(Action::None, &mut destination);
				space |= fragment.starts_with(char::is_whitespace);
				// Keep a linked name such as a technology together when
				// it fits on one line. This also keeps its entire tap area.
				let together =
					link != Action::None && assets.measure(fragment.trim(), size, face) <= width;
				for word in fragment
					.trim()
					.split(|c: char| !together && c.is_whitespace())
					.filter(|s| !s.is_empty())
				{
					let w = assets.measure(word, size, face);
					let area = Rect::sized(if space { 5 } else { 0 }, 0, w.min(width), 0);
					runs.push(Run {
						area,
						label: word.to_string(),
						face,
						link,
						target_right: 0,
					});
					space = true;
				}
				space = fragment.ends_with(char::is_whitespace);
			}
			let indent = if introduction {
				raw.bytes().take_while(|&b| b == b' ').count() as i32 * 5
			} else {
				0
			};
			top = arrange(&mut runs[start..], width - indent, top, source);
			if indent > 0 {
				for run in &mut runs[start..] {
					run.area.left += indent;
					run.area.right += indent;
					run.target_right += indent;
				}
			}
		}
		Self {
			source,
			runs,
			height: top,
		}
	}

	pub fn draw(&self, page: &mut Layout, bounds: Rect, center: bool) {
		let size = self.source.font_size();
		let (ink, link_color, underline) = if self.source == Source::Introduction {
			(BLACK, 0xff0000ff, 8)
		} else {
			(INK, 0xff0a4299, 10)
		};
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
				let left = first.target_left();
				let mut hit = Rect::sized(x + left, y, last.target_right - left, h);
				if self.source == Source::Introduction {
					let span = Rect {
						left,
						right: last.target_right,
						..first.area
					};
					let (top, bottom) = self.link_span(
						span,
						page.clip.top - bounds.top,
						page.clip.bottom - bounds.top,
					);
					hit.top = bounds.top + top;
					hit.bottom = bounds.top + bottom;
				}
				if page.hit(hit, group[0].link) {
					page.fill(inset(label, -2, 2), 0x66cc8921);
				}
				page.fill(
					Rect::sized(start, y + h / 2 + underline, label.width(), 1),
					link_color,
				);
			}
			for run in line {
				let area = Rect::sized(x + run.area.left, y, run.area.width(), h);
				let color = if run.link != Action::None {
					link_color
				} else {
					ink
				};
				page.label(area, &run.label, size, run.face, color, Align::Left);
			}
		}
	}

	// Keep the desktop line spacing. Expand links into the surrounding
	// text, splitting the space between overlapping rows at the midpoint.
	fn link_span(&self, row: Rect, mut above: i32, mut below: i32) -> (i32, i32) {
		for run in &self.runs {
			if run.link == Action::None
				|| run.target_right <= row.left
				|| run.target_left() >= row.right
			{
				continue;
			}
			if run.area.bottom <= row.top {
				above = above.max((run.area.bottom + row.top) / 2);
			}
			if run.area.top >= row.bottom {
				below = below.min((row.bottom + run.area.top) / 2);
			}
		}
		let height = 44.min(below - above);
		let top = ((row.top + row.bottom - height) / 2).clamp(above, below - height);
		(top, top + height)
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::phone::book::Command;
	use civ3_window::phone::{Device, SCALE};

	#[test]
	fn emphasis_ends_at_the_closing_mark_or_link_target() {
		use Face::{Bold, Italic, Regular};
		let mut face = Regular;
		let runs =
			fragments("{Caesar} [farming] {$LINK<Roads=T> and}", &mut face).collect::<Vec<_>>();
		assert_eq!(
			runs,
			[
				("Caesar", Bold, None),
				(" ", Regular, None),
				("farming", Italic, None),
				(" ", Regular, None),
				("Roads", Regular, Some("T")),
				(" and", Regular, None),
			]
		);
		assert_eq!(plain("[[Rome]] {{x}} $$ ~~"), "[Rome] {x} $ ~");
	}

	#[test]
	fn paragraphs_and_soft_wraps_use_their_desktop_fonts() {
		use Face::{Bold, Italic, Regular};
		let Some(root) = std::env::var_os("CIV3_DIR") else {
			return;
		};
		let _files = crate::testing::files(root.into(), civ3_io::vfs::INSTALL, None);
		assert!(civ3_render2d::text::load_file(b"Conquests\\LSANS.TTF"));
		let mut assets = Assets::default();
		for (source, expected) in [
			(Source::Introduction, [Italic, Italic, Regular, Bold]),
			(Source::Prompt, [Italic, Italic, Regular, Bold]),
			(Source::Article, [Italic, Italic, Italic, Bold]),
			(Source::Plain, [Regular; 4]),
		] {
			let p = Paragraphs::layout(
				&mut assets,
				["[road building".into(), "ends] {now}".into()],
				68,
				source,
				|_| Action::None,
			);
			assert!(p.runs[1].area.top > p.runs[0].area.top);
			assert_eq!(p.runs.iter().map(|r| r.face).collect::<Vec<_>>(), expected);
		}

		// In Lucida Sans the tip of an italic f is beyond its advance.
		// A bold substitute or a clip at the measured width loses it.
		let safe = Rect::sized(0, 0, 48, 32);
		let device = Device {
			width: safe.width(),
			height: safe.height(),
			safe,
		};
		let mut page = Layout::new(device, None);
		let p = Paragraphs::layout(&mut assets, ["[f]".into()], 48, Source::Prompt, |_| {
			Action::None
		});
		p.draw(&mut page, safe, false);
		let size = device.output();
		let mut pixels = vec![0; (size.width * size.height) as usize];
		assets.render(device, &page.elements, safe, &mut pixels);
		let edge = (p.runs[0].area.right * SCALE) as usize;
		assert!(
			pixels
				.chunks_exact(size.width as usize)
				.any(|row| row[edge..].iter().any(|&p| p != 0))
		);
		let dirty = crate::phone::paint::damage(&page.elements, &[]).unwrap();
		assets.render(device, &[], dirty, &mut pixels);
		assert!(pixels.iter().all(|&p| p == 0));
	}

	#[test]
	fn adjacent_introduction_links_share_space_without_pushing_lines_apart() {
		let mut runs = [1, 2].map(|id| Run {
			area: Rect::sized(5, 0, 60, 0),
			label: String::new(),
			face: Face::Regular,
			link: Action::Book(Command::View(id)),
			target_right: 0,
		});
		let source = Source::Introduction;
		let height = arrange(&mut runs, 100, 2 * INTRO_LINE, source) + 2 * INTRO_LINE;
		assert_eq!(height, 6 * INTRO_LINE);
		let safe = Rect::sized(0, 0, 100, height);
		let mut page = Layout::new(
			Device {
				width: 100,
				height,
				safe,
			},
			None,
		);
		let prose = Paragraphs {
			runs: runs.into(),
			source,
			height,
		};
		prose.draw(&mut page, safe, false);
		let [(first, _), (second, _)] = page.hits[..] else {
			panic!("one tap target per link");
		};
		assert_eq!(first.height(), 44);
		assert_eq!(second.height(), 44);
		assert_eq!(first.bottom, 3 * INTRO_LINE);
		assert_eq!(first.bottom, second.top);
	}

	#[test]
	fn adjacent_resource_names_have_distinct_targets_even_at_line_breaks() {
		for width in 76..=160 {
			let mut page = Layout::new(
				Device {
					width,
					height: 160,
					safe: Rect::sized(0, 0, width, 160),
				},
				None,
			);
			let word = |gap, w, link| Run {
				area: Rect::sized(gap, 0, w, 0),
				label: String::new(),
				face: Face::Regular,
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
			let height = arrange(&mut runs, width, 0, Source::Prompt);
			assert_eq!(runs[1].area.left, runs[0].area.right);
			assert_eq!(runs[3].area.left, runs[2].area.right);
			let text = Paragraphs {
				source: Source::Prompt,
				runs,
				height,
			};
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
