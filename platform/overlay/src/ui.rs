use std::collections::VecDeque;
use std::time::{Duration, Instant};

use egui::{
	Color32, Context, Grid, Id, LayerId, Order, Pos2, Rect, RichText, ScrollArea, Stroke,
	StrokeKind, TextEdit, TextStyle, Ui, Window, pos2, vec2,
};

use crate::host::{self, Probe};
use crate::model::{LEVELS, ScreenUpdates};
use crate::overlay::{Damage, LOG, Presenter};
use crate::sdl_input::Viewport;

#[derive(Default)]
struct LogPanel {
	level: usize,
	filter: String,
}

pub(crate) struct Panels {
	log_open: bool,
	outline_damage: bool,
	log: LogPanel,
	log_follow: bool,
	damage: VecDeque<(Instant, Damage)>,
}

impl Panels {
	pub fn new() -> Self {
		Self {
			log_open: false,
			outline_damage: false,
			log: LogPanel::default(),
			log_follow: true,
			damage: VecDeque::new(),
		}
	}

	pub fn show(
		&mut self,
		ctx: &Context,
		screen: Rect,
		presenter: &Presenter,
		screen_updates: &ScreenUpdates,
		(deterministic, watching): (bool, bool),
		game: &Probe,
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
							ui.label(format!("{} screen updates/s", screen_updates.last_second));
							if deterministic {
								let caption = if watching {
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
						ui.checkbox(&mut self.log_open, "Log");
						egui::CollapsingHeader::new("Display")
							.default_open(true)
							.show(ui, |ui| {
								display(ui, presenter, pixels, &mut self.outline_damage);
							});
						ui.collapsing("Game", |ui| self.game(ui, deterministic, game));
					});
			});

		if self.log_open {
			Window::new("Log")
				.open(&mut self.log_open)
				.default_pos(pos2(0.0, screen.height() * 0.73))
				.default_size(vec2(screen.width() * 0.70, screen.height() * 0.23))
				.show(ctx, |ui| self.log.show(ui, &mut self.log_follow));
		}
	}

	fn game(&mut self, ui: &mut Ui, deterministic: bool, game: &Probe) {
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
			host::set_debug_mode(debug);
		}
	}

	pub fn note_damage(&mut self, damage: Option<Damage>, now: Instant) {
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
		let painter = ctx.layer_painter(LayerId::new(Order::Foreground, Id::unique("damage")));
		// A resize during the fade changes the viewport that the damage belongs to.
		for (at, damage) in &self.damage {
			let min = host::window_point(damage.x, damage.y);
			let max = host::window_point(damage.x + damage.w - 1, damage.y + damage.h - 1);
			let rect = Rect::from_min_max(
				viewport.to_points(min.0, min.1),
				viewport.to_points(max.0, max.1),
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

fn display(ui: &mut Ui, presenter: &Presenter, [width, height]: [i32; 2], damage: &mut bool) {
	let display = host::display_facts();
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

impl LogPanel {
	fn show(&mut self, ui: &mut Ui, follow: &mut bool) {
		let mut logged = civ3_core::log::level() as usize;
		ui.horizontal_wrapped(|ui| {
			ui.label("Logged");
			combo(ui, "logged", &mut logged);
			if logged != civ3_core::log::level() as usize {
				civ3_core::log::set_level((logged as u8).into());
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
