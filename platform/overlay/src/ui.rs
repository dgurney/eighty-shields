use std::collections::VecDeque;
use std::time::{Duration, Instant};

use egui::{
	Color32, Context, Grid, Id, LayerId, Order, Pos2, Rect, RichText, ScrollArea, Shape, Stroke,
	StrokeKind, TextEdit, TextStyle, Ui, Window, pos2, vec2,
};

use crate::bridge::{LOG, ffi};
use crate::inspector::{Dump, Node};
use crate::model::{DrawCounter, LEVELS, Performance, SECOND};
use crate::sdl_input::Viewport;

struct HashResult {
	hash: ffi::Hash,
	seconds: f64,
	state: String,
}

struct Snapshot {
	dump: Dump,
	root: Node,
	hash: u64,
	taken: Instant,
	seconds: f64,
	search: Option<(String, Vec<usize>, bool)>,
}

#[derive(Default)]
struct Inspector {
	snapshot: Option<Snapshot>,
	refresh: bool,
	filter: String,
}

#[derive(Default)]
struct LogPanel {
	level: usize,
	filter: String,
}

pub(crate) struct Panels {
	inspector_open: bool,
	log_open: bool,
	outline_damage: bool,
	inspector: Inspector,
	log: LogPanel,
	log_follow: bool,
	game_rng: DrawCounter,
	crt_rng: DrawCounter,
	hash: Option<HashResult>,
	heap: Option<(Instant, ffi::HeapUsage)>,
	damage: VecDeque<(Instant, ffi::Damage)>,
}

impl Panels {
	pub fn new(now: Instant) -> Self {
		Self {
			inspector_open: false,
			log_open: false,
			outline_damage: false,
			inspector: Inspector::default(),
			log: LogPanel::default(),
			log_follow: true,
			game_rng: DrawCounter::new(0x41c64e6d, 0x3039, now),
			crt_rng: DrawCounter::new(214013, 2531011, now),
			hash: None,
			heap: None,
			damage: VecDeque::new(),
		}
	}

	pub fn reset_rng(&mut self, now: Instant) {
		self.game_rng.reset(now);
		self.crt_rng.reset(now);
	}

	pub fn update_rng(&mut self, game: &ffi::Probe, now: Instant) {
		if game.available {
			self.game_rng.update(game.random, now);
			if game.has_holdrand {
				self.crt_rng.update(game.holdrand, now);
			}
		}
	}

	pub fn show(
		&mut self,
		ctx: &Context,
		screen: Rect,
		presenter: &ffi::Presenter,
		perf: &Performance,
		runtime: &ffi::RuntimeFacts,
		game: &ffi::Probe,
		pixels: [i32; 2],
	) {
		let width = 620.0_f32.min((screen.width() - 24.0).max(0.0));
		Window::new("Debug")
			.default_pos(Pos2::ZERO)
			.auto_sized()
			.show(ctx, |ui| {
				ui.set_width(width);
				ScrollArea::vertical()
					.max_height((screen.height() - 48.0).max(0.0))
					.show(ui, |ui| {
						ui.horizontal_wrapped(|ui| {
							ui.label(format!("{} screen updates/s", perf.last.game_frames));
							if runtime.deterministic {
								let caption = if runtime.watching {
									"watching"
								} else {
									"deterministic"
								};
								ui.colored_label(
									Color32::LIGHT_YELLOW,
									format!("{caption}: input stays here"),
								);
							}
						});
						ui.horizontal(|ui| {
							ui.checkbox(&mut self.inspector_open, "Inspector");
							ui.checkbox(&mut self.log_open, "Log");
						});
						egui::CollapsingHeader::new("Performance")
							.default_open(true)
							.show(ui, |ui| {
								performance(ui, presenter, perf, pixels, &mut self.outline_damage);
							});
						ui.collapsing("Runtime", |ui| self.runtime(ui, runtime));
						ui.collapsing("Game", |ui| self.game(ui, runtime.deterministic, game));
					});
			});

		if self.inspector_open {
			Window::new("Inspector")
				.open(&mut self.inspector_open)
				.default_pos(pos2(screen.width() * 0.30, 0.0))
				.default_size(vec2(screen.width() * 0.40, screen.height() * 0.72))
				.show(ctx, |ui| self.inspector.show(ui));
		}
		if self.log_open {
			Window::new("Log")
				.open(&mut self.log_open)
				.default_pos(pos2(0.0, screen.height() * 0.73))
				.default_size(vec2(screen.width() * 0.70, screen.height() * 0.23))
				.show(ctx, |ui| self.log.show(ui, &mut self.log_follow));
		}
	}

	fn runtime(&mut self, ui: &mut Ui, facts: &ffi::RuntimeFacts) {
		let clock = if facts.watching {
			"virtual, watched"
		} else if facts.deterministic {
			"virtual"
		} else {
			"host"
		};
		ui.label(format!("Clock: {clock}"));
		ui.label(format!(
			"Game time {:.1} s, wall time {:.1} s (x{:.2})",
			facts.game_s,
			facts.wall_s,
			facts.game_s / facts.wall_s
		))
		.on_hover_text(
			"In deterministic mode time queries, sleeps, and waits for input advance the virtual clock.",
		);
		ui.label(format!("Blits paced to {} full screens a second", facts.update_rate))
			.on_hover_text("The simulated blit cost controls animations that count redraws. Vsync does not set their speed.");
		ui.label(format!("State: {}", ffi::state_report()))
			.on_hover_text(
				"Game time in ms, where the game waits for input (innermost function first), and cursor.",
			);
		ui.separator();
		ui.strong("Game heap");
		if self
			.heap
			.as_ref()
			.is_none_or(|(time, _)| time.elapsed() >= SECOND)
		{
			self.heap = Some((Instant::now(), ffi::heap_usage()));
		}
		if let Some((_, heap)) = &self.heap {
			ui.label(format!(
				"{} in {} allocations",
				bytes(heap.bytes),
				heap.blocks
			));
		}
	}

	fn game(&mut self, ui: &mut Ui, deterministic: bool, game: &ffi::Probe) {
		if !game.available {
			ui.label("No game probe in this build.");
			return;
		}
		ui.label(format!("Turn {}", game.turn));
		let names = [
			(1, "clean map"),
			(2, "units moved"),
			(4, "debug"),
			(8, "see all"),
		];
		let flags: Vec<_> = names
			.into_iter()
			.filter_map(|(bit, name)| (game.debug_bits & bit != 0).then_some(name))
			.collect();
		ui.label(format!(
			"debug_bits {:#x}  {}",
			game.debug_bits,
			flags.join(", ")
		));
		let mut debug = game.debug_bits & 0xC == 0xC;
		if ui
			.add_enabled(
				!deterministic && game.can_set_debug,
				egui::Checkbox::new(&mut debug, "Debug mode (changes the game)"),
			)
			.on_disabled_hover_text("Disabled in deterministic mode.")
			.on_hover_text(
				"Sets bits 4 and 8. Seeing the whole map changes the AI's choices. Saves carry these bits.",
			)
			.changed()
		{
			ffi::set_debug_mode(debug);
		}

		ui.separator();
		ui.strong("Random number generators");
		if ui.button("Reset counts").on_hover_text(
			"Draws between observed states of each generator. Loads and seeds can cause jumps. Counting starts when the overlay opens.",
		).clicked() {
			self.reset_rng(Instant::now());
		}
		Grid::new("rng").striped(true).show(ui, |ui| {
			for label in ["Generator", "State", "Draws", "Last second", "Jumps"] {
				ui.strong(label);
			}
			ui.end_row();
			for (name, rng, known) in [
				("Game::random", &self.game_rng, true),
				("C runtime rand", &self.crt_rng, game.has_holdrand),
			] {
				ui.label(name);
				ui.monospace(
					rng.state
						.filter(|_| known)
						.map_or_else(|| "none yet".to_owned(), |s| format!("{s:08x}")),
				);
				ui.label(rng.draws.to_string());
				ui.label(rng.last_second.to_string());
				ui.label(rng.jumps.to_string());
				ui.end_row();
			}
		});

		ui.separator();
		ui.strong("State hashes");
		ui.horizontal(|ui| {
			if ui
				.button("Hash now")
				.on_hover_text("Compare value hashes at the same point in a recorded session.")
				.clicked()
			{
				let start = Instant::now();
				let hash = ffi::hash_game();
				let seconds = start.elapsed().as_secs_f64();
				self.hash = Some(HashResult {
					hash,
					seconds,
					state: ffi::state_report(),
				});
			}
			if let Some(result) = &self.hash {
				ui.weak(format!("({:.0} ms)", result.seconds * 1000.0));
			}
		});
		if let Some(result) = &self.hash {
			if result.hash.available {
				ui.monospace(format!(
					"value  {:016x} ({} pointers as not null)",
					result.hash.value, result.hash.elsewhere
				));
			} else {
				ui.label("No value walk in this build.");
			}
			ui.label(format!("at {}", result.state));
			if result.hash.available && ui.button("Copy").clicked() {
				ui.ctx().copy_text(format!("{:016x}", result.hash.value));
			}
		}
	}

	pub fn note_damage(&mut self, damage: Option<ffi::Damage>, now: Instant) {
		if !self.outline_damage {
			self.damage.clear();
		} else {
			if let Some(rect) = damage {
				self.damage.push_back((now, rect));
			}
			while self
				.damage
				.front()
				.is_some_and(|(at, _)| now.duration_since(*at) >= DAMAGE_LIFETIME)
			{
				self.damage.pop_front();
			}
		}
	}

	pub fn damage_marks(&self, ctx: &Context, viewport: Viewport, now: Instant) {
		if !self.outline_damage || self.damage.is_empty() {
			return;
		}
		let painter = ctx.layer_painter(LayerId::new(Order::Foreground, Id::new("damage")));
		// A resize during the fade changes the viewport that the damage belongs to.
		for (at, damage) in &self.damage {
			let min = ffi::window_point(damage.x, damage.y);
			let max = ffi::window_point(damage.x + damage.w - 1, damage.y + damage.h - 1);
			let rect = Rect::from_min_max(
				viewport.to_points(min.x, min.y),
				viewport.to_points(max.x, max.y),
			);
			let alpha = 1.0 - now.duration_since(*at).as_secs_f32() / DAMAGE_LIFETIME.as_secs_f32();
			let color = Color32::from_rgba_unmultiplied(255, 51, 204, (alpha * 255.0) as u8);
			painter.rect_stroke(rect, 0.0, Stroke::new(2.0_f32, color), StrokeKind::Inside);
		}
	}
}

const DAMAGE_LIFETIME: Duration = Duration::from_millis(500);

fn row(ui: &mut Ui, label: &str, value: impl Into<egui::WidgetText>) {
	ui.weak(label);
	ui.label(value);
	ui.end_row();
}

fn performance(
	ui: &mut Ui,
	presenter: &ffi::Presenter,
	perf: &Performance,
	[width, height]: [i32; 2],
	damage: &mut bool,
) {
	let counts = &perf.last;
	let display = ffi::display_facts();
	let worst = perf.intervals_ms.iter().copied().fold(0.0_f32, f32::max);
	let span = perf.intervals_ms.iter().sum::<f32>() / 1000.0;
	let hitches = perf.intervals_ms.iter().filter(|&&ms| ms > 50.0).count();
	let tries = counts.presented + counts.busy;
	Grid::new("perf").show(ui, |ui| {
		let limit = if display.paced_rate > 0.0 {
			format!("{:.0}/s (the refresh rate)", display.paced_rate)
		} else {
			"none".into()
		};
		row(ui, "Frame limit", limit);
		row(ui, "Presented", format!("{} FPS", counts.presented));
		let hitches = if hitches == 0 {
			String::new()
		} else {
			format!(", {hitches} over 50 ms")
		};
		row(
			ui,
			"Slowest frame",
			format!("{worst:.1} ms in the last {span:.0} s{hitches}"),
		);
		let avg_ms = 1000.0 * counts.present_s / f64::from(tries.max(1));
		row(
			ui,
			"Present cost",
			format!("{avg_ms:.2} ms avg, {:.2} ms max", 1000.0 * counts.worst_s),
		);
		row(ui, "GPU behind", format!("{}/s", counts.busy));
	});

	let (rect, _) = ui.allocate_exact_size(vec2(ui.available_width(), 48.0), egui::Sense::hover());
	let painter = ui.painter_at(rect);
	painter.rect_filled(rect, 3.0, ui.visuals().extreme_bg_color);
	let top_ms = worst.max(20.0);
	let points: Vec<_> = perf
		.intervals_ms
		.iter()
		.enumerate()
		.map(|(i, &ms)| {
			pos2(
				rect.right() - (perf.intervals_ms.len() - 1 - i) as f32 * rect.width() / 239.0,
				rect.bottom() - ms * rect.height() / top_ms,
			)
		})
		.collect();
	if points.len() >= 2 {
		painter.add(Shape::line(
			points,
			Stroke::new(1.0_f32, Color32::LIGHT_BLUE),
		));
	}
	painter.text(
		rect.left_top() + vec2(5.0, 3.0),
		egui::Align2::LEFT_TOP,
		format!("{top_ms:.0} ms · 240 frames"),
		TextStyle::Small.resolve(ui.style()),
		ui.visuals().weak_text_color(),
	);

	ui.separator();
	ui.strong("Display");
	Grid::new("display").show(ui, |ui| {
		if presenter.device.is_empty() {
			row(ui, "Renderer", &presenter.api);
		} else {
			row(
				ui,
				"GPU",
				format!("{} ({})", presenter.device, presenter.api),
			);
		}
		row(ui, "Present mode", &presenter.mode);
		row(
			ui,
			"Game",
			format!(
				"{}x{} in a {width}x{height} px window",
				display.game_w, display.game_h
			),
		);
		let aspect = if display.keep_aspect {
			", keep aspect"
		} else {
			""
		};
		let integer = if display.integer_scale {
			", integer"
		} else {
			""
		};
		row(ui, "Scaling", format!("pixel art{aspect}{integer}"));
	});
	ui.checkbox(damage, "Outline redrawn areas").on_hover_text(
		"Briefly outlines each part of the game's screen uploaded to the presenter.",
	);
}

fn bytes(n: usize) -> String {
	if n >= 1 << 20 {
		format!("{:.1} MiB", n as f64 / 1048576.0)
	} else if n >= 1024 {
		format!("{:.1} KiB", n as f64 / 1024.0)
	} else {
		format!("{n} B")
	}
}

impl Inspector {
	fn take_snapshot(&mut self) {
		let start = Instant::now();
		let mut hash = 0;
		let text = ffi::dump_game(&mut hash);
		if text.is_empty() {
			return;
		}
		let dump = Dump::new(text);
		let root = dump.root();
		self.snapshot = Some(Snapshot {
			dump,
			root,
			hash,
			taken: Instant::now(),
			seconds: start.elapsed().as_secs_f64(),
			search: None,
		});
	}

	fn show(&mut self, ui: &mut Ui) {
		if !ffi::has_value_walk() {
			ui.label("No value walk in this build.");
			return;
		}
		let take = ui.horizontal(|ui| {
			let take = ui.button("Snapshot").on_hover_text(
				"The value walk reads the game, players, map, and other state while the game waits. Right-click a leaf to copy it.",
			).clicked();
			ui.checkbox(&mut self.refresh, "Every second");
			take
		}).inner;
		if take
			|| (self.refresh
				&& self
					.snapshot
					.as_ref()
					.is_none_or(|snap| snap.taken.elapsed() >= SECOND))
		{
			self.take_snapshot();
		}
		let Some(snap) = &mut self.snapshot else {
			ui.weak("No snapshot yet.");
			return;
		};
		ui.label(format!(
			"{} values, value hash {:016x}, {:.0} ms, {:.1} s ago",
			snap.dump.len(),
			snap.hash,
			snap.seconds * 1000.0,
			snap.taken.elapsed().as_secs_f64()
		));
		ui.add(
			TextEdit::singleline(&mut self.filter)
				.desired_width(f32::INFINITY)
				.char_limit(127)
				.hint_text("search paths and values (e.g. players[1].gold)"),
		);

		if self.filter.is_empty() {
			ScrollArea::both()
				.id_salt("tree")
				.auto_shrink(false)
				.show(ui, |ui| {
					draw_children(ui, &snap.dump, &mut snap.root);
				});
		} else {
			if snap
				.search
				.as_ref()
				.is_none_or(|(previous, _, _)| previous != &self.filter)
			{
				let (matches, capped) = snap.dump.search(&self.filter);
				snap.search = Some((self.filter.clone(), matches, capped));
			}
			if let Some((_, matches, capped)) = &snap.search {
				let plus = if *capped { "+" } else { "" };
				ui.weak(format!("{}{plus} matches", matches.len()));
				let row_height = ui.text_style_height(&TextStyle::Body);
				ScrollArea::both()
					.id_salt(&self.filter)
					.auto_shrink(false)
					.show_rows(ui, row_height, matches.len(), |ui, rows| {
						for &i in &matches[rows] {
							leaf(ui, snap.dump.line(i), &snap.dump, i);
						}
					});
			}
		}
	}
}

fn leaf(ui: &mut Ui, name: &str, dump: &Dump, index: usize) {
	ui.add(
		egui::Label::new(name)
			.selectable(false)
			.sense(egui::Sense::click())
			.extend(),
	)
	.context_menu(|ui| {
		if ui.button("Copy path and value").clicked() {
			ui.ctx().copy_text(dump.line(index).to_owned());
			ui.close();
		}
		if ui.button("Copy path").clicked() {
			ui.ctx().copy_text(dump.path(index).to_owned());
			ui.close();
		}
	});
}

fn draw_children(ui: &mut Ui, dump: &Dump, node: &mut Node) {
	let prefix = node.prefix;
	let children = node.children(dump);
	let name =
		|node: &Node| dump.path(node.lines.start)[prefix..node.prefix].trim_start_matches('.');
	const PAGE: usize = 100;
	let paged = children.len() > PAGE;
	for group in children.chunks_mut(PAGE) {
		let first = name(&group[0]);
		let last = name(&group[group.len() - 1]);
		let page = group[0].lines.start;
		let mut draw = |ui: &mut Ui| {
			for node in &mut *group {
				let index = node.lines.start;
				let title = name(node);
				if node.lines.len() == 1 && dump.path(index).len() == node.prefix {
					leaf(ui, &format!("{title} = {}", dump.value(index)), dump, index);
				} else {
					egui::CollapsingHeader::new(format!("{title}  ({})", node.lines.len()))
						.id_salt(&dump.path(index)[..node.prefix])
						.show(ui, |ui| draw_children(ui, dump, node));
				}
			}
		};
		if !paged {
			draw(ui);
		} else {
			egui::CollapsingHeader::new(format!("{first} .. {last}"))
				.id_salt(page)
				.show(ui, draw);
		}
	}
}

impl LogPanel {
	fn show(&mut self, ui: &mut Ui, follow: &mut bool) {
		let mut logged = usize::from(ffi::log_level());
		ui.horizontal_wrapped(|ui| {
			ui.label("Logged");
			combo(ui, "logged", &mut logged);
			if logged != usize::from(ffi::log_level()) {
				ffi::set_log_level(logged as u8);
			}
			ui.label("Shown");
			combo(ui, "shown", &mut self.level);
			ui.checkbox(follow, "Follow");
			if ui.button("Clear").clicked() {
				LOG.lock().unwrap().lines.clear();
			}
			if ui.button("Copy").clicked() {
				let log = LOG.lock().unwrap();
				let mut text = String::new();
				for line in &log.lines {
					text.push_str(&line.display());
					text.push('\n');
				}
				ui.ctx().copy_text(text);
			}
		});
		ui.add(
			TextEdit::singleline(&mut self.filter)
				.desired_width(f32::INFINITY)
				.char_limit(127)
				.hint_text("filter"),
		);
		let row_height = ui.text_style_height(&TextStyle::Monospace);
		let log = LOG.lock().unwrap();
		let lines: Vec<_> = log.shown(self.level, &self.filter).collect();
		ScrollArea::both()
			.auto_shrink(false)
			.stick_to_bottom(*follow)
			.show_rows(ui, row_height, lines.len(), |ui, rows| {
				for line in &lines[rows] {
					let color = match line.level {
						4 => Color32::LIGHT_RED,
						3 => Color32::LIGHT_YELLOW,
						0 | 1 => ui.visuals().weak_text_color(),
						_ => ui.visuals().text_color(),
					};
					ui.add(
						egui::Label::new(RichText::new(line.display()).monospace().color(color))
							.extend(),
					);
				}
			});
	}
}

fn combo(ui: &mut Ui, id: &str, level: &mut usize) {
	egui::ComboBox::from_id_salt(id)
		.selected_text(LEVELS[*level])
		.width(55.0)
		.show_ui(ui, |ui| {
			for (i, label) in LEVELS.into_iter().enumerate() {
				ui.selectable_value(level, i, label);
			}
		});
}
