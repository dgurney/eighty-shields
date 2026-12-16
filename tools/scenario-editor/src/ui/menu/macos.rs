use super::*;
use crate::input::Edit;
use gpui::{KeyBinding, Menu as AppMenu, MenuItem, OsAction};
use objc2::{MainThreadMarker, rc::Retained};
use objc2_app_kit::{NSApplication, NSMenu, NSMenuItem};
use objc2_foundation::{NSProcessInfo, NSString};

const APP_NAME: &str = "Scenario Editor";

pub(crate) fn set_application_name() {
	// The editor can run directly from Cargo without an application bundle.
	NSProcessInfo::processInfo().setProcessName(&NSString::from_str(APP_NAME));
}

#[derive(Clone, Copy, PartialEq, gpui::Action)]
#[action(no_json)]
pub(crate) struct MenuCommand(usize);

gpui::actions!(
	scenario_editor,
	[Hide, HideOthers, ShowAll, Minimize, ZoomWindow]
);

#[derive(Clone, Copy, PartialEq, Eq, Hash)]
enum Parent {
	Application,
	Bar(&'static str),
	Submenu(usize),
}

#[derive(Default)]
struct Builder {
	items: Vec<(Parent, String, Action)>,
	bindings: Vec<(String, MenuCommand)>,
}

fn system_edit(action: Action) -> Option<OsAction> {
	match text_edit(action)? {
		Edit::Cut => Some(OsAction::Cut),
		Edit::Copy => Some(OsAction::Copy),
		Edit::Paste => Some(OsAction::Paste),
		Edit::SelectAll => Some(OsAction::SelectAll),
		_ => None,
	}
}

fn text_edit(action: Action) -> Option<Edit> {
	match action {
		Action::Undo => Some(Edit::Undo),
		Action::Redo => Some(Edit::Redo),
		Action::Tool(ToolCommand::Cut) => Some(Edit::Cut),
		Action::Tool(ToolCommand::Copy) => Some(Edit::Copy),
		Action::Tool(ToolCommand::Paste) => Some(Edit::Paste),
		Action::Tool(ToolCommand::SelectAll) => Some(Edit::SelectAll),
		_ => None,
	}
}

impl Builder {
	fn item(&mut self, parent: Parent, title: &str, key: &str, action: Action) -> MenuItem {
		let cmd = MenuCommand(self.items.len());
		self.items.push((parent, title.into(), action));
		if let Action::OpenSubmenu(sub) = action {
			return MenuItem::submenu(self.menu(Parent::Submenu(cmd.0), title, Menu::Submenu(sub)));
		}
		// Plain letters, digits, and navigation keys belong to the map, never to text inputs.
		let shortcut = match action {
			Action::ZoomIn => Some("cmd-=".into()),
			Action::ZoomOut => Some("cmd--".into()),
			Action::Fit if matches!(parent, Parent::Bar(_)) => Some("cmd-0".into()),
			Action::Redo => Some("cmd-shift-z".into()),
			_ if matches!(key, "F1" | "F2" | "F8" | "F12") => Some(key.to_lowercase()),
			_ if key.starts_with("Ctrl+") => Some(
				key.to_lowercase()
					.replace("ctrl+", "cmd-")
					.replace("shift+", "shift-"),
			),
			_ => None,
		};
		if let Some(key) = shortcut {
			self.bindings.push((key, cmd));
		}
		match system_edit(action) {
			Some(os) => MenuItem::os_action(title.to_owned(), cmd, os),
			None => MenuItem::action(title.to_owned(), cmd),
		}
	}

	fn menu(&mut self, parent: Parent, title: &str, menu: Menu) -> AppMenu {
		let mut items = Vec::new();
		if menu == Menu::Submenu(Submenu::Recent) {
			for i in 0..preferences::RECENT_LIMIT {
				items.push(self.item(
					parent,
					&format!("Recent {}", i + 1),
					"",
					Action::OpenRecent(i),
				));
			}
			items.push(MenuItem::separator());
			items.push(self.item(parent, "Clear recent list", "", Action::ClearRecent));
		} else {
			for &(label, key, action) in bar_items(menu) {
				if matches!(action, Action::About | Action::Options | Action::Quit) {
					continue;
				}
				if menu_separator(menu, action) {
					items.push(MenuItem::separator());
				}
				items.push(self.item(parent, label, key, action));
			}
		}
		AppMenu::new(title.to_owned()).items(items)
	}

	fn menus(&mut self) -> Vec<AppMenu> {
		let app = Parent::Application;
		let mut menus = vec![AppMenu::new(APP_NAME).items([
			self.item(app, "About Scenario Editor", "", Action::About),
			MenuItem::separator(),
			self.item(app, "Settings…", "Ctrl+,", Action::Options),
			MenuItem::separator(),
			MenuItem::submenu(AppMenu::new("Services")),
			MenuItem::separator(),
			MenuItem::action("Hide Scenario Editor", Hide),
			MenuItem::action("Hide Others", HideOthers),
			MenuItem::action("Show All", ShowAll),
			MenuItem::separator(),
			self.item(app, "Quit Scenario Editor", "Ctrl+Q", Action::Quit),
		])];
		for (i, &(title, _)) in MENUS.iter().enumerate() {
			if title == "Help" {
				menus.push(AppMenu::new("Window").items([
					MenuItem::action("Minimize", Minimize),
					MenuItem::action("Zoom", ZoomWindow),
				]));
			}
			menus.push(self.menu(Parent::Bar(title), title, Menu::Bar(i)));
		}
		menus
	}
}

struct Item {
	state: Cell<Option<(bool, bool)>>,
	native: Retained<NSMenuItem>,
	action: Action,
}

pub(crate) struct MenuBar {
	items: Vec<Item>,
	recent: std::cell::RefCell<Vec<PathBuf>>,
}

fn named(menu: &NSMenu, title: &str) -> Retained<NSMenuItem> {
	menu.itemWithTitle(&NSString::from_str(title))
		.unwrap_or_else(|| panic!("Missing menu item {title}"))
}

impl MenuBar {
	pub(crate) fn install(window: &Window, cx: &mut App) -> Self {
		let mut builder = Builder::default();
		let menus = builder.menus();
		let bindings = builder
			.bindings
			.into_iter()
			.map(|(key, cmd)| KeyBinding::load(&key, Box::new(cmd), None, false, None, cx).unwrap())
			.collect::<Vec<_>>();
		cx.bind_keys(bindings);
		cx.bind_keys([
			KeyBinding::new("cmd-h", Hide, None),
			KeyBinding::new("cmd-alt-h", HideOthers, None),
			KeyBinding::new("cmd-m", Minimize, None),
		]);
		cx.on_action(|_: &Hide, cx| cx.hide());
		cx.on_action(|_: &HideOthers, cx| cx.hide_other_apps());
		cx.on_action(|_: &ShowAll, cx| cx.unhide_other_apps());
		// A minimized editor has no main window for GPUI to dispatch to.
		let handle = window.window_handle().downcast::<Editor>().unwrap();
		cx.on_action(move |cmd: &MenuCommand, cx| {
			if cx.active_window().is_some() {
				cx.propagate();
				return;
			}
			let _ = handle.update(cx, |editor, window, cx| {
				window.activate_window();
				editor.native_command(cmd, window, cx);
			});
		});
		// GPUI retains action tags across set_menus calls. Keep one tree and update it in place.
		cx.set_menus(menus);
		let app = NSApplication::sharedApplication(MainThreadMarker::new().unwrap());
		let main = app.mainMenu().unwrap();
		let application = main.itemAtIndex(0).unwrap().submenu().unwrap();
		app.setServicesMenu(named(&application, "Services").submenu().as_deref());
		app.setHelpMenu(named(&main, "Help").submenu().as_deref());
		let mut items: Vec<Item> = Vec::new();
		for (parent, title, action) in builder.items {
			let menu = match parent {
				Parent::Application => application.clone(),
				Parent::Bar(title) => named(&main, title).submenu().unwrap(),
				Parent::Submenu(index) => items[index].native.submenu().unwrap(),
			};
			// GPUI validates by action type, while each command has its own availability.
			menu.setAutoenablesItems(false);
			items.push(Item {
				native: named(&menu, &title),
				state: Cell::new(None),
				action,
			});
		}
		Self {
			items,
			recent: Default::default(),
		}
	}

	pub(crate) fn update(&self, editor: &Editor) {
		let mut recent = self.recent.borrow_mut();
		let recent_changed = *recent != editor.preferences.recent;
		for Item {
			native,
			action,
			state,
		} in &self.items
		{
			let action = *action;
			let enabled = editor.native_enabled(action);
			let checked = editor.checked(action);
			let previous = state.replace(Some((enabled, checked)));
			if previous.is_none_or(|(was_enabled, _)| was_enabled != enabled) {
				native.setEnabled(enabled);
			}
			if previous.is_none_or(|(_, was_checked)| was_checked != checked) {
				native.setState(isize::from(checked));
			}
			let title = match action {
				Action::OpenRecent(i) if previous.is_none() || recent_changed => {
					let path = editor.preferences.recent.get(i);
					if native.isHidden() != path.is_none() {
						native.setHidden(path.is_none());
					}
					let Some(path) = path else { continue };
					format!(
						"{} — {}",
						path.file_name().unwrap_or_default().to_string_lossy(),
						path.parent().unwrap_or(Path::new("")).display()
					)
				}
				Action::Prev | Action::Next => editor.navigation_label(action).to_owned(),
				Action::Tool(ToolCommand::Clear) => {
					editor.menu_label(Menu::Bar(1), "Clear tile contents…", action)
				}
				Action::Tool(ToolCommand::SelectAll) => {
					if editor.text_focused() || editor.popup == Some(Popup::Picking) {
						"Select All"
					} else {
						"Select all tiles"
					}
					.into()
				}
				_ => continue,
			};
			if native.title().to_string() != title {
				native.setTitle(&NSString::from_str(&title));
			}
		}
		if recent_changed {
			recent.clone_from(&editor.preferences.recent);
		}
	}
}

impl Editor {
	fn native_enabled(&self, action: Action) -> bool {
		if self.popup == Some(Popup::Picking) {
			// AppKit routes these selectors to the file panel's first responder.
			return system_edit(action).is_some();
		}
		match action {
			Action::Quit => !matches!(self.popup, Some(Popup::Confirm | Popup::Unapplied(_))),
			Action::Close => {
				self.popup.is_some_and(|p| !matches!(p, Popup::Menu(..))) || self.enabled(action)
			}
			Action::Help => self.popup != Some(Popup::Help),
			Action::Tool(ToolCommand::Copy) if self.popup == Some(Popup::Error) => true,
			_ if self.popup.is_some_and(|p| !matches!(p, Popup::Menu(..))) => {
				self.text_focused()
					&& text_edit(action).is_some_and(|edit| self.inputs.edit_enabled(edit))
			}
			Action::OpenRecent(i) => i < self.preferences.recent.len(),
			Action::ClearRecent => !self.preferences.recent.is_empty(),
			_ => self.enabled(action),
		}
	}

	pub(crate) fn native_command(
		&mut self,
		cmd: &MenuCommand,
		window: &mut Window,
		cx: &mut Context<Self>,
	) {
		if self.popup == Some(Popup::Picking) {
			return;
		}
		let action = self.native_menu.items[cmd.0].action;
		if !self.native_enabled(action) {
			// Dialogs have local bindings for keys such as Command-F and Command-L.
			cx.propagate();
			return;
		}
		match action {
			Action::Quit => self.request_close(Intent::Quit, cx),
			Action::Close => self.close_current(cx),
			Action::Tool(ToolCommand::Copy) if self.popup == Some(Popup::Error) => {
				cx.write_to_clipboard(gpui::ClipboardItem::new_string(self.error.clone()));
			}
			_ if self.text_focused()
				&& let Some(edit) = text_edit(action) =>
			{
				self.edit_text(edit, window, cx)
			}
			_ => self.act(action, cx),
		}
	}
}

#[test]
fn application_commands_and_shortcuts_have_one_destination() {
	let mut builder = Builder::default();
	let menus = builder.menus();
	assert_eq!(
		menus.iter().map(|m| m.name.as_ref()).collect::<Vec<&str>>(),
		[
			APP_NAME, "File", "Edit", "View", "Map", "Scenario", "Rules", "Window", "Help"
		]
	);
	let mut shortcuts = std::collections::HashMap::new();
	for (key, cmd) in &builder.bindings {
		assert!(
			shortcuts
				.insert(key.as_str(), builder.items[cmd.0].2)
				.is_none(),
			"{key}"
		);
		assert!(
			key.starts_with("cmd-") || key.starts_with('f') && key.len() > 1,
			"{key}"
		);
	}
	assert!(matches!(shortcuts["cmd-shift-z"], Action::Redo));
	assert!(matches!(shortcuts["cmd-,"], Action::Options));
	assert!(matches!(shortcuts["cmd-q"], Action::Quit));
	assert!(matches!(shortcuts["cmd-w"], Action::Close));
	assert!(matches!(shortcuts["cmd-shift-s"], Action::SaveAs));
	assert!(!shortcuts.contains_key("cmd-m"));
	assert!(matches!(shortcuts["cmd-shift-m"], Action::Toggle(CLEAN)));
}

#[test]
fn native_items_are_uniquely_addressable_within_each_menu() {
	let mut builder = Builder::default();
	builder.menus();
	let mut slots = Vec::new();
	let mut names = std::collections::HashSet::new();
	for (index, (parent, title, action)) in builder.items.iter().enumerate() {
		assert!(names.insert((*parent, title)), "{title}");
		if let Parent::Submenu(i) = *parent {
			assert!(i < index && matches!(builder.items[i].2, Action::OpenSubmenu(_)));
		}
		match action {
			Action::OpenRecent(i) => slots.push(*i),
			Action::Options | Action::About | Action::Quit => {
				assert!(matches!(parent, Parent::Application))
			}
			_ => {}
		}
	}
	assert!(slots.into_iter().eq(0..preferences::RECENT_LIMIT));
}
