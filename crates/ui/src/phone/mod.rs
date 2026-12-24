//! The phone keeps layout, gesture state and rasterized art apart from
//! the original windows. Only a completed gesture issues a game command.
mod advisors;
mod book;
mod city;
mod culture;
mod dialog;
mod diplomacy;
mod end;
mod espionage;
mod foreign;
mod keyboard;
mod map;
mod military;
mod multiplayer;
mod paint;
mod palace;
mod pieces;
mod players;
mod preferences;
mod prose;
mod reports;
mod scenarios;
mod science;
mod setup;
mod splash;
mod stack;
mod title;
mod trade;
mod tutorial;
mod victory;

pub(crate) use diplomacy::prepare_gold_prompt;
pub(crate) use end::seek as seek_replay;
pub(crate) use map::{CityLabel, MapUpdate, centered_on, toggle_zoom, with_map_update};
pub(crate) use pieces::turns;
pub(crate) use splash::creating_game;

use crate::classes::ClassId;
use crate::engine::form::Window;
use crate::state::{InterfaceState, UiCx};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::tutorial::Civ3Tutorial;
use civ3_window::phone::{self, Device, View};
use civ3_window::{Contact, Event, Rect, display, input::key};
use map::guide;
use paint::{Assets, Element, Picture};
use std::sync::Arc;

// Read the scenario's own #LABELS table, including substitutions made by
// the installed game. The phone doesn't show desktop shortcut markup.
fn label(cx: &UiCx<'_>, offset: u32) -> String {
	let bytes = civ3_game::state::labels::get(cx.gs, cx.es, offset).unwrap_or_default();
	dialog::clean(&crate::labels::text(bytes))
}

#[derive(Clone, Copy, PartialEq, Eq, Debug, Default)]
enum Panel {
	#[default]
	Closed,
	Guide(guide::Chapter),
	Orders,
	Stack,
	Empire,
	World,
	Turn,
	Players,
	Messages,
}

pub(crate) const DOUBLE_TAP_MS: u32 = 500;

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
enum Action {
	None,
	Panel(Panel),
	Map(map::Command),
	Terrain(View),
	CityIcon(i32),
	Navigator(View),
	Scroll(i32),
	Track(Rect),
	Thumb(i32),
	Letters(bool),
	Jump(i32),
	Dialog(dialog::Choice),
	City(city::Command),
	Book(book::Command),
	Preferences(i32),
	Advisors(advisors::Command),
	Espionage(espionage::Command),
	Report(reports::Command),
	Victory(u8),
	Era(i32),
	ScenarioDetails(bool),
	End(end::Command),
	Palace(palace::Command),
	Culture(culture::Command),
	Military(military::Command),
	Multiplayer(multiplayer::Command),
	Players(players::Command),
	Foreign(foreign::Command),
	Diplomacy(diplomacy::Command),
	Slider(WindowId, Rect),
	Rate(bool, Rect),
	Science(science::Command),
	Setup(setup::Command),
	CityTiles(View),
	Edit(WindowId),
	Type(keyboard::Key),
	Title(i32),
	Sheet,
	Key(u32),
	Click(i32, i32),
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
struct Focus {
	id: WindowId,
	class: ClassId,
}

impl Focus {
	fn upkeep_notice(self, cx: &UiCx<'_>) -> bool {
		use crate::popup::BasePopup;
		matches!(
			self.class,
			ClassId::GamePopup | ClassId::AdvisorMessagePopup
		) && (cx.gs.mp_peer.waiting != 0
			|| cx
				.ui
				.phone
				.as_ref()
				.is_some_and(|p| p.pending_notice == Some(self)))
			&& cx.ui.windows.part::<BasePopup>(self.id).flags & BasePopup::NONBLOCKING != 0
			&& cx.ui.window_system.modal_window != Some(self.id)
	}

	fn ready(self, cx: &UiCx<'_>, owner: Option<WindowId>) -> bool {
		let ui = &*cx.ui;
		// A screen can present its finished work inside its own paint
		// callback. Reentrant paints from controls and queued events
		// can still see an empty portrait or a partially built list.
		if owner != Some(self.id) && ui.windows.window(self.id).state & Window::PAINTING != 0 {
			return false;
		}
		match self.class {
			// The first page is painted before the book goes modal.
			ClassId::Civilopedia => ui.window_system.modal_window == Some(self.id),
			ClassId::PlayerSetup => ui
				.phone
				.as_ref()
				.is_none_or(|p| !p.setup.waiting_for_portrait),
			// Opening a new loading stage clears the old bar before
			// the game supplies the stage's first step or description.
			ClassId::ProgressBar => {
				let bar = ui
					.windows
					.part::<crate::engine::window::ProgressBar>(self.id);
				bar.steps_done > 0 || !bar.label.is_empty()
			}
			// Choosing a scenario paints its description once before
			// generating the preview, then paints both together.
			ClassId::ScenarioScreen => {
				ui.windows
					.part::<crate::scenario_list::ScenarioScreen>(self.id)
					.previewed
					!= 1
			}
			// Loading flushes paints while the picker still owns the
			// previous roster. Network polling also updates one record
			// at a time, rebuilding its controls on the next poll.
			ClassId::NetSetupWindow => {
				ui.alpha_save.is_none()
					&& ui
						.windows
						.part::<crate::mp_setup_screen::NetSetupWindow>(self.id)
						.redraw
						== 0
			}
			// Moving to another city repaints the terrain before its yields.
			ClassId::CityManagementWindow => {
				let city = ui
					.windows
					.part::<crate::city_form::CityManagementWindow>(self.id)
					.city;
				// The first city lessons open after the city paints but
				// before it takes focus. Their backdrop needs its controls.
				let teaching = cx.gs.tutorial.active != 0
					&& cx.gs.tutorial.given[Civ3Tutorial::CITIZENS as usize] == 0;
				(ui.window_system.modal_window == Some(self.id) || teaching)
					&& city.is_some()
					&& cx.gs.scenario.map.renderer.city == city
					&& ui.phone.as_ref().is_some_and(|p| p.city.painted == city)
			}
			// The first paint after world generation still has a black
			// console. Wait for the starting tiles and units together.
			ClassId::GamePopup if dialog::is_introduction(ui.windows.part(self.id)) => {
				ui.animator().map_redraw == 0
			}
			ClassId::GameInterface => map::ready(cx),
			_ => true,
		}
	}
}

// These have phone-sized replacements over live terrain or artwork.
// Keep their native surfaces for the pictures and links, but don't
// stamp them into the underlying image as a second set of controls.
pub(crate) fn replaced_control(ui: &InterfaceState, id: WindowId) -> bool {
	let window = &ui.windows[id];
	let class = window.class.id();
	if class == ClassId::GraphicWindow {
		// The turn window carries unit animations. The other plain
		// surfaces (popup portraits and the queue) belong to controls.
		return id != ui.turn_window();
	}
	matches!(class, ClassId::GameInterface | ClassId::TutorialPopup)
		|| window
			.window
			.parent
			.and_then(|id| ui.windows.get(id))
			.is_some_and(|p| {
				matches!(
					p.class.id(),
					ClassId::GameInterface
						| ClassId::PalaceView
						| ClassId::Credits
						| ClassId::TutorialPopup
				)
			})
}

fn visible(ui: &InterfaceState) -> impl Iterator<Item = WindowId> + '_ {
	ui.z_order
		.iter()
		.take(ui.num_windows as usize)
		.flatten()
		.copied()
		.filter(|&id| {
			ui.windows
				.get(id)
				.is_some_and(|o| o.window.style & Window::OPEN_STYLE != 0)
		})
}

type ScreenRenderer = fn(&mut UiCx<'_>, Focus, &mut Phone, &mut Layout);

// Keep ownership and drawing in the same exhaustive match. A new
// child window must never turn into a scaled copy of the desktop.
fn renderer(class: ClassId) -> Option<ScreenRenderer> {
	use ClassId::*;
	Some(match class {
		// Portraits, the production queue and the turn animation are
		// surfaces owned by a screen, even when they open first.
		Window | GraphicWindow | AdvisorChild | AdvisorWindow | CheckBox | SpriteBox
		| BaseButton | FlatButton | ProductionButton | CommandButton | ListBox
		| ComboBoxListBox | Dialogs | ClickOnlyListBox | CityWindowListBox | ImprovementList
		| ProductionList | ComboBoxTopBar | RadioButton | ScrollBar | EditBox | EditGroup => return None,
		// The game constructs these objects but never opens their screens.
		MultiDebug | NetStagingWindow | SorenAdvisor | FinancesAdvisor => return None,
		Console => |cx, _, phone, page| {
			title::draw(cx, page);
			if let Panel::Guide(chapter) = phone.panel {
				guide::draw(cx, phone, page, chapter);
			}
		},
		GameInterface => |cx, _, phone, page| map::draw(cx, phone, page),
		TileStatsWindow => |cx, f, phone, page| map::info(cx, f.id, phone, page),
		DiplomacyWindow => |cx, f, phone, page| diplomacy::draw(cx, f.id, phone, page),
		Civilopedia => |cx, _, phone, page| book::draw(cx, phone, page),
		PreferencesWindow => |cx, f, phone, page| preferences::preferences(cx, f.id, phone, page),
		RemasterSettingsDialog => |cx, f, phone, page| preferences::remaster(cx, f.id, phone, page),
		CultureAdvisor | DomesticAdvisor | ForeignAdvisor | MilitaryAdvisor | TechChooser
		| TradeAdvisor => |cx, f, phone, page| advisors::draw(cx, f, phone, page),
		SpaceShipView => |cx, f, phone, page| reports::spaceship(cx, f.id, phone, page),
		WonderWindow => |cx, f, phone, page| reports::wonders(cx, f.id, phone, page),
		Demographics => |cx, f, phone, page| reports::demographics(cx, f.id, phone, page),
		VictoryScreen => |cx, f, phone, page| end::leaders(cx, f.id, phone, page),
		ReplayScreen => |cx, f, phone, page| end::replay(cx, f.id, phone, page),
		RankView => |cx, f, phone, page| end::ranking(cx, f.id, phone, page),
		HallOfFame => |cx, f, phone, page| end::hall(cx, f.id, phone, page),
		CampaignRecordWindow => |cx, f, phone, page| end::campaigns(cx, f.id, phone, page),
		Credits => |cx, f, _, page| end::credits(cx, f.id, page),
		HistographView => |cx, f, phone, page| victory::draw(cx, f.id, phone, page),
		EspionageWindow => |cx, f, phone, page| espionage::draw(cx, f.id, phone, page),
		ScenarioScreen => |cx, f, phone, page| scenarios::draw(cx, f.id, phone, page),
		ProgressBar | EraSplash | WonderSplash => {
			|cx, f, phone, page| splash::draw(cx, f, phone, page)
		}
		NetLobbyWindow => |cx, _, phone, page| multiplayer::lobby(cx, phone, page),
		FiltersWindow => |cx, _, phone, page| multiplayer::filters(cx, phone, page),
		GameSpyWindow | ConnectionWindow | LinkLossWindow => {
			|cx, f, phone, page| multiplayer::waiting(cx, f, phone, page)
		}
		NetSetupWindow => |cx, f, phone, page| multiplayer::setup(cx, f.id, phone, page),
		WorldSetup => |cx, f, phone, page| setup::world(cx, f.id, phone, page),
		PlayerSetup => |cx, f, phone, page| setup::player(cx, f.id, phone, page),
		CityManagementWindow | Governor => |cx, f, phone, page| city::draw(cx, f, phone, page),
		PullDown
		| Civ3PullDown
		| AlphaSave
		| BasePopup
		| GamePopup
		| MainMenu
		| GreatBooksPopup
		| SessionBeginWaitPopup
		| AdvisorMessagePopup
		| TutorialPopup
		| ComboBoxListPopup => |cx, f, phone, page| dialog::draw(cx, f, phone, page),
		PalaceView => |cx, f, phone, page| palace::draw(cx, f.id, phone, page),
		CityView => |_, _, phone, page| phone.aerial_view(page),
	})
}

fn focus(cx: &UiCx<'_>) -> Option<Focus> {
	let ui = &*cx.ui;
	for id in visible(ui) {
		let class = ui.windows.get(id)?.class.id();
		// The advisor frame is exposed between tabs, and the console
		// still holds the desktop title while a game starts.
		if class == ClassId::AdvisorWindow
			|| (class == ClassId::Console && ui.main_menu_shown == 0)
			|| (class == ClassId::GameInterface && cx.gs.no_game_running != 0)
		{
			return None;
		}
		if renderer(class).is_none() {
			continue;
		}
		let replay = ui.replay_screen.id;
		if matches!(class, ClassId::GamePopup | ClassId::BasePopup)
			&& ui
				.windows
				.part::<crate::replay_screen::ReplayScreen>(replay)
				.popup_form
				== Some(id)
			&& ui.windows.window(replay).style & Window::OPEN_STYLE != 0
		{
			return Some(Focus {
				id: replay,
				class: ClassId::ReplayScreen,
			});
		}
		return Some(Focus { id, class });
	}
	None
}

fn contains(area: Rect, x: i32, y: i32) -> bool {
	(area.left..area.right).contains(&x) && (area.top..area.bottom).contains(&y)
}

#[derive(Clone, Copy)]
enum Drag {
	Control,
	Scroll,
	Thumb {
		start_y: i32,
		offset: i32,
		travel: i32,
	},
	PanWhileAiming,
	Destination {
		go_to: Option<i32>,
		moved: bool,
	},
}

#[derive(Clone, Copy)]
struct Press {
	action: Action,
	x: i32,
	y: i32,
	drag: Drag,
}

impl Press {
	// A short menu can follow the finger to another row. In a long
	// menu the same motion scrolls and must never choose a command.
	fn slides_to(self, target: Action) -> bool {
		use dialog::Choice::{Menu, Pick, Radio};
		if !matches!(self.drag, Drag::Control) {
			return false;
		}
		match (self.action, target) {
			(Action::Dialog(Menu(a, _)), Action::Dialog(Menu(b, _)))
			| (Action::Dialog(Radio(a, ..)), Action::Dialog(Radio(b, ..))) => a == b,
			(Action::Dialog(Pick(a, _)), Action::Dialog(Pick(b, _))) => a == b,
			// Touch controls sits among the game's own main menu entries.
			(Action::Panel(Panel::Guide(_)), Action::Dialog(Radio(_, _, true)))
			| (Action::Dialog(Radio(_, _, true)), Action::Panel(Panel::Guide(_)))
			| (Action::Panel(Panel::Guide(_)), Action::Panel(Panel::Guide(_))) => true,
			_ => false,
		}
	}
}

struct Layout {
	device: Device,
	clip: Rect,
	views: Vec<View>,
	map_scroll: (i32, i32),
	viewport: Option<Viewport>,
	elements: Vec<Element>,
	hits: Vec<(Rect, Action)>,
	dismiss: Action,
	references: Vec<(Rect, book::Command)>,
	pressed: Option<Press>,
	scroll_area: Rect,
	row_height: i32,
	chat: bool,
	max_offset: i32,
}

impl Layout {
	fn new(device: Device, pressed: Option<Press>) -> Self {
		Self {
			device,
			clip: device.bounds(),
			views: Vec::new(),
			map_scroll: (0, 0),
			viewport: None,
			elements: Vec::new(),
			hits: Vec::new(),
			dismiss: Action::None,
			references: Vec::new(),
			pressed,
			scroll_area: Rect::default(),
			row_height: 0,
			chat: false,
			max_offset: 0,
		}
	}

	fn hit(&mut self, area: Rect, action: Action) -> bool {
		let area = area.intersect(self.clip).intersect(self.device.safe);
		if !area.empty() {
			self.hits.push((area, action));
		}
		action != Action::None
			&& self.pressed.is_some_and(|p| {
				contains(area, p.x, p.y) && (p.action == action || p.slides_to(action))
			})
	}

	// Even a disabled project or a unit that has moved can be
	// inspected. A reference never enables a tap on its row.
	fn explain(&mut self, area: Rect, article: Action) {
		let area = area.intersect(self.clip).intersect(self.device.safe);
		if let Action::Book(command) = article
			&& !area.empty()
		{
			self.references.push((area, command));
		}
	}

	fn clear_hits(&mut self) {
		self.hits.clear();
		self.references.clear();
		self.viewport = None;
		self.dismiss = Action::None;
	}

	fn action(&self, x: i32, y: i32) -> Action {
		self.hits
			.iter()
			.rev()
			.find(|(area, _)| contains(*area, x, y))
			.map_or(Action::None, |(_, action)| *action)
	}
}

#[derive(Clone, Copy)]
struct Viewport {
	bounds: Rect,
	area: Rect,
	fit: bool,
}

impl Viewport {
	fn view(self, lens: &Lens) -> View {
		if self.fit {
			lens.view(self.bounds, self.area)
		} else {
			lens.cover(self.bounds, self.area)
		}
	}
}

impl Layout {
	fn sheet(&mut self, lens: &Lens, source: Rect, target: Rect) {
		let viewport = Viewport {
			bounds: source,
			area: target,
			fit: false,
		};
		self.show_sheet(lens, viewport);
	}

	fn show_sheet(&mut self, lens: &Lens, viewport: Viewport) {
		let view = viewport.view(lens);
		self.paint(view.target, paint::Paint::Cutout);
		self.views.push(view);
		self.viewport = Some(viewport);
		self.hit(view.target, Action::Sheet);
	}
}

#[derive(Default, Clone, Copy)]
struct Lens {
	zoom: i32,
	x: i32,
	y: i32,
}

impl Lens {
	fn view(&self, bounds: Rect, area: Rect) -> View {
		let fit = (area.width() as f32 / bounds.width() as f32)
			.min(area.height() as f32 / bounds.height() as f32);
		let scale = fit * 1.5_f32.powi(self.zoom);
		let w = ((area.width() as f32 / scale).round() as i32).min(bounds.width());
		let h = ((area.height() as f32 / scale).round() as i32).min(bounds.height());
		let mut source = pieces::centered(bounds, w, h);
		source.left = (source.left + self.x).clamp(bounds.left, bounds.right - w);
		source.top = (source.top + self.y).clamp(bounds.top, bounds.bottom - h);
		source.right = source.left + w;
		source.bottom = source.top + h;
		let target = pieces::centered(
			area,
			(w as f32 * scale).round() as i32,
			(h as f32 * scale).round() as i32,
		);
		View { source, target }
	}

	fn cover(&self, bounds: Rect, area: Rect) -> View {
		let scale = (area.width() as f32 / bounds.width() as f32)
			.max(area.height() as f32 / bounds.height() as f32)
			* 1.5_f32.powi(self.zoom);
		let w = (area.width() as f32 / scale).round() as i32;
		let h = (area.height() as f32 / scale).round() as i32;
		let x = ((bounds.width() - w) / 2 + self.x).clamp(0, bounds.width() - w);
		let y = ((bounds.height() - h) / 2 + self.y).clamp(0, bounds.height() - h);
		View {
			source: Rect::sized(bounds.left + x, bounds.top + y, w, h),
			target: area,
		}
	}

	fn pan(&mut self, bounds: Rect, s: Rect, dx: i32, dy: i32) {
		self.x = (s.left - bounds.left + dx).clamp(0, bounds.width() - s.width())
			- (bounds.width() - s.width()) / 2;
		self.y = (s.top - bounds.top + dy).clamp(0, bounds.height() - s.height())
			- (bounds.height() - s.height()) / 2;
	}
}

struct Backdrop {
	area: Rect,
	image: Arc<Picture>,
}

// A chain of dialogs can share one parent. Keep its controls for
// tutorial pointers and its place for when it takes focus again.
struct CoveredScreen {
	owner: Focus,
	hits: Vec<(Rect, Action)>,
	panel: Panel,
	offset: i32,
	lens: Lens,
	backdrop: Option<Backdrop>,
	portrait: Option<Arc<Picture>>,
}

#[derive(Default)]
pub(crate) struct Phone {
	assets: Assets,
	pub status: map::Status,
	pub city_labels: Vec<CityLabel>,
	pub tile: map::Tile,
	pub diplomacy: diplomacy::Talk,
	pub spy: espionage::Spy,
	pub reports: reports::Reports,
	pub victory: victory::Victory,
	pub end: end::Ending,
	pub advisors: advisors::Advisors,
	pub city: city::CityScreen,
	pub setup: setup::Setup,
	pub multiplayer: multiplayer::Multiplayer,
	pub players: players::Players,
	pub scenarios: scenarios::Scenarios,
	map: map::Map,
	map_update: Option<MapUpdate>,
	book: book::Book,
	covered: Vec<CoveredScreen>,
	pending_notice: Option<Focus>,
	portrait: Option<Arc<Picture>>,
	panel: Panel,
	settings_tab: i32,
	keyboard: Option<keyboard::Keyboard>,
	backdrop: Option<Backdrop>,
	loading_backdrop: Option<Backdrop>,
	game_start: Option<splash::GameStart>,
	chooser: Option<(dialog::Picker, i32)>,
	letters: bool,
	offset: i32,
	focus: Option<Focus>,
	layout: Option<Layout>,
	pressed: Option<Press>,
	lens: Lens,
	next_frame: u64,
	last_click: Option<(u64, i32, i32)>,
	last_activation: Option<(u64, i32, i32, Action)>,
}

// Publish city labels and the minimap with the terrain, even when the
// last touch or timer refreshed the controls less than a frame ago.
pub(crate) fn map_drawn(cx: &mut UiCx<'_>) {
	if let Some(phone) = &mut cx.ui.phone
		&& phone.is_map()
	{
		phone.next_frame = 0;
	}
}

// Input and timers can update the controls of the current screen. Only
// a blit can supply the artwork for a new one. Prepare its controls just
// before the copy so the presenter sees both halves in the same frame.
pub(crate) fn presenting(cx: &mut UiCx<'_>, owner: Option<WindowId>, area: Option<&UiRect>) {
	let Some(device) = display::phone_device() else {
		return;
	};
	let screen = phone::GAME.rect();
	let area = area.copied().map_or(screen, Rect::from).intersect(screen);
	let paint = civ3_window::placement().and_then(|(_, paint)| paint);
	let next = focus(cx).filter(|f| {
		f.ready(cx, owner)
			&& (f.class != ClassId::GameInterface || map::can_present(cx, paint.is_some()))
	});
	let notice = next.filter(|f| f.upkeep_notice(cx));
	let phone = cx.ui.phone.get_or_insert_default();
	// A synchronous control blit can occur halfway through rebuilding a
	// list. Its owner still has a paint queued for the complete window.
	if let Some(f) = next
		&& (area == screen || paint.is_some())
	{
		// During network upkeep the game opens notices one by one,
		// then puts urgent questions and meetings ahead of them.
		if notice.is_some() && phone.focus != Some(f) {
			phone.pending_notice = notice;
			phone.release_views();
			return;
		}
		update(
			cx,
			device,
			f,
			Some(paint.map_or(area, |r| area.intersect(r))),
		);
	} else if phone.focus != next {
		phone.release_views();
	}
}

// A covered notice gets its own repaint when the player dismisses
// the question above it. Only publish an uncovered notice here.
pub(crate) fn show_upkeep_notice(cx: &mut UiCx<'_>) {
	if cx.gs.mp_peer.waiting == 0
		&& let Some(f) = cx.ui.phone.as_mut().and_then(|p| p.pending_notice.take())
		&& focus(cx) == Some(f)
		&& f.ready(cx, None)
		&& let Some(device) = display::phone_device()
	{
		update(cx, device, f, None);
	}
}

pub(crate) fn refresh(cx: &mut UiCx<'_>, device: Device) -> bool {
	let Some(f) = focus(cx).filter(|f| f.ready(cx, None)) else {
		return false;
	};
	// The title draws the released button, then finishes pumping the
	// batch of events before opening the chosen screen.
	if f.class == ClassId::Console && cx.ui.main_menu_choice != -1 {
		return false;
	}
	// Diplomacy pumps queued events after drawing a new exchange
	// but before presenting it. Neither set of replies can take a
	// touch until the player sees the new conversation.
	if f.class == ClassId::DiplomacyWindow && crate::diplomacy_text::form(cx, f.id).drawn != 0 {
		return false;
	}
	if f.class == ClassId::GameInterface && !map::commands_ready(cx) {
		return false;
	}
	let Some(phone) = cx
		.ui
		.phone
		.as_ref()
		.filter(|p| p.focus == Some(f) && p.layout.is_some())
	else {
		return false;
	};
	if f.class != ClassId::GameInterface || !phone.awaiting_path(cx) {
		update(cx, device, f, None);
	}
	true
}

fn update(cx: &mut UiCx<'_>, device: Device, f: Focus, blit: Option<Rect>) {
	let now = civ3_core::clock::now_us();
	let mut phone = cx.ui.phone.take().unwrap();
	if phone
		.layout
		.as_ref()
		.is_some_and(|p| p.device != device || !display::has_phone_layer())
	{
		phone.layout = None;
		phone.pressed = None;
		phone.last_activation = None;
		phone.next_frame = 0;
	}
	if phone.focus != Some(f) {
		if let Some(old) = phone.focus {
			phone.remember_position(old);
		}
		let offset = phone.advisors.restore(f);
		let offset = phone.reports.restore(f).unwrap_or(offset);
		let offset = phone.city.restore(f).unwrap_or(offset);
		let restore = phone.change_layer(cx.ui, device, f);
		phone.focus = Some(f);
		phone.layout = None;
		phone.lens = Lens::default();
		phone.pressed = None;
		phone.last_click = None;
		phone.keyboard = None;
		phone.chooser = None;
		phone.letters = false;
		phone.panel = Panel::Closed;
		phone.book = book::Book::default();
		phone.end.clear();
		phone.portrait = None;
		phone.offset = offset;
		if let Some(saved) = restore {
			phone.panel = saved.panel;
			phone.backdrop = saved.backdrop;
			phone.portrait = saved.portrait;
			phone.lens = saved.lens;
			phone.offset = saved.offset;
		} else if phone.covered.is_empty() {
			phone.settings_tab = 0;
			phone.advisors.tree_era = None;
			phone.setup.reset();
			phone.scenarios.reset();
			phone.diplomacy.close();
			phone.spy.reset();
		}
		phone.next_frame = 0;
	}
	if now >= phone.next_frame || phone.layout.is_none() {
		let mut page = Layout::new(device, phone.pressed);
		let scroll = phone.offset;
		if let Some((_, saved)) = phone.chooser {
			phone.offset = saved;
		}
		let draw = renderer(f.class).expect("only a phone screen can take focus");
		draw(cx, f, &mut phone, &mut page);
		// Nested controls must never inherit the list's clipping rectangle.
		page.clip = device.bounds();
		if phone.chooser.is_some() {
			phone.offset = scroll;
			dialog::dropdown(cx, &mut page, &phone);
		}
		if let Some(kb) = phone.keyboard.as_mut() {
			page.clip = device.bounds();
			kb.draw(cx, &mut page, &mut phone.assets);
		}
		// An input poll can see the new era and camera before the tech
		// tree has been copied. Publish changes to a live view with
		// the paint that supplies its new pixels.
		if blit.is_none()
			&& !page.views.is_empty()
			&& let Some(area) = civ3_window::pending_paint()
			&& page.views.iter().any(|v| !area.intersect(v.source).empty())
		{
			cx.ui.phone = Some(phone);
			return;
		}
		// A control can repaint a small rectangle during its owner's
		// first draw. The rest of the framebuffer still belongs to the
		// previous window until the owner's own invalidation is handled.
		if phone.layout.is_none()
			&& let Some(area) = blit
			&& page
				.views
				.iter()
				.any(|v| area.intersect(v.source) != v.source)
		{
			display::release_phone_layer();
			cx.ui.phone = Some(phone);
			return;
		}
		let damage = match &phone.layout {
			Some(old) => paint::damage(&old.elements, &page.elements),
			None => Some(device.bounds()),
		};
		if damage.is_some()
			|| phone
				.layout
				.as_ref()
				.is_some_and(|old| old.views != page.views)
		{
			display::paint_phone(&page.views, |pixels| {
				if let Some(area) = damage {
					phone.assets.render(device, &page.elements, area, pixels);
				}
			});
		}
		// Redrawing an original list can pump events while its row count
		// is still growing. Clamp the visible slice, and change the stored
		// position only on input, once the full list has been laid out.
		phone.layout = Some(page);
		phone.next_frame = now + 16_000;
	}
	cx.ui.phone = Some(phone);
}

impl Phone {
	// A dialog covers its caller, but visiting a city hides the advisor
	// before the city paints. Save the position when the caller loses focus.
	fn remember_position(&mut self, f: Focus) {
		self.advisors.remember(f, self.offset);
		self.reports.remember(f, self.offset);
		self.city.remember(f, self.offset);
	}

	fn change_layer(
		&mut self,
		ui: &InterfaceState,
		device: Device,
		next: Focus,
	) -> Option<CoveredScreen> {
		let loading = self.loading_backdrop.take();
		let snapshot = || {
			Picture::backdrop(device).map(|image| Backdrop {
				area: device.bounds(),
				image: Arc::new(image),
			})
		};
		while let Some(parent) = self.covered.last() {
			if parent.owner == next {
				return self.covered.pop();
			}
			if visible(ui).any(|id| id == parent.owner.id) {
				break;
			}
			self.covered.pop();
			self.backdrop = None;
		}
		let book = next.class == ClassId::Civilopedia;
		if next.class == ClassId::SessionBeginWaitPopup || !book && !dialog::nested(ui, next) {
			// Loading can outlive the browser, setup, or lobby that started it.
			self.covered.clear();
			self.backdrop = match next.class {
				// Terrain generation, player setup, and the multiplayer
				// wait share a background across separate windows.
				ClassId::ProgressBar | ClassId::SessionBeginWaitPopup => loading.or_else(snapshot),
				_ => None,
			};
			return None;
		}
		// Looking up a term can temporarily hide the calling window.
		// Ordinary map dialogs use the terrain alone. Lessons point at
		// the controls, so keep the complete map for those.
		if let Some(owner) = self.focus.filter(|old| {
			book || (old.id != next.id
				&& old.class != ClassId::Console
				&& (old.class != ClassId::GameInterface || next.class == ClassId::TutorialPopup)
				&& visible(ui).any(|id| id == old.id))
		}) {
			self.covered.push(CoveredScreen {
				owner,
				hits: self.layout.take().map(|p| p.hits).unwrap_or_default(),
				panel: self.panel,
				offset: self.offset,
				lens: self.lens,
				backdrop: self.backdrop.take(),
				portrait: self.portrait.take(),
			});
			if !book {
				self.backdrop = snapshot();
			}
		} else if self.covered.is_empty() {
			self.backdrop = None;
		}
		None
	}

	pub(crate) fn window_hidden(&mut self, id: WindowId) {
		if self.pending_notice.is_some_and(|f| f.id == id) {
			self.pending_notice = None;
		}
		// Network notices can close under another dialog and reopen
		// with new text and a different portrait in the same window.
		if !self.focus.is_some_and(|f| f.class == ClassId::Civilopedia) {
			self.covered.retain(|screen| screen.owner.id != id);
		}
		if let Some(f) = self.focus.filter(|f| f.id == id) {
			self.remember_position(f);
			if f.class == ClassId::ProgressBar {
				self.loading_backdrop = self.backdrop.take();
				if self.game_start == Some(splash::GameStart::World) {
					self.game_start = Some(splash::GameStart::Players);
				}
			}
			self.release_views();
			self.focus = None;
			self.layout = None;
			self.pressed = None;
		}
	}

	fn release_views(&mut self) {
		if self.layout.as_ref().is_some_and(|p| !p.views.is_empty()) {
			display::release_phone_layer();
			self.layout = None;
		}
	}

	fn first_row(&self) -> i32 {
		let Some(page) = &self.layout else {
			return 0;
		};
		if page.row_height > 0 {
			self.offset.min(page.max_offset) / page.row_height
		} else {
			0
		}
	}

	fn is_map(&self) -> bool {
		self.focus
			.is_some_and(|f| f.class == ClassId::GameInterface)
	}

	fn aerial_view(&self, page: &mut Layout) {
		let area = page.device.bounds();
		page.sheet(&self.lens, phone::GAME.rect(), area);
		let safe = page.device.safe;
		let r = Rect::sized(safe.right - 51, safe.top + 1, 50, 48);
		let pressed = page.hit(r, Action::Key(key::ESCAPE));
		page.image(
			r,
			pieces::CITY_BUTTONS,
			154,
			if pressed { 97 } else { 1 },
			42,
			46,
		);
	}

	fn zoom(&mut self, step: i32, x: i32, y: i32) {
		let Some(page) = &self.layout else {
			return;
		};
		let (Some(&view), Some(viewport)) = (page.views.first(), page.viewport) else {
			return;
		};
		let at = view.point(x, y);
		self.lens.zoom = (self.lens.zoom + step).clamp(0, 4);
		let next = viewport.view(&self.lens);
		let here = next.point(x, y);
		self.lens
			.pan(viewport.bounds, next.source, at.0 - here.0, at.1 - here.1);
		if self.lens.zoom == 0 {
			self.lens = Lens::default();
		}
	}

	// A second tap can land on a different control revealed by the first,
	// even across a window change. Keep rapid repeats of the same command
	// and allow keys to change case between taps.
	fn tap_action(&mut self, action: Action, x: i32, y: i32, now: u64) -> Action {
		let mut double = false;
		if let Some((then, px, py, previous)) = self.last_activation
			&& x.abs_diff(px) < 18
			&& y.abs_diff(py) < 18
		{
			// Centering the map can change its source rectangle between taps.
			let same = action == previous
				|| matches!((previous, action), (Action::Terrain(_), Action::Terrain(_)));
			if now - then < 250_000
				&& !same
				&& !matches!((previous, action), (Action::Type(_), Action::Type(_)))
			{
				return Action::None;
			}
			double = same && now - then < u64::from(DOUBLE_TAP_MS) * 1000;
		}
		self.last_activation = Some((now, x, y, action));
		if !double {
			return action;
		}
		match action {
			// A second tap while aiming must resolve to a tile, even when
			// it is close enough to the first to count as a double tap.
			Action::Terrain(_) if self.map.target.is_none() => Action::Map(map::Command::DoubleTap),
			Action::Dialog(dialog::Choice::File(id, _, false)) => {
				Action::Dialog(dialog::Choice::AcceptFile(id))
			}
			// A folder opened on the first tap. The same row now belongs
			// to a different directory.
			Action::Dialog(dialog::Choice::File(_, _, true)) => {
				self.last_activation = None;
				Action::None
			}
			Action::Dialog(dialog::Choice::List(id, _)) => {
				Action::Dialog(dialog::Choice::AcceptList(id))
			}
			Action::Foreign(foreign::Command::Leader(i))
				if i > 0 && !self.advisors.foreign.compare =>
			{
				Action::Foreign(foreign::Command::Contact(i))
			}
			_ => action,
		}
	}

	fn tap(&mut self, x: i32, y: i32, hold: bool) -> Action {
		let page = self.layout.as_ref().unwrap();
		let palace = self.focus.is_some_and(|f| f.class == ClassId::PalaceView);
		let Some(press) = &mut self.pressed else {
			return Action::None;
		};
		let action = press.action;
		if action != page.action(x, y) {
			self.pressed = None;
			return Action::None;
		}
		if hold {
			if let Some(&(_, topic)) = page
				.references
				.iter()
				.rev()
				.find(|(r, _)| contains(*r, x, y))
			{
				self.pressed = None;
				phone::long_press();
				return Action::Book(topic);
			}
			// Taking time to lift a finger must still operate a button.
			// Consume the press early only for context actions.
			match action {
				// A desktop right-click cancels targeting, and a tap on
				// the destination commits it. Keep tracking a possible
				// drag without doing either on a stationary hold.
				Action::Terrain(_)
					if matches!(
						press.drag,
						Drag::PanWhileAiming | Drag::Destination { go_to: None, .. }
					) =>
				{
					press.action = Action::None;
					return Action::None;
				}
				Action::Type(keyboard::Key::Position) => {
					phone::long_press();
					press.action = Action::Type(keyboard::Key::Select);
					return action;
				}
				Action::Terrain(_)
				| Action::CityIcon(_)
				| Action::CityTiles(_)
				| Action::Culture(culture::Command::Select(_))
				| Action::Foreign(foreign::Command::Leader(_)) => (),
				Action::Sheet if !palace => (),
				_ => return Action::None,
			}
			phone::long_press();
		}
		self.pressed = None;
		let now = civ3_core::clock::now_us();
		let action = if hold || action == Action::None {
			action
		} else {
			self.tap_action(action, x, y, now)
		};
		let page = self.layout.as_ref().unwrap();
		match action {
			Action::Terrain(view) => {
				if !contains(view.target, x, y) {
					return Action::None;
				}
				let (x, y) = view.point(x, y);
				return Action::Map(map::Command::Select(x, y, hold));
			}
			Action::CityIcon(icon) => {
				return Action::Map(map::Command::Icon(icon, hold));
			}
			Action::CityTiles(view) => {
				let (x, y) = view.point(x, y);
				return Action::City(city::Command::Tile(x, y, hold));
			}
			Action::Navigator(_) if self.panel == Panel::Closed => {
				return Action::Panel(Panel::World);
			}
			Action::Navigator(view) => {
				let (x, y) = view.point(x, y);
				return Action::Map(map::Command::Locate {
					x,
					y,
					dragging: false,
				});
			}
			Action::Culture(culture::Command::Select(k)) if hold => {
				return Action::Advisors(advisors::Command::Open(k));
			}
			Action::Foreign(foreign::Command::Leader(i)) if hold => {
				return Action::Foreign(foreign::Command::Read(i));
			}
			Action::Jump(offset) => {
				self.letters = false;
				self.offset = offset;
			}
			Action::Track(track) => {
				self.offset = page.snap(
					(y - track.top).clamp(0, track.height()) * page.max_offset / track.height(),
				);
			}
			Action::Scroll(by) => {
				self.offset = (self.offset.min(page.max_offset) + by).clamp(0, page.max_offset);
			}
			Action::Sheet => {
				let (x, y) = page.views[0].point(x, y);
				if palace {
					return Action::Palace(palace::Command::Preview(x, y));
				}
				let double = !hold
					&& self.last_click.is_some_and(|(then, px, py)| {
						now - then < u64::from(DOUBLE_TAP_MS) * 1000
							&& x.abs_diff(px) < 12
							&& y.abs_diff(py) < 12
					});
				self.last_click = (!hold && !double).then_some((now, x, y));
				phone::click_from_touch(x, y, hold, double);
			}
			_ => return action,
		}
		Action::None
	}

	fn pan(&mut self, px: i32, py: i32, x: i32, y: i32) -> Action {
		let page = self.layout.as_ref().unwrap();
		if let Some(&view) = page.views.first() {
			let (ax, ay) = view.point(x, y);
			let (bx, by) = view.point(px, py);
			if self.is_map() && self.panel == Panel::Closed {
				return Action::Map(map::Command::Pan(bx - ax, by - ay));
			}
			if let Some(viewport) = page.viewport {
				self.lens
					.pan(viewport.bounds, view.source, bx - ax, by - ay);
			}
		}
		Action::None
	}

	fn drag(&mut self, x: i32, y: i32) -> Action {
		let Some(press) = &mut self.pressed else {
			return Action::None;
		};
		let page = self.layout.as_ref().unwrap();
		let (px, py) = (press.x, press.y);
		(press.x, press.y) = (x, y);
		match press.action {
			Action::Navigator(view) => {
				if !contains(view.target, x, y) {
					return Action::None;
				}
				let (x, y) = view.point(x, y);
				return Action::Map(map::Command::Locate {
					x,
					y,
					dragging: true,
				});
			}
			Action::Track(track) => {
				self.offset =
					(y - track.top).clamp(0, track.height()) * page.max_offset / track.height();
				return Action::None;
			}
			Action::Slider(..)
			| Action::Rate(..)
			| Action::Type(keyboard::Key::Position | keyboard::Key::Select) => return press.action,
			_ => (),
		}
		match press.drag {
			// Measure from where the thumb was grabbed. Recentering it
			// under the finger can jump several rows on a short rail.
			Drag::Thumb {
				start_y,
				offset,
				travel,
			} => {
				self.offset =
					(offset + (y - start_y) * page.max_offset / travel).clamp(0, page.max_offset);
				Action::None
			}
			Drag::PanWhileAiming => self.pan(px, py, x, y),
			Drag::Scroll => {
				press.action = Action::None;
				self.offset = (self.offset.min(page.max_offset) + py - y).clamp(0, page.max_offset);
				Action::None
			}
			Drag::Destination {
				go_to,
				ref mut moved,
			} => {
				let (x, y) = match page.action(x, y) {
					Action::Terrain(view) if contains(view.target, x, y) => view.point(x, y),
					_ => return Action::None,
				};
				*moved = true;
				Action::Map(map::Command::Destination { x, y, go_to })
			}
			Drag::Control => match press.action {
				Action::Sheet
					if self.lens.zoom == 0
						&& self.focus.is_some_and(|f| f.class == ClassId::PalaceView) =>
				{
					if page.action(x, y) != Action::Sheet {
						return Action::None;
					}
					let (x, y) = page.views[0].point(x, y);
					Action::Palace(palace::Command::Preview(x, y))
				}
				Action::Sheet | Action::Terrain(_) | Action::CityIcon(_) => self.pan(px, py, x, y),
				_ => Action::None,
			},
		}
	}

	fn release(&mut self, x: i32, y: i32, cancel: bool) -> Action {
		let press = self.pressed.take();
		if !cancel {
			let page = self.layout.as_ref().unwrap();
			self.offset = page.snap(self.offset);
			let target = page.action(x, y);
			if press.is_some_and(|p| p.slides_to(target)) {
				return self.tap_action(target, x, y, civ3_core::clock::now_us());
			}
		}
		self.last_activation = None;
		match press {
			Some(Press {
				drag: Drag::Destination { go_to: Some(_), .. },
				..
			}) => self.map.drop_unit(cancel),
			// The last motion already placed the camera. Lifting over a
			// neighbouring button must not press it.
			Some(Press {
				action: Action::Navigator(_),
				..
			}) if !cancel && self.panel == Panel::World => Action::Panel(Panel::Closed),
			_ => Action::None,
		}
	}
}

pub(crate) fn contact(cx: &mut UiCx<'_>, event: &Event) {
	let Some(device) = display::phone_device() else {
		return;
	};
	map::finish_input_frame(cx);
	if !refresh(cx, device) {
		return;
	}
	let phone = cx.ui.phone.as_mut().unwrap();
	let Some(page) = &phone.layout else {
		return;
	};
	let (x, y) = (event.x, event.y);
	phone.next_frame = 0;
	let action = match event.contact {
		Contact::Start => {
			let action = page.action(x, y);
			let drag = if let Action::Thumb(travel) = action {
				Drag::Thumb {
					start_y: y,
					offset: phone.offset.min(page.max_offset),
					travel,
				}
			} else if contains(page.scroll_area, x, y) {
				Drag::Scroll
			} else if phone.is_map() && phone.panel == Panel::Closed {
				map::drag(cx, action, x, y)
			} else {
				Drag::Control
			};
			cx.ui.phone.as_mut().unwrap().pressed = Some(Press { action, x, y, drag });
			Action::None
		}
		Contact::End | Contact::Cancel => phone.release(x, y, event.contact == Contact::Cancel),
		Contact::Tap | Contact::Hold => phone.tap(x, y, event.contact == Contact::Hold),
		Contact::Drag => phone.drag(x, y),
		Contact::Pan { from_x, from_y } => phone.pan(from_x, from_y, x, y),
		Contact::ZoomIn | Contact::ZoomOut => {
			let step = if event.contact == Contact::ZoomIn {
				1
			} else {
				-1
			};
			if page
				.hits
				.iter()
				.any(|(_, a)| matches!(a, Action::CityTiles(_)))
			{
				let section = if step > 0 {
					city::Section::Fields
				} else {
					city::Section::City
				};
				Action::City(city::Command::Section(section))
			} else if phone.is_map() && phone.panel == Panel::Closed {
				Action::Map(map::Command::Zoom(step, x, y))
			} else {
				phone.zoom(step, x, y);
				Action::None
			}
		}
	};
	advisors::scroll(cx);
	reports::scroll(cx);
	victory::scroll(cx);
	espionage::scroll(cx);
	activate(cx, action, x);
}

pub(crate) fn dismiss_overlay(cx: &mut UiCx<'_>) -> bool {
	let Some(phone) = cx.ui.phone.as_ref() else {
		return false;
	};
	let Some(page) = &phone.layout else {
		return false;
	};
	let close = page.dismiss;
	if close == Action::None || phone.focus != focus(cx) {
		return false;
	}
	let phone = cx.ui.phone.as_mut().unwrap();
	phone.pressed = None;
	phone.next_frame = 0;
	activate(cx, close, 0);
	true
}

fn activate(cx: &mut UiCx<'_>, action: Action, x: i32) {
	match action {
		Action::Panel(next) => {
			let phone = cx.ui.phone.as_mut().unwrap();
			phone.panel = next;
			phone.offset = 0;
		}
		Action::Letters(open) => cx.ui.phone.as_mut().unwrap().letters = open,
		Action::Map(command) => map::handle(cx, command),
		Action::Advisors(cmd) => advisors::handle(cx, cmd),
		Action::Rate(science, r) => advisors::rate(cx, science, r, x),
		Action::Diplomacy(cmd) => diplomacy::handle(cx, cmd),
		Action::Foreign(cmd) => foreign::handle(cx, cmd),
		Action::Espionage(cmd) => espionage::handle(cx, cmd),
		Action::Report(cmd) => reports::handle(cx, cmd),
		Action::Victory(ch) => victory::handle(cx, ch),
		Action::ScenarioDetails(show) => scenarios::details(cx, show),
		Action::Era(index) => crate::era_splash::EraSplash::choose(cx, cx.ui.era_splash.id, index),
		Action::End(cmd) => end::handle(cx, cmd),
		Action::Palace(cmd) => palace::handle(cx, cmd),
		Action::Culture(cmd) => culture::handle(cx, cmd),
		Action::Military(cmd) => military::handle(cx, cmd),
		Action::Multiplayer(cmd) => multiplayer::handle(cx, cmd),
		Action::Players(cmd) => players::handle(cx, cmd),
		Action::Science(cmd) => science::handle(cx, cmd),
		Action::Preferences(tab) => {
			let phone = cx.ui.phone.as_mut().unwrap();
			phone.settings_tab = tab;
			phone.offset = 0;
		}
		Action::Slider(id, r) => preferences::slide(cx, id, r, x),
		Action::City(command) => city::handle(cx, command),
		Action::Book(command) => book::handle(cx, command),
		Action::Setup(command) => setup::handle(cx, command),
		Action::Dialog(choice) => dialog::handle(cx, choice),
		Action::Edit(id) => keyboard::show(cx, id),
		Action::Type(key) => keyboard::press(cx, key, x),
		Action::Title(item) => {
			crate::screens::main_menu::main_menu_pick(cx, item);
		}
		Action::Key(key) => {
			civ3_window::post_key_down(key);
		}
		Action::Click(x, y) => {
			let phone = cx.ui.phone.as_mut().unwrap();
			if phone.focus.is_none_or(|f| {
				!matches!(
					f.class,
					ClassId::GamePopup
						| ClassId::BasePopup
						| ClassId::PreferencesWindow
						| ClassId::RemasterSettingsDialog
				)
			}) {
				phone.offset = 0;
			}
			phone::click_from_touch(x, y, false, false);
		}
		_ => (),
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::city_form::CityManagementWindow;
	use crate::main_screen::Console;
	use crate::popup::GamePopup;
	use civ3_engine::state::EngineState;
	use civ3_game::state::GameState;

	fn phone_map(test: impl FnOnce(&mut UiCx<'_>, Focus)) {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		let mut ui = Box::new(InterfaceState::new(&mut es));
		let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
		cx.ui.phone = Some(Box::default());
		let map = Focus {
			id: cx.ui.game_interface(),
			class: ClassId::GameInterface,
		};
		test(cx, map);
	}

	#[test]
	fn nested_paints_wait_for_the_whole_map_frame() {
		phone_map(|cx, map| {
			assert!(map.ready(cx, None));
			with_map_update(cx, MapUpdate::Deferred, |cx| {
				assert!(!map.ready(cx, None));
				with_map_update(cx, MapUpdate::Deferred, |cx| assert!(!map.ready(cx, None)));
				assert!(!map.ready(cx, None));
			});
			assert!(map.ready(cx, None));
		});
	}

	#[test]
	fn reports_and_sent_chat_use_the_same_style_marks_in_the_message_log() {
		use super::paint::Caption;
		use crate::main_screen::GameInterface;
		phone_map(|cx, map| {
			let line = b"Only [combat] units can capture cities and improvements.";
			GameInterface::add_message(cx, map.id, line, 39, 65);
			GameInterface::add_chat(cx, map.id, line, 1);
			GameInterface::add_chat(cx, map.id, b"[[combat]]", 1);
			let players = &cx.ui.phone.as_ref().unwrap().players;
			let log = cx.ui.windows.part(map.id);
			assert!(players::has_report(log, line));
			let messages = players::messages(players, log, None).collect::<Vec<_>>();
			assert_eq!(
				messages[0],
				Caption::script("Only [combat] units can capture cities and improvements.")
			);
			assert_eq!(messages[1], messages[0]);
			assert_eq!(messages[2].text, "[combat]");
		});
	}

	#[test]
	fn alternating_raids_keep_both_results_in_the_message_strip() {
		use crate::main_screen::GameInterface;
		phone_map(|cx, _| {
			let id = cx.ui.game_interface();
			let preview = |cx: &mut UiCx<'_>| {
				players::preview(
					&mut cx.ui.phone.as_mut().unwrap().players,
					cx.ui.windows.part(id),
				)
				.into_iter()
				.map(|(i, label)| (i, label.text))
				.collect::<Vec<_>>()
			};
			let settler = "Our Settler has been destroyed!";
			let worker = "Our Worker has been destroyed!";
			GameInterface::add_message(cx, id, settler.as_bytes(), 39, 65);
			GameInterface::add_message(cx, id, worker.as_bytes(), 52, 40);
			let both = [(0, settler.to_owned()), (1, worker.to_owned())];
			assert_eq!(preview(cx), both);
			let log = cx.ui.windows.part(id);
			assert!(players::has_report(log, settler.as_bytes()));
			assert!(players::has_report(log, worker.as_bytes()));
			GameInterface::add_message(cx, id, settler.as_bytes(), 39, 65);
			GameInterface::add_message(cx, id, worker.as_bytes(), 52, 40);
			assert_eq!(
				preview(cx),
				[(0, format!("{settler}  ×2")), (1, format!("{worker}  ×2"))]
			);
			let messages: Vec<_> = players::messages(
				&cx.ui.phone.as_ref().unwrap().players,
				cx.ui.windows.part(id),
				None,
			)
			.map(|message| message.text)
			.collect();
			assert_eq!(messages, [settler, worker, settler, worker]);
			// The first settler report expires one frame before the
			// first worker report. The two remaining rows stay put.
			let log = cx.ui.windows.part_mut::<GameInterface>(id);
			log.message_from[0] = -1;
			assert_eq!(
				preview(cx),
				[(0, settler.to_owned()), (1, format!("{worker}  ×2"))]
			);
			cx.ui.windows.part_mut::<GameInterface>(id).message_from[1] = -1;
			assert_eq!(preview(cx), both);
			cx.ui.windows.part_mut::<GameInterface>(id).message_from[2] = -1;
			assert_eq!(preview(cx), [(1, worker.to_owned())]);
		});
	}

	#[test]
	fn an_expired_message_does_not_return_when_the_log_wraps() {
		use crate::main_screen::GameInterface;
		phone_map(|cx, _| {
			let id = cx.ui.game_interface();
			GameInterface::add_message(cx, id, b"First", 39, 65);
			for i in 1..12 {
				GameInterface::add_chat(cx, id, format!("Line {i}").as_bytes(), 1);
			}
			let players = &cx.ui.phone.as_ref().unwrap().players;
			let g = cx.ui.windows.part_mut::<GameInterface>(id);
			assert_eq!(g.next_message, 0);
			assert_eq!(players::messages(players, g, None).count(), 12);
			// The game clears old entries up to the next write slot.
			g.message_time[0] = civ3_core::timer::tick_count().wrapping_sub(14_001);
			g.message_from[1..].fill(-1);
			assert_eq!(players::messages(players, g, None).next(), None);
			assert!(!players::has_report(g, b"First"));
		});
	}

	#[test]
	fn clearing_the_hosts_acknowledgements_does_not_start_a_turn() {
		use crate::net::{mp_setup, poll, resynch};
		use civ3_game::net::multiplayer::LayerState;
		phone_map(|cx, _| {
			let can_end = |cx: &UiCx<'_>| cx.ui.phone.as_ref().unwrap().players.can_end(cx, true);
			cx.gs.multiplayer_state = LayerState::LayerHost;
			cx.ui.net.mp_setup.game_type = mp_setup::SIMULTANEOUS_MOVES;
			cx.ui.net.mp_setup.machine_count = 2;
			cx.ui
				.windows
				.part_mut::<Console>(cx.ui.console.id)
				.screen_player = 1;
			cx.gs.mp_peer.running = 1;
			assert!(can_end(cx));
			cx.gs.mp_peer.turn_done[1] = 1;
			cx.ui.net.host.turn_ended[1] = 1;
			poll::do_host_tasks(cx);
			assert!(!can_end(cx));
			cx.ui.net.host.turn_ended[2] = 1;
			poll::do_host_tasks(cx);
			assert_eq!(cx.gs.mp_peer.turn_done, [0; 9]);
			assert!(!can_end(cx));
			resynch::mp_restart(cx);
			assert!(can_end(cx));
		});
	}

	#[test]
	fn upkeep_notices_yield_to_questions_until_the_peer_finishes() {
		use crate::popup::BasePopup;
		phone_map(|cx, _| {
			let notice = Focus {
				id: cx.ui.advisor_message_popup.id,
				class: ClassId::AdvisorMessagePopup,
			};
			let question = Focus {
				id: cx.ui.popup.id,
				class: ClassId::GamePopup,
			};
			cx.ui.windows.part_mut::<BasePopup>(notice.id).flags = BasePopup::NONBLOCKING;
			cx.gs.mp_peer.waiting = 1;
			assert!(notice.upkeep_notice(cx));
			assert!(!question.upkeep_notice(cx));
			cx.ui.phone.as_mut().unwrap().pending_notice = Some(notice);
			cx.gs.mp_peer.waiting = 0;
			assert!(notice.upkeep_notice(cx));
			cx.ui.window_system.modal_window = Some(notice.id);
			assert!(!notice.upkeep_notice(cx));
			cx.ui.window_system.modal_window = None;
			cx.ui.phone.as_mut().unwrap().window_hidden(notice.id);
			assert!(!notice.upkeep_notice(cx));
		});
	}

	#[test]
	fn roster_controls_wait_for_the_poll_that_rebuilds_them() {
		use crate::mp_setup_screen::NetSetupWindow;
		phone_map(|cx, _| {
			let setup = Focus {
				id: cx.ui.net_setup_window.id,
				class: ClassId::NetSetupWindow,
			};
			cx.ui.windows.part_mut::<NetSetupWindow>(setup.id).redraw = 1;
			assert!(!setup.ready(cx, None));
			cx.ui.windows.part_mut::<NetSetupWindow>(setup.id).redraw = 0;
			assert!(setup.ready(cx, None));
		});
	}

	#[test]
	fn new_and_loaded_network_games_wait_for_session_start() {
		use civ3_game::net::{civ3_peer::Civ3Peer, multiplayer::LayerState};
		phone_map(|cx, map| {
			let console = cx.ui.console.id;
			for state in [LayerState::LayerHost, LayerState::LayerJoined] {
				cx.gs.multiplayer_state = state;
				for loading in [0, 1] {
					cx.ui.windows.part_mut::<Console>(console).loading = loading;
					cx.gs.mp_peer.turn_slices_since_reset = Civ3Peer::START_STEPS;
					assert!(!map.ready(cx, None));
					cx.gs.mp_peer.turn_slices_since_reset += 1;
					assert!(map.ready(cx, None));
				}
			}
		});
	}

	#[test]
	fn city_travel_waits_for_the_form_terrain_and_yields_to_agree() {
		phone_map(|cx, _| {
			let a = cx.gs.cities.insert(Default::default());
			let b = cx.gs.cities.insert(Default::default());
			let id = cx.ui.city_management.id;
			let screen = Focus {
				id,
				class: ClassId::CityManagementWindow,
			};
			cx.ui.window_system.modal_window = Some(id);
			cx.ui.windows.part_mut::<CityManagementWindow>(id).city = Some(a);
			cx.gs.scenario.map.renderer.city = Some(a);
			cx.ui.phone.as_mut().unwrap().city.painted = Some(a);
			assert!(screen.ready(cx, None));
			cx.ui.windows.part_mut::<CityManagementWindow>(id).city = Some(b);
			assert!(!screen.ready(cx, None));
			cx.gs.scenario.map.renderer.city = Some(b);
			assert!(!screen.ready(cx, None));
			cx.ui.phone.as_mut().unwrap().city.painted = Some(b);
			assert!(screen.ready(cx, None));
		});
	}

	#[test]
	fn only_the_screen_owning_a_surface_can_take_focus() {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		let mut ui = Box::new(InterfaceState::new(&mut es));
		let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
		let console = cx.ui.console.id;
		let turn = cx.ui.turn_window();
		let map = cx.ui.game_interface();
		let child = cx.ui.windows.make_window();
		let popup = cx.ui.popup.id;
		let portrait = cx.ui.windows.part::<GamePopup>(popup).head.id;
		let city = cx.ui.city_management.id;
		let queue = cx
			.ui
			.windows
			.part::<CityManagementWindow>(city)
			.queue_window
			.id;
		let advisors = cx.ui.advisors.id;
		let domestic = cx.ui.domestic_advisor.id;
		let top = |cx: &mut UiCx<'_>, windows: &[WindowId]| {
			cx.ui.num_windows = windows.len() as u32;
			for (i, &id) in windows.iter().enumerate() {
				cx.ui.z_order[i] = Some(id);
				cx.ui.windows.window_mut(id).style |= Window::OPEN_STYLE;
			}
			focus(cx).map(|f| f.id)
		};

		cx.ui.main_menu_shown = 1;
		assert_eq!(top(cx, &[turn, console]), Some(console));
		cx.ui.main_menu_shown = 0;
		cx.gs.no_game_running = 0;
		assert_eq!(top(cx, &[turn, console]), None);
		assert_eq!(top(cx, &[child, map]), Some(map));
		assert_eq!(top(cx, &[portrait, map, turn, console]), Some(map));
		assert_eq!(top(cx, &[portrait, popup, map]), Some(popup));
		assert_eq!(top(cx, &[queue, city, map]), Some(city));
		assert_eq!(top(cx, &[advisors, map]), None);
		assert_eq!(top(cx, &[domestic, advisors, map]), Some(domestic));
		assert!(replaced_control(cx.ui, portrait));
		assert!(replaced_control(cx.ui, queue));
		assert!(!replaced_control(cx.ui, turn));
	}
}
