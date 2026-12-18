mod art;
mod biq;
mod catalog;
mod city;
mod document;
mod forms;
mod gallery;
mod generation;
mod icons;
mod input;
mod layout;
mod legacy;
mod links;
mod map;
mod objects;
mod paint;
mod preferences;
mod records;
mod roster;
mod scenario;
mod strategy;
mod terrain;
mod territory;
use territory::Overview;
mod transfer;
mod ui;
mod world;
use art::MapColors;
use biq::CityId;
use city::CityForm;
use document::Document;
use forms::{Topic, map::Task};
use gpui::{
	App, Bounds, Context, Div, FocusHandle, FontWeight, KeyDownEvent, MouseUpEvent, Pixels, Point,
	Window, WindowBounds, WindowOptions, div, prelude::*, px, rgb, size,
};
use icons::icon;
use input::{Field, Inputs};
use map::Camera;
use objects::{Object, Placement, Target};
use paint::{Brush, Hit, Kind, Overlay, Stroke, Tiles};
use std::{
	cell::Cell,
	path::{Path, PathBuf},
	rc::Rc,
};
use terrain::*;
use transfer::Change;
use ui::book::{Book, Command};
use ui::import::ImportDialog;
use ui::tools::{Command as ToolCommand, Mode, Pane, Selection, Tools};
use ui::*;
use world::{ScenarioView, World};

const TOP: f32 = MENU_HEIGHT + 50.;
const FOOT: f32 = 28.;
const PANEL: f32 = 294.;
const ZOOMS: [f32; 20] = [
	0.02, 0.03, 0.045, 0.0625, 0.09, 0.125, 0.1875, 0.25, 0.375, 0.5, 0.625, 0.75, 0.875, 1., 1.25,
	1.5, 2., 3., 4., 5.,
];

#[derive(Clone, Copy, PartialEq)]
enum Submenu {
	Stack(Point<Pixels>, usize),
	Place(Point<Pixels>, usize),
	Remove(Point<Pixels>, usize),
	Redistribute,
	Recent,
	Zoom,
	Colors,
	Layers,
	Mini,
}

#[derive(Clone, Copy, PartialEq)]
enum Menu {
	Bar(usize),
	Submenu(Submenu),
	Mini(Point<Pixels>),
	Zoom(Point<Pixels>),
	Brush(Point<Pixels>),
	Context(Point<Pixels>),
}

#[derive(Clone, Copy, PartialEq)]
enum Draft {
	Settings(usize),
	City(CityId),
}
#[derive(Clone, Copy, PartialEq)]
enum Popup {
	Find,
	Assets,
	Options,
	Paint,
	Import,
	Change(Change),
	Book,
	Properties(CityId),
	Unapplied(Draft),
	Confirm,
	Picking,
	Menu(Menu, Option<usize>),
	Revert,
	Help,
	Error,
}
#[derive(Clone, Copy)]
enum Action {
	Find,
	GoToResult,
	CheckAssets,
	ShowAsset(usize),
	Tool(ToolCommand),
	Import,
	SelectImport(usize),
	MatchPositions,
	ImportAll(bool),
	ApplyImport,
	ConfirmImport(bool),
	BackToImport,
	Change(Change),
	ApplyChange(Change),
	Settings(Topic),
	Book(Command),
	New,
	Close,
	OpenSubmenu(Submenu),
	OpenRecent(usize),
	ClearRecent,
	Revert,
	ConfirmRevert,
	Compress,
	Save,
	SaveAs,
	Undo,
	Redo,
	EditSelection,
	Properties,
	AcceptCity,
	CityStep(Field, i32),
	Discard,
	DiscardEdits,
	ApplyEdits,
	Open,
	Installed,
	Quit,
	ZoomIn,
	ZoomOut,
	Zoom(u16),
	Colors(MapColors),
	Overview(Overview),
	OwnerFilter,
	Toolbar,
	Status,
	Minimap,
	Options,
	Option(usize),
	Fit,
	Sidebar,
	Layers,
	Toggle(u16),
	Help,
	About,
	Prev,
	Next,
	Locate,
	Dismiss,
}
enum Intent {
	New,
	Close,
	CloseDialog,
	Open(PathBuf),
	Quit,
}
struct Editor {
	#[cfg(target_os = "macos")]
	native_menu: menu::macos::MenuBar,
	home_focus: Option<usize>,
	clipboard: Option<paint::MapClip>,
	guide: Option<ui::help::Guide>,
	assets: Option<ui::assets::Report>,
	finder: Option<ui::find::Finder>,
	tools: Tools,
	import: Option<ImportDialog>,
	book: Option<Book>,
	pending: Option<Intent>,
	inputs: Inputs,
	form: Option<CityForm>,
	root: PathBuf,
	window_title: String,
	view: Option<ScenarioView>,
	camera: Camera,
	focus: FocusHandle,
	mini: Rc<Cell<Bounds<Pixels>>>,
	selected: Option<usize>,
	hover: Option<usize>,
	drag: Option<(gpui::MouseButton, Point<Pixels>, Camera)>,
	options: preferences::Options,
	layers_expanded: Option<bool>,
	menu_scroll: gpui::ScrollHandle,
	submenu_close: Option<(usize, gpui::Task<()>)>,
	inspector_scroll: gpui::ScrollHandle,
	file_dialog: rfd::AsyncFileDialog,
	preferences: preferences::Preferences,
	confirm_choice: usize,
	popup: Option<Popup>,
	error: String,
	error_scroll: gpui::ScrollHandle,
}
#[cfg(target_os = "macos")]
fn bundle_for_executable(exe: &Path) -> Option<&Path> {
	let macos = exe.parent()?;
	let contents = macos.parent()?;
	let app = contents.parent()?;
	(macos.ends_with("MacOS") && contents.ends_with("Contents") && app.extension()? == "app")
		.then_some(app)
}

fn app_bundle() -> Option<&'static Path> {
	#[cfg(target_os = "macos")]
	{
		static BUNDLE: std::sync::OnceLock<Option<PathBuf>> = std::sync::OnceLock::new();
		BUNDLE
			.get_or_init(|| {
				let exe = std::env::current_exe().ok()?.canonicalize().ok()?;
				bundle_for_executable(&exe).map(Path::to_owned)
			})
			.as_deref()
	}
	#[cfg(not(target_os = "macos"))]
	None
}

fn inside_bundle(path: &Path) -> bool {
	app_bundle().is_some_and(|app| path.starts_with(app))
}

fn installed_folder(root: &Path) -> PathBuf {
	[
		"Conquests/Scenarios",
		"Conquests/Conquests",
		"civ3PTW/Scenarios",
		"Scenarios",
	]
	.into_iter()
	.map(|dir| root.join(dir))
	.find(|dir| dir.is_dir())
	.unwrap_or_else(|| root.to_owned())
}

fn confirmed_save_path(selected: &Path) -> Option<PathBuf> {
	if selected.extension().is_some() {
		return Some(selected.to_owned());
	}
	// Some system dialogs omit the extension. Their overwrite confirmation
	// only covers the exact name the user selected.
	let path = selected.with_extension("biq");
	matches!(path.try_exists(), Ok(false)).then_some(path)
}

async fn save_destination(mut dialog: rfd::AsyncFileDialog) -> Option<PathBuf> {
	loop {
		let file = dialog.clone().save_file().await?;
		if let Some(path) = confirmed_save_path(file.path()) {
			return Some(path);
		}
		let path = file.path().with_extension("biq");
		dialog = dialog
			.set_title("Confirm the .biq file name")
			.set_directory(path.parent()?)
			.set_file_name(path.file_name()?.to_string_lossy());
	}
}

fn title(p: &Path) -> String {
	p.file_stem()
		.unwrap_or_default()
		.to_string_lossy()
		.into_owned()
}
impl Editor {
	fn new(
		root: PathBuf,
		path: Option<PathBuf>,
		window: &mut Window,
		cx: &mut Context<Self>,
	) -> Self {
		let focus = cx.focus_handle();
		window.focus(&focus, cx);
		cx.observe_window_activation(window, |v, w, cx| {
			if w.is_window_active() {
				return;
			}
			if v.inputs.menu.take().is_some() {
				cx.notify();
			} else if matches!(v.popup, Some(Popup::Menu(..))) {
				v.act(Action::Dismiss, cx);
			} else if v.popup == Some(Popup::Book) && v.book.as_ref().unwrap().combo().is_some() {
				v.act(Action::Book(Command::Back), cx);
			}
		})
		.detach();
		let editor = cx.weak_entity();
		window.on_window_should_close(cx, move |_, cx| {
			editor
				.update(cx, |v, cx| {
					v.request_close(Intent::Quit, cx);
					false
				})
				.unwrap_or(true)
		});
		let mut this = Self {
			#[cfg(target_os = "macos")]
			native_menu: menu::macos::MenuBar::install(window, cx),
			home_focus: None,
			clipboard: None,
			guide: None,
			assets: None,
			finder: None,
			tools: Tools::default(),
			import: None,
			book: None,
			pending: None,
			inputs: Default::default(),
			form: None,
			window_title: String::new(),
			root,
			view: None,
			camera: Camera::default(),
			focus,
			mini: Default::default(),
			selected: None,
			hover: None,
			drag: None,
			options: Default::default(),
			layers_expanded: None,
			menu_scroll: Default::default(),
			submenu_close: None,
			inspector_scroll: Default::default(),
			file_dialog: rfd::AsyncFileDialog::new().set_parent(window),
			preferences: preferences::Preferences::load(),
			confirm_choice: 0,
			popup: None,
			error: String::new(),
			error_scroll: Default::default(),
		};
		if path.is_some() {
			this.open(path);
		}
		this
	}
	fn show_error(&mut self, error: String) {
		self.error = error;
		self.error_scroll = Default::default();
		self.popup = Some(Popup::Error);
	}
	fn open(&mut self, path: Option<PathBuf>) {
		self.drag = None;
		self.hover = None;
		let root = &self.root;
		let compressed = self.preferences.options.compress_new;
		let result = std::panic::catch_unwind(|| match &path {
			Some(p) => ScenarioView::load(root, p),
			None => ScenarioView::fresh(root, compressed),
		});
		match result {
			Ok(Ok(view)) => {
				if let Some(source) = path {
					self.preferences
						.remember(source.canonicalize().unwrap_or(source));
				}
				self.popup = None;
				self.selected = None;
				if roster::needs_expansion(view.document.data()) {
					self.popup = Some(Popup::Change(Change::ExpandRoster));
					self.confirm_choice = 1;
				}
				self.home_focus = None;
				self.view = Some(view);
				self.tools = Tools::default();
				let view = self.view.as_ref().unwrap();
				let Some(world) = &view.world else { return };
				let target = world
					.cells
					.iter()
					.position(|c| world.city(c).is_some_and(|v| v.capital))
					.or_else(|| {
						world.cells.iter().position(|c| {
							c.city.is_some() || c.start.is_some() || !c.units.is_empty()
						})
					})
					.unwrap_or(world.cells.len() / 2 + world.width as usize / 4);
				self.camera = Camera {
					zoom: 1.,
					..self.camera
				};
				(self.camera.x, self.camera.y) = world.center(target);
				self.inspector_scroll = Default::default();
				self.selected = Some(target);
			}
			Ok(Err(e)) => self.show_error(format!("{e:#}")),
			Err(_) => {
				self.show_error("The game could not read this scenario or its assets.".into())
			}
		}
	}
	fn fit_map(&mut self) {
		if let Some(m) = self.view.as_ref().and_then(|v| v.world.as_ref()) {
			let c = &mut self.camera;
			c.x = m.width as f32 * 32. + 32.;
			c.y = m.height as f32 * 16. + 16.;
			c.zoom = c.fit_zoom(m);
		}
	}
	fn next_zoom(&self, plus: bool) -> Option<f32> {
		let m = self.view.as_ref()?.world.as_ref()?;
		let z = self.camera.zoom;
		if plus {
			ZOOMS.into_iter().find(|v| *v > z)
		} else {
			let minimum = self.camera.fit_zoom(m).min(0.125);
			ZOOMS
				.into_iter()
				.rev()
				.find(|v| *v < z)
				.map(|v| v.max(minimum))
				.filter(|&v| v < z)
		}
	}
	fn zoom(&mut self, plus: bool, pos: Option<(f32, f32)>) {
		if let Some(new) = self.next_zoom(plus) {
			self.set_zoom(new, pos);
		}
	}
	fn set_zoom(&mut self, new: f32, pos: Option<(f32, f32)>) {
		let selected = self.view.as_ref().and_then(|v| {
			let world = v.world.as_ref()?;
			self.camera.visible(world.center(self.selected?))
		});
		let (x, y) = pos
			.or(selected)
			.unwrap_or((self.camera.width / 2., self.camera.height / 2.));
		self.camera.zoom_at(new, x, y);
		self.hover = None;
	}
	fn selected_city(&self) -> Option<CityId> {
		let world = self.view.as_ref()?.world.as_ref()?;
		world.cells.get(self.selected?)?.city
	}
	fn dirty(&self) -> bool {
		self.view.as_ref().is_some_and(|v| v.document.dirty())
	}
	fn enabled(&self, action: Action) -> bool {
		match action {
			Action::Tool(ToolCommand::Paste) => self.clipboard.is_some() && self.selected.is_some(),
			Action::Tool(
				ToolCommand::CopyStack | ToolCommand::CutStack | ToolCommand::ChooseUnit,
			) => self.selected.is_some_and(|i| {
				self.view
					.as_ref()
					.and_then(|v| v.world.as_ref())
					.is_some_and(|m| m.cells[i].units.len() > 1)
			}),
			Action::Tool(ToolCommand::Clear | ToolCommand::Cut | ToolCommand::Copy) => {
				self.selected.is_some() || !self.tools.region.is_empty()
			}
			Action::EditSelection | Action::Locate | Action::Tool(ToolCommand::Tile) => {
				self.selected.is_some()
			}
			Action::Prev | Action::Next => self
				.view
				.as_ref()
				.and_then(|v| v.world.as_ref())
				.is_some_and(|m| {
					!m.cities.is_empty() || m.units > 0 || !m.territory.starts.is_empty()
				}),
			Action::ZoomIn | Action::ZoomOut => {
				self.next_zoom(matches!(action, Action::ZoomIn)).is_some()
			}
			Action::OpenSubmenu(Submenu::Recent) => !self.preferences.recent.is_empty(),
			Action::OpenSubmenu(Submenu::Layers) => true,
			Action::Tool(_)
			| Action::Find
			| Action::Fit
			| Action::Zoom(_)
			| Action::OpenSubmenu(_)
			| Action::Colors(_)
			| Action::OwnerFilter
			| Action::Overview(_) => self.view.as_ref().is_some_and(|v| v.world.is_some()),
			Action::Save => {
				self.dirty() || self.view.as_ref().is_some_and(|v| v.document.untitled())
			}
			Action::Settings(Topic::Map(task)) => self
				.view
				.as_ref()
				.is_some_and(|v| task.creates() || v.world.is_some()),
			Action::Change(Change::RemoveMap) => {
				self.view.as_ref().is_some_and(|v| v.world.is_some())
			}
			Action::Change(Change::ClearRules) => self
				.view
				.as_ref()
				.is_some_and(|v| !transfer::inherited(v.document.data())),
			Action::Change(Change::ResetPlayers) => self
				.view
				.as_ref()
				.is_some_and(|v| v.document.data().has(b"LEAD")),
			Action::Settings(_)
			| Action::CheckAssets
			| Action::Close
			| Action::Compress
			| Action::Change(_)
			| Action::Import => self.view.is_some(),
			Action::Revert => self.view.as_ref().is_some_and(|v| !v.document.untitled()),
			Action::SaveAs => self.view.is_some(),
			Action::Undo => self.view.as_ref().is_some_and(|v| v.document.can_undo()),
			Action::Redo => self.view.as_ref().is_some_and(|v| v.document.can_redo()),
			Action::Properties => self.selected_city().is_some(),
			_ => true,
		}
	}
	fn request_close(&mut self, intent: Intent, cx: &mut Context<Self>) {
		if self.popup == Some(Popup::Help) {
			self.hide_help();
			cx.notify();
		}
		self.inputs.menu = None;
		let draft = match self.popup {
			Some(Popup::Picking | Popup::Confirm | Popup::Unapplied(_)) => return,
			Some(Popup::Book) if self.book.as_ref().unwrap().edited(&self.inputs) => {
				Some(Draft::Settings(self.confirm_choice))
			}
			Some(Popup::Properties(id))
				if self.form.as_ref().unwrap().edited(
					id,
					&self.inputs,
					self.view.as_ref().unwrap(),
				) =>
			{
				Some(Draft::City(id))
			}
			_ => None,
		};
		if let Some(draft) = draft {
			self.confirm_choice = 0;
			self.pending = Some(intent);
			self.popup = Some(Popup::Unapplied(draft));
			cx.notify();
		} else {
			self.act(Action::Dismiss, cx);
			self.request(intent, cx);
		}
	}
	fn request(&mut self, intent: Intent, cx: &mut Context<Self>) {
		if !matches!(intent, Intent::CloseDialog) && self.dirty() {
			self.confirm_choice = 0;
			self.pending = Some(intent);
			self.popup = Some(Popup::Confirm);
			cx.notify();
		} else {
			self.proceed(intent, cx);
		}
	}
	fn proceed(&mut self, intent: Intent, cx: &mut Context<Self>) {
		match intent {
			Intent::Open(path) => self.open(Some(path)),
			Intent::CloseDialog => {}
			Intent::New => self.open(None),
			Intent::Close => {
				self.home_focus = None;
				self.view = None;
				self.tools = Tools::default();
				self.selected = None;
				self.hover = None;
				self.drag = None;
				self.popup = None;
			}
			Intent::Quit => cx.quit(),
		}
	}
	fn save_to(&mut self, path: PathBuf, cx: &mut Context<Self>) {
		self.popup = None;
		let pending = self.pending.take();
		let Some(view) = &mut self.view else { return };
		match view.save(&self.root, &path) {
			Ok(()) => {
				self.preferences.remember(view.document.path().to_owned());
				if let Some(intent) = pending {
					self.proceed(intent, cx);
				}
			}
			Err(e) => self.show_error(format!("Could not save {}.\n{e:#}", path.display())),
		}
	}
	fn needs_destination(&self) -> bool {
		let doc = &self.view.as_ref().unwrap().document;
		doc.untitled() || doc.format_changed() || inside_bundle(doc.path())
	}
	fn file_command(&mut self, action: Action, cx: &mut Context<Self>) {
		let mut dialog = self.file_dialog.clone();
		let saving = matches!(action, Action::Save | Action::SaveAs);
		if saving {
			let doc = &self.view.as_ref().unwrap().document;
			let path = doc.path();
			if matches!(action, Action::Save) && !self.needs_destination() {
				self.save_to(path.to_owned(), cx);
				return;
			}
			let folder = if !path.is_absolute() || inside_bundle(path) {
				dirs::document_dir()
					.filter(|dir| dir.is_dir())
					.or_else(dirs::home_dir)
			} else {
				path.parent().map(Path::to_owned)
			};
			if let Some(folder) = folder {
				dialog = dialog.set_directory(folder);
			}
			dialog = dialog
				.set_title("Save scenario as")
				.set_file_name(doc.save_name())
				.add_filter("Conquests scenarios", &["biq", "BIQ"]);
		} else {
			let title = match action {
				Action::Import => "Import from scenario",
				Action::Installed => {
					dialog = dialog.set_directory(installed_folder(&self.root));
					"Open installed scenario"
				}
				_ => "Open scenario",
			};
			dialog = dialog
				.set_title(title)
				.add_filter(
					"Civilization III scenarios",
					&["biq", "bix", "bic", "BIQ", "BIX", "BIC"],
				)
				.add_filter("All files", &["*"]);
		}
		self.popup = Some(Popup::Picking);
		cx.spawn(async move |this, cx| {
			let path = if saving {
				save_destination(dialog).await
			} else {
				dialog.pick_file().await.map(|file| file.path().to_owned())
			};
			let _ = this.update(cx, |v, cx| {
				v.popup = None;
				match path {
					None => v.pending = None,
					Some(path) if saving => v.save_to(path, cx),
					Some(path) if matches!(action, Action::Import) => v.import_file(&path),
					Some(path) => v.request(Intent::Open(path), cx),
				}
				cx.notify();
			});
		})
		.detach();
	}
	fn act(&mut self, action: Action, cx: &mut Context<Self>) {
		if !self.enabled(action) {
			return;
		}
		self.submenu_close = None;
		self.inputs.menu = None;
		let popup = self.popup.take();
		if matches!(action, Action::Help | Action::About) {
			self.show_help(popup, matches!(action, Action::About));
			cx.notify();
			return;
		}
		if popup == Some(Popup::Help) {
			self.hide_help();
			cx.notify();
			return;
		}
		if let Some(Popup::Unapplied(draft)) = popup {
			let (dialog, apply) = match draft {
				Draft::Settings(choice) => {
					self.confirm_choice = choice;
					(Popup::Book, Action::Book(Command::Ok))
				}
				Draft::City(id) => (Popup::Properties(id), Action::AcceptCity),
			};
			self.popup = Some(dialog);
			let intent = self.pending.take().unwrap();
			match action {
				Action::ApplyEdits => self.act(apply, cx),
				Action::DiscardEdits => self.act(Action::Dismiss, cx),
				_ => {
					cx.notify();
					return;
				}
			}
			if self.popup.is_none() {
				self.request(intent, cx);
			}
			return;
		}
		match action {
			Action::ApplyEdits | Action::DiscardEdits => unreachable!(),
			Action::Find => self.find_on_map(None),
			Action::GoToResult => self.go_to_result(cx),
			Action::CheckAssets => self.check_assets(),
			Action::ShowAsset(i) => self.show_asset(i),
			Action::Tool(cmd) => self.tool_command(cmd, cx),
			Action::Dismiss => {
				self.tools.pending = None;
				self.assets = None;
				self.finder = None;
				if popup.is_none() {
					self.tools.cancel();
					self.drag = None;
				}
				self.pending = None;
				self.book = None;
				self.import = None;
				self.form = None;
			}
			Action::Open | Action::Installed | Action::Import | Action::Save | Action::SaveAs => {
				self.file_command(action, cx)
			}
			Action::SelectImport(_)
			| Action::MatchPositions
			| Action::ImportAll(_)
			| Action::ConfirmImport(_)
			| Action::BackToImport
			| Action::ApplyImport => self.import_command(action),
			Action::Change(c) => self.change_dialog(c),
			Action::ApplyChange(c) => self.apply_change(c),
			Action::Settings(topic) => self.edit_settings(topic),
			Action::Book(cmd) => self.book_command(cmd),
			Action::New => self.request(Intent::New, cx),
			Action::Close => self.request(Intent::Close, cx),
			Action::Revert => {
				self.confirm_choice = 1;
				self.popup = Some(Popup::Revert);
			}
			Action::ConfirmRevert => {
				self.open(Some(self.view.as_ref().unwrap().document.path().to_owned()))
			}
			Action::Compress => {
				let doc = &mut self.view.as_mut().unwrap().document;
				let mut draft = doc.data().clone();
				draft.compressed = !draft.compressed;
				doc.commit(draft);
			}
			Action::Discard => {
				if let Some(intent) = self.pending.take() {
					self.proceed(intent, cx)
				}
			}
			Action::Undo | Action::Redo => {
				let view = self.view.as_mut().unwrap();
				let before = view.document.data().clone();
				let dimensions = |v: &ScenarioView| v.world.as_ref().map(|m| (m.width, m.height));
				let size = dimensions(view);
				if let Err(error) = view.history(&self.root, matches!(action, Action::Redo)) {
					self.show_error(format!("{error:#}"));
				} else {
					self.tools.reconcile(&before, &view.catalog());
					let resized = size != dimensions(view);
					self.changed_world(resized);
				}
			}
			Action::EditSelection => self.tool_command(
				self.selected_object()
					.map_or(ToolCommand::Tile, ToolCommand::Edit),
				cx,
			),
			Action::Properties => {
				let id = self.selected_city().unwrap();
				let value = self.view.as_ref().unwrap().document.data().city(id);
				self.inputs = Inputs::new_city(&value);
				self.form = Some(CityForm::new(value));
				self.popup = Some(Popup::Properties(id));
			}
			Action::CityStep(field, amount) => {
				self.popup = popup;
				self.city_step(field, amount);
			}
			Action::AcceptCity => {
				if let Some(Popup::Properties(id)) = popup {
					let view = self.view.as_mut().unwrap();
					match self.form.as_ref().unwrap().changes(id, &self.inputs, view) {
						Ok(changes) => {
							view.document.edit_cities(changes);
							view.refresh_cities();
							self.form = None;
						}
						Err(_) => self.popup = popup,
					}
				}
			}
			Action::Help | Action::About => unreachable!(),
			Action::OpenSubmenu(sub) => self.open_menu(Menu::Submenu(sub), cx),
			Action::OpenRecent(i) => {
				self.request(Intent::Open(self.preferences.recent[i].clone()), cx);
			}
			Action::ClearRecent => {
				let recent = std::mem::take(&mut self.preferences.recent);
				if let Err(error) = self.preferences.save() {
					self.preferences.recent = recent;
					self.show_error(format!("Could not clear the recent list. {error}"));
				} else if self.view.is_none() {
					self.home_focus = None;
				}
			}
			Action::Quit => self.request(Intent::Quit, cx),
			Action::Sidebar
			| Action::Toolbar
			| Action::Status
			| Action::Minimap
			| Action::Toggle(_)
			| Action::Overview(_)
			| Action::Options
			| Action::Option(_) => self.view_command(action),
			Action::Layers => {
				self.layers_expanded = Some(!self.show_layers());
				self.reveal_inspector();
			}
			Action::Colors(colors) => self.camera.colors = colors,
			Action::OwnerFilter => {
				let current = match self.view.as_ref().unwrap().overview {
					Overview::Owner(o) => o,
					_ => self.tools.owner,
				};
				self.edit_settings(Topic::Map(Task::Overview(current)));
			}
			Action::ZoomIn => self.zoom(true, None),
			Action::ZoomOut => self.zoom(false, None),
			Action::Zoom(percent) => self.set_zoom(percent as f32 / 100., None),
			Action::Fit => self.fit_map(),
			Action::Prev | Action::Next | Action::Locate => {
				if let Some(m) = self.view.as_ref().and_then(|v| v.world.as_ref()) {
					let n = m.cells.len();
					let curr = self.selected.unwrap_or_default();
					let next = match action {
						Action::Locate => self.selected,
						_ => (1..=n)
							.map(|d| {
								if matches!(action, Action::Prev) {
									(curr + n - d) % n
								} else {
									(curr + d) % n
								}
							})
							.find(|&i| {
								if !m.cities.is_empty() {
									m.cells[i].city.is_some()
								} else {
									m.cells[i].start.is_some() || !m.cells[i].units.is_empty()
								}
							}),
					};
					if let Some(i) = next {
						if !matches!(action, Action::Locate) {
							self.inspector_scroll = Default::default();
							self.selected = next;
							self.tools.selection = Selection::Automatic;
							self.tools.message.clear();
							self.tools.pane = Pane::Map;
							self.tools.deselect();
						}
						(self.camera.x, self.camera.y) = m.center(i);
					}
				}
			}
		}
		cx.notify();
	}
	fn show_menu(&mut self, menu: Menu, item: Option<usize>, cx: &mut Context<Self>) {
		self.submenu_close = None;
		let popup = Some(Popup::Menu(menu, item));
		if self.popup != popup {
			if !matches!(menu, Menu::Submenu(_))
				&& !matches!(self.popup, Some(Popup::Menu(old, _)) if old.parent_menu() == menu)
			{
				self.menu_scroll = Default::default();
			}
			self.popup = popup;
			self.hover = None;
			self.drag = None;
			cx.notify();
		}
	}

	fn choice_key(
		&mut self,
		key: &str,
		shift: bool,
		choices: &[(&str, Action)],
		cx: &mut Context<Self>,
	) {
		match key {
			"enter" | "space" => self.act(choices[self.confirm_choice].1, cx),
			"tab" | "left" | "right" => {
				let n = choices.len();
				let back = key == "left" || key == "tab" && shift;
				self.confirm_choice = (self.confirm_choice + if back { n - 1 } else { 1 }) % n;
				cx.notify();
			}
			_ => {}
		}
	}
	fn close_current(&mut self, cx: &mut Context<Self>) {
		if let Some(dialog) = self.popup
			&& !matches!(dialog, Popup::Menu(..))
		{
			match dialog {
				Popup::Book if self.book.as_ref().unwrap().nested() => {
					self.act(Action::Book(Command::Back), cx)
				}
				Popup::Book | Popup::Properties(_) => self.request_close(Intent::CloseDialog, cx),
				Popup::Import => self.act(self.import.as_ref().unwrap().close_action(), cx),
				_ => self.act(Action::Dismiss, cx),
			}
		} else {
			self.act(Action::Close, cx);
		}
	}
	fn key(&mut self, event: &KeyDownEvent, window: &mut Window, cx: &mut Context<Self>) {
		let key = event.keystroke.key.as_str();
		let mods = event.keystroke.modifiers;
		if self.popup == Some(Popup::Picking) || event.prefer_character_input {
			return;
		}
		// macOS can pass the menu focus shortcut through when it is disabled in System Settings.
		if cfg!(target_os = "macos") && mods.control && key == "f2" {
			return;
		}
		if key == "f1" && !mods.modified() {
			self.act(
				if self.popup == Some(Popup::Help) {
					Action::Dismiss
				} else {
					Action::Help
				},
				cx,
			);
			return;
		}
		let ctrl = mods.secondary(cx);
		if mods.alt && ctrl || mods.platform && !ctrl {
			return;
		}
		if ctrl && !mods.alt && !mods.shift && key == "q" {
			self.request_close(Intent::Quit, cx);
			return;
		}
		if ctrl && !mods.alt && !mods.shift && key == "w" {
			self.close_current(cx);
			return;
		}
		if self.inputs.menu.is_some() {
			self.text_menu_key(event, window, cx);
			return;
		}
		if self.type_filter(event, window, cx) {
			return;
		}
		if (key == "menu" || key == "f10" && mods.shift)
			&& matches!(
				self.popup,
				Some(
					Popup::Book | Popup::Properties(_) | Popup::Help | Popup::Assets | Popup::Find
				)
			)
			&& self.show_text_menu(None, cx)
		{
			return;
		}
		if self.popup == Some(Popup::Find) {
			self.find_key(event, window, cx);
			return;
		}
		if self.popup == Some(Popup::Assets) {
			self.assets_key(event, window, cx);
			return;
		}
		if self.popup == Some(Popup::Help) {
			self.help_key(event, window, cx);
			return;
		}
		if self.popup == Some(Popup::Book) {
			self.book_key(event, window, cx);
			return;
		}
		if self.popup == Some(Popup::Import) {
			self.import_key(event, cx);
			return;
		}
		if let Some(Popup::Properties(id)) = self.popup {
			self.city_key(id, event, window, cx);
			return;
		}
		if self.popup.is_none()
			&& !mods.control
			&& !mods.platform
			&& !mods.alt
			&& self.pane_key(key, mods.shift, cx)
		{
			return;
		}
		if key == "escape" {
			if let Some(Popup::Menu(Menu::Submenu(sub), _)) = self.popup {
				self.show_menu(sub.parent(), Some(sub.row()), cx);
			} else {
				self.act(Action::Dismiss, cx);
			}
			return;
		}
		if self.popup == Some(Popup::Options) {
			self.options_key(key, mods.shift, ctrl, cx);
			return;
		}
		if let Some(popup) = self.popup
			&& !matches!(popup, Popup::Menu(..))
		{
			if popup == Popup::Error {
				match key {
					"enter" | "space" => self.act(Action::Dismiss, cx),
					"c" if ctrl => {
						cx.write_to_clipboard(gpui::ClipboardItem::new_string(self.error.clone()))
					}
					"up" | "down" | "home" | "end" | "pageup" | "pagedown" => {
						scroll_text(&self.error_scroll, key);
						cx.notify();
					}
					_ => {}
				}
			} else {
				self.choice_key(key, mods.shift, &self.responses(popup), cx);
			}
			return;
		}
		if ctrl {
			if mods.shift && !matches!(key, "c" | "x" | "g" | "m" | "s" | "z" | "+" | "=") {
				return;
			}
			let action = match key {
				"up" | "down" if self.popup.is_none() => {
					self.inspect_object(if key == "up" { -1 } else { 1 });
					cx.notify();
					return;
				}
				"b" => Action::Sidebar,
				"l" => Action::Tool(ToolCommand::ChooseUnit),
				"a" => Action::Tool(ToolCommand::SelectAll),
				"c" if mods.shift => Action::Tool(ToolCommand::CopyStack),
				"x" if mods.shift => Action::Tool(ToolCommand::CutStack),
				"c" => Action::Tool(ToolCommand::Copy),
				"x" => Action::Tool(ToolCommand::Cut),
				"v" => Action::Tool(ToolCommand::Paste),
				"+" | "=" => Action::ZoomIn,
				"-" => Action::ZoomOut,
				"0" => Action::Fit,
				"1" => Action::Zoom(100),
				"g" if mods.shift => Action::Toggle(COORDINATES),
				"m" if mods.shift => Action::Toggle(CLEAN),
				"f" => Action::Find,
				"," => Action::Options,
				"g" => Action::Toggle(GRID),
				"o" => Action::Open,
				"i" => Action::Import,
				"n" => Action::New,
				"r" => Action::Settings(Topic::Rule(b"RULE")),
				"s" if mods.shift => Action::SaveAs,
				"s" => Action::Save,
				"z" if mods.shift => Action::Redo,
				"z" => Action::Undo,
				"y" => Action::Redo,
				_ => return,
			};
			self.act(action, cx);
			return;
		}
		if !mods.alt && (key == "menu" || key == "f10" && mods.shift) {
			if self.tools.pane == Pane::Mini {
				self.show_menu(Menu::Mini(self.mini.get().origin), Some(0), cx);
			} else if let Some(tile) = self.selected.or_else(|| self.tools.region.first().copied())
			{
				self.show_tile_menu(tile, self.tools.selection, None, cx);
			}
			return;
		}
		if !cfg!(target_os = "macos") && key == "f10" && !mods.alt {
			self.toggle_menu_bar(cx);
			return;
		}
		if mods.alt {
			if let Mode::Paint(mut brush) = self.tools.mode
				&& brush.kind == Kind::Overlay(Overlay::River)
				&& self.popup.is_none()
				&& let Some(tile) = self.selected
				&& let Some(side) = ["up", "right", "down", "left"]
					.iter()
					.position(|&s| s == key)
			{
				if mods.shift {
					brush.reverse();
				}
				let mut stroke = paint::Stroke::new(brush);
				stroke.point = Some(paint::Hit {
					tile,
					side: side as i32 * 2,
				});
				self.paint_stroke(stroke);
				cx.notify();
				return;
			}
			if mods.shift {
				return;
			}
			if key == "enter" {
				self.act(Action::Settings(Topic::Scenario), cx);
				return;
			}
			if !cfg!(target_os = "macos")
				&& let Some(i) = MENUS
					.iter()
					.position(|(name, _)| name[..1].eq_ignore_ascii_case(key))
			{
				self.open_menu(Menu::Bar(i), cx);
			}
			return;
		}
		if let Some(Popup::Menu(menu, item)) = self.popup {
			self.menu_key(key, menu, item, cx);
			return;
		}
		if key == "enter"
			&& mods.shift
			&& let Mode::Paint(mut brush) = self.tools.mode
		{
			brush.reverse();
			self.paint_selection(brush);
			self.hover = None;
			cx.notify();
			return;
		}
		if mods.shift
			&& !matches!(
				key,
				"left" | "right" | "up" | "down" | "+" | "=" | "~" | "`"
			) {
			return;
		}
		match key {
			"left" | "right" | "up" | "down" => {
				let (dx, dy) = match key {
					"left" => (-2, 0),
					"right" => (2, 0),
					"up" => (0, -1),
					_ => (0, 1),
				};
				let anchor = self.tools.anchor.or(self.selected);
				self.navigate(dx, dy);
				if mods.shift
					&& let Some(a) = anchor
					&& let Some(b) = self.selected
				{
					self.select_region(a, b);
				} else {
					self.tools.deselect();
				}
			}
			"~" => self.act(Action::Colors(self.camera.colors.next()), cx),
			"`" if mods.shift => self.act(Action::Colors(self.camera.colors.next()), cx),
			"f8" => self.act(Action::CheckAssets, cx),
			"t" => self.act(Action::Tool(ToolCommand::Paint(Kind::Terrain(2))), cx),
			"r" => self.act(Action::Tool(ToolCommand::Paint(Kind::Resource(0))), cx),
			"o" => self.act(
				Action::Tool(ToolCommand::Paint(Kind::Overlay(Overlay::River))),
				cx,
			),
			"f" => self.act(Action::Tool(ToolCommand::Paint(Kind::Fog)), cx),
			"w" => self.act(Action::Tool(ToolCommand::Paint(Kind::Ownership)), cx),
			"1" | "2" | "3" | "4" => {
				// Resizing the brush should update its footprint under a stationary pointer.
				self.act(
					Action::Tool(ToolCommand::Diameter(2 * key.parse::<i32>().unwrap() - 1)),
					cx,
				);
				return;
			}
			"p" => self.act(Action::Tool(ToolCommand::Tile), cx),
			"c" => self.act(Action::Tool(ToolCommand::Place(tools::CITY, false)), cx),
			"u" => self.act(Action::Tool(ToolCommand::Place(tools::UNIT, false)), cx),
			"s" => self.act(
				Action::Tool(ToolCommand::Place(Placement::Start, false)),
				cx,
			),
			"space" => self.act(Action::Tool(ToolCommand::Active), cx),
			"v" => self.act(Action::Tool(ToolCommand::Select), cx),
			"delete" => {
				let command = if self.tools.region.is_empty()
					&& let Some(o) = self.selected_object()
				{
					ToolCommand::Delete(Target::One(o))
				} else {
					ToolCommand::Clear
				};
				self.act(Action::Tool(command), cx);
			}
			"enter" if self.tools.can_fill() => self.act(Action::Tool(ToolCommand::Fill), cx),
			"enter" => {
				if let Some(i) = self.selected {
					self.activate_tile(i, self.tools.selection, true, cx);
				}
			}
			"+" | "=" => self.act(Action::ZoomIn, cx),
			"-" => self.act(Action::ZoomOut, cx),
			"0" => self.act(Action::Fit, cx),
			"g" => self.act(Action::Toggle(GRID), cx),
			"y" => self.act(Action::Toggle(YIELDS), cx),
			"m" => self.act(Action::Minimap, cx),
			"pageup" => self.act(Action::Prev, cx),
			"pagedown" => self.act(Action::Next, cx),
			"f2" => self.act(Action::EditSelection, cx),
			"f12" => self.act(Action::Settings(Topic::Map(Task::Crop)), cx),
			_ => return,
		}
		self.hover = None;
		cx.notify();
	}
}
fn main() -> anyhow::Result<()> {
	let path = std::env::args_os().nth(1).map(PathBuf::from);
	let root = std::env::var_os("CIV3_DIR")
		.map(PathBuf::from)
		.or_else(|| app_bundle().map(|app| app.join("Contents/Resources/game")))
		.unwrap_or_else(|| Path::new(env!("CARGO_MANIFEST_DIR")).join("../../game_gog"))
		.canonicalize()?;
	anyhow::ensure!(
		root.join("Conquests").is_dir(),
		"Set CIV3_DIR to the Civilization III Complete installation folder"
	);
	#[cfg(target_os = "macos")]
	menu::macos::set_application_name();
	gpui_platform::application().run(move |cx: &mut App| {
		watch_accent(cx);
		let mut sz = size(px(1480.), px(946.));
		if let Some(d) = cx.primary_display() {
			let area = d.visible_bounds().size;
			sz.width = sz.width.min(area.width * 0.94);
			sz.height = sz.height.min(area.height * 0.92);
		}
		let bounds = Bounds::centered(None, sz, cx);
		cx.on_window_closed(|cx, _| cx.quit()).detach();
		let task = cx.open_window(
			WindowOptions {
				window_bounds: Some(WindowBounds::Windowed(bounds)),
				window_min_size: Some(size(px(860.), px(600.))),
				..Default::default()
			},
			move |window, cx| cx.new(|cx| Editor::new(root, path, window, cx)),
		);
		cx.spawn(async move |cx| {
			if let Err(err) = task.await {
				eprintln!("Opening scenario editor failed: {err:#}");
				cx.update(|app| app.quit());
			}
		})
		.detach();
		cx.activate(true);
	});
	Ok(())
}
#[cfg(test)]
mod tests;
