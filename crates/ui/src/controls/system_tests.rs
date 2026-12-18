//! Checks buttons, a context menu, a text field, and a check box created,
//! exercised, painted, and freed on live interface state (after engine start,
//! fonts, and control art loading) against `system_tests_expected.txt`, verifying
//! control state and surface pixel digests. Requires `CIV3_DIR` and is skipped
//! without it.

use std::fmt::Write as _;
use std::path::Path;
use std::sync::Mutex;

use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;
use civ3_game::state::GameState;
use civ3_jgl::graphsy::JglSystem;

use crate::check_box::{CheckBox, CheckBoxState};
use crate::context_menu::PullDown;
use crate::controls::check_box_form::{check_box_key_down, check_box_press};
use crate::controls::list_box::{
	list_part_set_fonts, list_set_normal_text_style, list_set_selected_text_style,
};
use crate::controls::list_part::list_part_set_bounds;
use crate::controls::{BaseButton, FlatButton};
use crate::dispatch;
use crate::engine::form::{GraphicWindow, ModalPoll};
use crate::list_box::ListBoxBase;
use crate::state::{InterfaceState, UiCx};
use crate::text_field::EditBox;

/// What the scenario printed, which the context menu's poll adds to.
static OUT: Mutex<String> = Mutex::new(String::new());
/// The menu that the poll runs in.
static MENU: Mutex<Option<WindowId>> = Mutex::new(None);

/// The folder that the game's writes go to, removed as the test ends,
/// whether it passes or not.
struct Overlay(std::path::PathBuf);

impl Drop for Overlay {
	fn drop(&mut self) {
		let _ = std::fs::remove_dir_all(&self.0);
	}
}

fn say(line: String) {
	let mut out = OUT.lock().unwrap();
	out.push_str(&line);
	out.push('\n');
}

/// FNV-1a of the visible bytes of the rows of the form's surface, with
/// its size and depth.
fn digest(cx: &UiCx<'_>, id: WindowId) -> String {
	let Some(surface) = cx.ui.windows.part::<GraphicWindow>(id).surface.jgl_buffer else {
		return "none".into();
	};
	let s = &cx.es.jgl_state.surfaces[surface];
	let bytes_per_pixel = s.info.bit_count as usize / 8;
	let (width, height) = (s.width as usize, s.height as usize);
	let stride = s.pitch as usize * bytes_per_pixel;
	s.with_pixels(|bytes, layout| {
		assert_eq!(layout.stride, stride);
		let mut hash = 0xcbf29ce484222325u64;
		for y in 0..height {
			for &b in &bytes[y * stride..][..width * bytes_per_pixel] {
				hash ^= u64::from(b);
				hash = hash.wrapping_mul(0x100000001b3);
			}
		}
		format!("{width}x{height}x{} {hash:016x}", bytes_per_pixel * 8)
	})
	.unwrap_or_else(|| "none".into())
}

fn window(cx: &UiCx<'_>, id: WindowId) -> String {
	let window = cx.ui.windows.window(id);
	format!(
		"rect {} {} {} {} area {} {} {} {} flags {:#x} style {:#x}",
		window.left,
		window.top,
		window.right,
		window.bottom,
		window.area_left,
		window.area_top,
		window.area_right,
		window.area_bottom,
		window.flags,
		window.style
	)
}

fn text(t: &Option<Vec<u8>>) -> String {
	t.as_deref().map_or("<null>".into(), |t| {
		String::from_utf8_lossy(civ3_base::text::cstr::view(t)).into_owned()
	})
}

fn control(cx: &UiCx<'_>, id: WindowId) -> String {
	let c = cx.ui.windows.part::<BaseButton>(id);
	format!(
		"id {} text {} tip {} hovered {} pressed {} group {} quiet {} 574 {} 578 {} 5ec {} 5f0 {} settings {} {} {} {} {} {}",
		c.id,
		text(&c.text),
		text(&c.tooltip),
		c.hovered,
		c.pressed,
		c.group,
		c.quiet,
		c.reserved,
		c.latched,
		c.text_offset_x,
		c.text_offset_y,
		c.back_color,
		c.upper_bevel_color,
		c.lower_bevel_color,
		c.bevel_thickness,
		c.border_color,
		c.focus_box_color
	)
}

fn field(cx: &UiCx<'_>, id: WindowId) -> String {
	let edit = cx.ui.windows.part::<EditBox>(id);
	format!(
		"text {} caret {} selection {} first {} changed {} length {} modifiers {} flags {}",
		text(&edit.text),
		edit.caret,
		edit.selection,
		edit.first_shown,
		edit.changed,
		edit.length,
		edit.modifiers,
		edit.flags
	)
}

fn marks(cx: &mut UiCx<'_>, id: WindowId) -> String {
	let marked: Vec<bool> = (0..3)
		.map(|row| CheckBoxState::state_pos(cx, id, row))
		.collect();
	let by_id = CheckBoxState::state_id(cx, id, 2);
	let base = cx.ui.windows.part::<ListBoxBase>(id);
	format!(
		"marks {marked:?} by id {by_id} any {} selected {:#x} hovered {} cursor {}",
		CheckBoxState::any_checked(cx, id),
		base.selected,
		base.hovered_row,
		CheckBoxState::of(&cx.ui.windows, id).cursor_row
	)
}

fn menu(cx: &UiCx<'_>, id: WindowId) -> String {
	let m = cx.ui.windows.part::<PullDown>(id);
	let mut output = format!(
		"count {} text_width {} row_height {} chosen {} rows {} dirty {} scale {} {} {}",
		m.count,
		m.text_width,
		m.row_height,
		m.chosen,
		m.rows,
		m.dirty,
		m.icon_scale_x,
		m.icon_scale_y,
		m.icon_scale
	);
	for item in m.items.iter().take(m.count as usize) {
		let key = match (item.key, &item.text) {
			(Some(at), Some(t)) => (t[at.0 as usize] as char).to_string(),
			_ => "-".into(),
		};
		let after = text(&item.after_bar);
		write!(
			output,
			" [{} {} {} {:#x} {} {}]",
			item.id,
			text(&item.text),
			after,
			item.flags,
			key,
			item.marked
		)
		.unwrap();
	}
	output
}

/// The menu's poll: its geometry and pixels as it runs, Down twice, then
/// its mnemonic X, which ends it.
fn menu_poll(cx: &mut UiCx<'_>) {
	let id = MENU.lock().unwrap().unwrap();
	say(format!("menu running: {}", window(cx, id)));
	say(format!("menu shown: {}", digest(cx, id)));
	for _ in 0..2 {
		let r = PullDown::on_key_click(cx, id, 0, 0x28);
		say(format!(
			"down {r}: chosen {}",
			cx.ui.windows.part::<PullDown>(id).chosen
		));
	}
	say(format!("menu chosen: {}", digest(cx, id)));
	let r = PullDown::on_key_click(cx, id, u32::from(b'x'), 0x58);
	say(format!(
		"x {r}: chosen {}",
		cx.ui.windows.part::<PullDown>(id).chosen
	));
}

#[test]
fn controls_match_expected() {
	let Some(root) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let overlay =
		Overlay(std::env::temp_dir().join(format!("civ3-ui-controls-{}", std::process::id())));
	std::fs::create_dir_all(&overlay.0).unwrap();
	let _files = crate::testing::files(
		Path::new(&root).to_path_buf(),
		civ3_io::vfs::GAME_FOLDER,
		Some(overlay.0.clone()),
	);
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Box::new(InterfaceState::new(&mut es));
	civ3_engine::text::text_fields::text_reader_global_construct(&mut es);
	let static_palette = es.static_palette;
	es.palettes[static_palette] = civ3_engine::flc::Civ3Palette::new();
	let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
	OUT.lock().unwrap().clear();

	// The start: as the rule tests' runner's, to the window's start.
	let started = crate::engine::engine_start::engine_start(cx, Some(b"jgl.dll"), 0x9a87);
	let graphics = cx.es.window_graphics().unwrap();
	let mode = JglSystem::init_display_quick(cx, graphics, 1024, 768, 16);
	cx.es.text_palette = Some(static_palette);
	cx.es.color_key = 0x80007c1f;
	JglSystem::show_app(cx);
	crate::controls::interface_start_up::fonts_init(cx);
	crate::controls::control_art::load_icons(cx);
	say(format!("start {started} mode {mode}"));

	// The parent.
	let parent = cx.ui.windows.make::<GraphicWindow>(cx.es).id;
	GraphicWindow::construct(cx, parent);
	let made = GraphicWindow::init(
		cx, parent, 0, 0, 400, 300, None, 0x80000000, None, None, None,
	);
	say(format!("parent {made}: {}", window(cx, parent)));
	GraphicWindow::fill(cx, parent, 0x80000000 | 0x1234);

	// A push button through its lifetime.
	let b = cx.ui.windows.make::<FlatButton>(cx.es).id;
	FlatButton::construct(cx, b);
	say(format!("button constructed: {}", control(cx, b)));
	let made = FlatButton::create_button(cx, b, Some(b"&Fire"), 7, 10, 20, 80, 24, Some(parent), 0);
	say(format!(
		"button {made}: {} / {}",
		window(cx, b),
		control(cx, b)
	));
	let r = FlatButton::set_bubble_text(cx, b, Some(b"Shoot"));
	say(format!("tooltip {r}: {}", control(cx, b)));
	say(format!(
		"parent controls {}",
		cx.ui.windows.window(parent).controls.count
	));
	FlatButton::on_redraw(cx, b);
	say(format!("button painted: {}", digest(cx, b)));
	FlatButton::on_mouse_move(cx, b, 5, 5);
	FlatButton::on_redraw(cx, b);
	say(format!(
		"button hovered: {} {}",
		control(cx, b),
		digest(cx, b)
	));
	BaseButton::press(cx, b);
	FlatButton::on_redraw(cx, b);
	say(format!(
		"button pressed: {} {}",
		control(cx, b),
		digest(cx, b)
	));
	BaseButton::button_up(cx, b);
	FlatButton::on_mouse_leave(cx, b, -1, -1);
	FlatButton::on_redraw(cx, b);
	say(format!(
		"button released: {} {}",
		control(cx, b),
		digest(cx, b)
	));
	BaseButton::set_text_color(cx, b, 0xff, 0, 1, 1);
	FlatButton::set_text(cx, b, Some(b"Hold &Fire"));
	FlatButton::on_redraw(cx, b);
	say(format!(
		"button restyled: {} {}",
		control(cx, b),
		digest(cx, b)
	));
	say(format!("parent: {}", digest(cx, parent)));

	// A toggle button with pictures, pressed twice.
	let t = cx.ui.windows.make::<FlatButton>(cx.es).id;
	FlatButton::construct(cx, t);
	let made =
		FlatButton::create_button(cx, t, Some(b"Toggle"), 8, 100, 20, 80, 24, Some(parent), 1);
	// Pictures of its own, the city screen's exit's, as the replay
	// screen's exit has the advisors'.
	cx.ui.windows.part_mut::<FlatButton>(t).images = cx.ui.exit_x_sprites.map(Some);
	say(format!(
		"toggle {made}: {} / {}",
		window(cx, t),
		control(cx, t)
	));
	for k in 0..2 {
		BaseButton::press(cx, t);
		BaseButton::button_up(cx, t);
		FlatButton::on_redraw(cx, t);
		say(format!("toggle {k}: {} {}", control(cx, t), digest(cx, t)));
	}

	// The push button closed and freed.
	BaseButton::hide(cx, b);
	say(format!(
		"button closed: {} parent controls {}",
		window(cx, b),
		cx.ui.windows.window(parent).controls.count
	));
	FlatButton::delete_instance(cx, b, true);
	say(format!(
		"button freed: parent controls {}",
		cx.ui.windows.window(parent).controls.count
	));
	assert!(!cx.ui.windows.contains(b));

	// A context menu: its items, then run with its poll.
	let m = cx.ui.windows.make::<PullDown>(cx.es).id;
	PullDown::construct(cx, m);
	let made = PullDown::init(cx, m, None);
	let adds = [
		PullDown::add_item(cx, m, 1, Some(b"&Open"), false, None),
		PullDown::add_item(cx, m, 2, Some(b"Save|Ctrl+S"), true, None),
		PullDown::add_separator(cx, m, 3),
		PullDown::add_item(cx, m, 4, Some(b"E&xit|Alt+F4"), false, None),
		PullDown::add_item_and_set_color(cx, m, 5, Some(b"Marked"), 1),
		PullDown::add_item(cx, m, 6, Some(b"Gone"), false, None),
		PullDown::add_item(cx, m, 1, Some(b"Again"), false, None),
		PullDown::add_item(cx, m, -1, Some(b"None"), false, None),
	];
	let disabled = PullDown::disable_item(cx, m, 2);
	let checked = PullDown::check_item(cx, m, 5);
	let hidden = PullDown::hide_pos(cx, m, 5);
	let finds = [
		PullDown::id_to_index(cx, m, 4),
		PullDown::id_to_index(cx, m, 9),
	];
	say(format!(
		"menu {made} adds {adds:?} disabled {disabled} checked {checked} hidden {hidden} finds {finds:?}: {}",
		menu(cx, m)
	));
	*MENU.lock().unwrap() = Some(m);
	let chosen = PullDown::show(cx, m, 50, 60, Some(ModalPoll::Test(menu_poll)));
	say(format!(
		"menu ran {chosen} get_chosen {}: {} {}",
		PullDown::selected(cx, m),
		window(cx, m),
		menu(cx, m)
	));
	PullDown::delete_instance(cx, m, true);

	// A text field's editing, in colours of their own (the palette is
	// empty before the game's art).
	cx.ui.ui_colors_a = crate::edit_field::EditFieldStyle {
		background: 0x80007fff_u32 as i32,
		frame_width: 1,
		padding: 2,
		text_shadow: -1,
		shadow_dx: 1,
		shadow_dy: 1,
		selected_background: 0x80004210_u32 as i32,
		selected_text: 0x80007c00_u32 as i32,
	};
	cx.ui.ui_colors_b = crate::edit_field::EditFieldColors {
		frame_light: 0x80006318_u32 as i32,
		frame_dark: 0x80002108_u32 as i32,
		text: 0x8000001f_u32 as i32,
	};
	let f = cx.ui.windows.make::<EditBox>(cx.es).id;
	EditBox::construct(cx, f);
	let made = EditBox::init(cx, f, 10, 60, 201, 24, Some(parent), 0);
	EditBox::set_text_limit(cx, f, 40);
	say(format!(
		"field {made}: {} / {}",
		window(cx, f),
		field(cx, f)
	));
	let mut hello = b"Hello brave new world".to_vec();
	EditBox::set_text(cx, f, Some(&mut hello));
	say(format!("set: {}", field(cx, f)));
	let keys: [(&str, u32); 10] = [
		("home", 0x24),
		("ctrl+right", 0x20027),
		("ctrl+right", 0x20027),
		("shift+right", 0x10027),
		("shift+ctrl+right", 0x30027),
		("delete", 0x2e),
		("left", 0x25),
		("backspace", 8),
		("end", 0x23),
		("ctrl+left", 0x20025),
	];
	for (name, key) in keys {
		let r = EditBox::on_key(cx, f, key);
		dispatch::on_redraw(cx, f);
		say(format!("{name} {r}: {} {}", field(cx, f), digest(cx, f)));
	}
	for ch in b"ABC" {
		let r = EditBox::on_char(cx, f, i32::from(*ch), u32::from(*ch));
		say(format!("char {} {r}: {}", *ch as char, field(cx, f)));
	}
	let r = EditBox::on_char(cx, f, 0, 0x6b);
	say(format!("keypad + {r}: {}", field(cx, f)));
	let r = EditBox::on_char(cx, f, 9, 9);
	say(format!("tab {r}: {}", field(cx, f)));
	dispatch::on_redraw(cx, f);
	say(format!("field painted: {}", digest(cx, f)));
	EditBox::on_dialog_focus(cx, f, 1);
	dispatch::on_redraw(cx, f);
	say(format!("field focused: {} {}", field(cx, f), digest(cx, f)));
	EditBox::delete_instance(cx, f, true);

	// A field of several lines: wrapped, its caret moved by lines and its
	// text chosen with the mouse.
	let g = cx.ui.windows.make::<EditBox>(cx.es).id;
	EditBox::construct(cx, g);
	let made = EditBox::init(cx, g, 10, 120, 121, 64, Some(parent), 1);
	EditBox::set_text_limit(cx, g, 200);
	let mut long =
		b"The quick brown fox jumps over the lazy dog and keeps on running far away".to_vec();
	EditBox::set_text(cx, g, Some(&mut long));
	dispatch::on_redraw(cx, g);
	say(format!(
		"lines {made}: {} / {} {}",
		window(cx, g),
		field(cx, g),
		digest(cx, g)
	));
	let keys: [(&str, u32); 6] = [
		("home", 0x24),
		("up", 0x26),
		("up", 0x26),
		("down", 0x28),
		("end", 0x23),
		("shift+up", 0x10026),
	];
	for (name, key) in keys {
		let r = EditBox::on_key(cx, g, key);
		dispatch::on_redraw(cx, g);
		say(format!("{name} {r}: {} {}", field(cx, g), digest(cx, g)));
	}
	EditBox::press_at(cx, g, 30, 20);
	say(format!("pressed: {}", field(cx, g)));
	EditBox::r#move(cx, g, 70, 40);
	EditBox::release_at(cx, g, 70, 40);
	dispatch::on_redraw(cx, g);
	say(format!("chosen: {} {}", field(cx, g), digest(cx, g)));
	EditBox::delete_instance(cx, g, true);

	// A check box of three rows, two checked: painted, pressed, its keys
	// and its marks by row and by id.
	let c = cx.ui.windows.make::<CheckBox>(cx.es).id;
	CheckBox::construct(cx, c);
	CheckBoxState::close(cx, c);
	list_part_set_bounds(cx, c, 20, 100, 120, 60, 0);
	let font = cx.es.default_font;
	list_part_set_fonts(cx, c, font, font, font);
	list_set_normal_text_style(cx, c, 0x8000001f_u32 as i32, -1, 1, 1);
	list_set_selected_text_style(cx, c, 0x80007c00_u32 as i32, -1, 1, 1);
	cx.ui.windows.part_mut::<ListBoxBase>(c).background = 0x80007fff;
	// The front end's check marks are not loaded yet: the exit's
	// pictures stand in.
	CheckBoxState::of_mut(&mut cx.ui.windows, c).images = cx.ui.exit_x_sprites.map(Some);
	let rows = [
		CheckBoxState::add_item(cx, c, Some(b"One"), 1, 1),
		CheckBoxState::add_item(cx, c, Some(b"Two"), 2, 0),
		CheckBoxState::add_item(cx, c, Some(b"Three"), 3, 1),
	];
	let attached = dispatch::attach_to(cx, c, Some(parent), 20, 100, 0x1000120);
	dispatch::show(cx, c, 0);
	dispatch::redraw(cx, c);
	say(format!(
		"check box {rows:?} {attached}: {} / {} {}",
		window(cx, c),
		marks(cx, c),
		digest(cx, c)
	));
	let r = check_box_press(cx, c, 8, 24);
	say(format!("press {r}: {} {}", marks(cx, c), digest(cx, c)));
	for key in [0x28, 0x20, 0x26, 0x0d] {
		let r = check_box_key_down(cx, c, key);
		say(format!(
			"key {key:#x} {r}: {} {}",
			marks(cx, c),
			digest(cx, c)
		));
	}
	CheckBoxState::flip_state_id(cx, c, 3);
	CheckBoxState::set_state_id(cx, c, 1, false);
	say(format!("by id: {}", marks(cx, c)));
	CheckBoxState::set_state_flags(cx, c, 0b101);
	dispatch::on_redraw(cx, c);
	say(format!("set: {} {}", marks(cx, c), digest(cx, c)));
	dispatch::delete_instance(cx, c, true);
	say(format!("parent: {}", digest(cx, parent)));

	// Ctrl+Right in an empty field leaves its caret at 0, where the original
	// reads the byte before the text's buffer and may write a space
	// there: here it takes none and adds nothing.
	let e = cx.ui.windows.make::<EditBox>(cx.es).id;
	EditBox::construct(cx, e);
	EditBox::init(cx, e, 10, 200, 101, 24, Some(parent), 0);
	assert_eq!(EditBox::on_key(cx, e, 0x20027), 1);
	let empty = cx.ui.windows.part::<EditBox>(e);
	assert_eq!((empty.caret, empty.selection), (0, 0));
	assert_eq!(empty.text_bytes(), b"");
	EditBox::delete_instance(cx, e, true);

	let out = OUT.lock().unwrap().clone();
	let expected = include_str!("system_tests_expected.txt");
	for (k, (got, want)) in out.lines().zip(expected.lines()).enumerate() {
		assert_eq!(got, want, "line {}", k + 1);
	}
	assert_eq!(out.lines().count(), expected.lines().count(), "{out}");
}
