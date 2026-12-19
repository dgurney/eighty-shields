//! The interface's state, the window system's with it, and the context
//! that the interface's functions take.

pub mod value_hash;
pub mod window_close;

use civ3_base::literals::Text;
use civ3_base::{Arena, FixedString, Vtable};
use civ3_engine::drawing::{FontFamily, FontRef};
use civ3_engine::flc::{Civ3PaletteRef, Sprite, SpriteRef};
use civ3_engine::frame::{SurfaceFrame, SurfaceFrameRef};
use civ3_engine::pcx::{Buffer, BufferOwner, BufferRef};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::{ButtonArt, EngineState};
use civ3_engine::timer::TimerSink;
use civ3_engine::ui::name_list::NameList;
use civ3_game::state::{Cx, GameState};
use civ3_jgl::graphsy::JglSystemRef;

use crate::advisor_culture::CultureAdvisor;
use crate::advisor_demographics::Demographics;
use crate::advisor_domestic::DomesticAdvisor;
use crate::advisor_espionage::EspionageWindow;
use crate::advisor_foreign::ForeignAdvisor;
use crate::advisor_military::MilitaryAdvisor;
use crate::advisor_soren::SorenAdvisor;
use crate::advisor_spaceship::SpaceShipView;
use crate::advisor_trade::TradeAdvisor;
use crate::advisor_tree::TechChooser;
use crate::advisor_wonders::WonderWindow;
use crate::advisors::AdvisorAi;
use crate::advisors_form::AdvisorWindow;
use crate::aerial_view::CityView;
use crate::animator_state::ConsoleRender;
use crate::city_form::{CityManagementWindow, LuxuryList};
use crate::civilopedia::Civilopedia;
use crate::control_node::ControlNode;
use crate::credits::Credits;
use crate::diplomacy_form::DiplomacyWindow;
use crate::edit_field::{EditFieldColors, EditFieldStyle};
use crate::engine::auto_sound::AutoSoundDefaults;
use crate::engine::form::{BackgroundHook, GraphicWindow, SurfaceAt};
use crate::engine::text_layout::TextFlow;
use crate::engine::window::MultiDebug;
use crate::engine::window::event_sink::{LegacyNetworkManager, TimerAt};
use crate::engine::window::window_pointer::PointerPosition;
use crate::engine::window::window_statics::ExitDestroyer;
use crate::engine::window::window_tooltip::PresentHook;
use crate::engine::window_defaults::{WindowFrameDefaults, WindowResourceDefaults};
use crate::engine::window_state::WindowSystemState;
use crate::era_splash::EraSplash;
use crate::file_browser::FileWindowSettings;
use crate::game_menu::MainMenu;
use crate::game_popup::AdvisorMessagePopup;
use crate::gamespy_connecting::GameSpyWindow;
use crate::gamespy_staging::NetStagingWindow;
use crate::governor::Governor;
use crate::hall_of_fame_screen::{CampaignRecordWindow, HallOfFame, HighScores};
use crate::history_book::GreatBooksPopup;
use crate::interface_art::BuildingIcon;
use crate::list_box::{ListBoxLook, ListBoxSettings};
use crate::list_part::{ListPartImageDefaults, ListPartLiveDefaults};
use crate::main::game_interface::PopupForms;
use crate::main_screen::{Console, MenuUnitItems};
use crate::menu_bar::MenuBar;
use crate::mp_filters::FiltersWindow;
use crate::mp_joining::ConnectionWindow;
use crate::mp_lobby::{MpGame, NetLobbyWindow};
use crate::mp_setup_screen::NetSetupWindow;
use crate::mp_waiting::LinkLossWindow;
use crate::net::state::NetworkState;
use crate::palace_view::PalaceView;
use crate::picker::ComboBoxRef;
use crate::popup::{GamePopup, PopupDefaults, PopupOwner};
use crate::preferences_screen::PreferencesWindow;
use crate::radio_list::RadioButtonDefaults;
use crate::replay_screen::ReplayScreen;
use crate::scenario_art::CitizenArt;
use crate::screen_statics::{Civ3PullDown, FinancesAdvisor, TileStatsWindow};
use crate::scroll_bar::{ScrollBarImageDefaults, ScrollBarLiveDefaults};
use crate::tutorial_popup::TutorialScreen;
use crate::victory_status::HistographView;
use crate::window_defaults::{ControlSettingDefaults, ControlSettings, WindowMetrics};
use crate::windows::{Embedded, Windows};
use crate::wonder_splash::WonderSplash;

use crate::context_menu::{
	PullDownColors, PullDownDrawHooks, PullDownMarkedColors, PullDownSelectionColors,
};

/// What every function of the interface, the window system and the network
/// game takes: the game's state, the engine's (with jgl's, `es.jgl_state`),
/// and the interface's, which holds the network game's (`ui.net`).
///
/// A handler is a function of the context and the window it runs for
/// (`fn paint(cx: &mut UiCx<'_>, id: WindowId)`); it looks the window up
/// each time it reads it and never holds a borrow of it across a call that
/// takes the context, since that call can pump events, run a modal loop or
/// re-enter the rules, which can reach the same window. The rules get the
/// context's three states as theirs (`cx.rules()`), with the interface as
/// their `Interface`.
pub struct UiCx<'a> {
	pub gs: &'a mut GameState,
	pub es: &'a mut EngineState,
	pub ui: &'a mut InterfaceState,
}

impl<'a> UiCx<'a> {
	pub fn new(gs: &'a mut GameState, es: &'a mut EngineState, ui: &'a mut InterfaceState) -> Self {
		Self { gs, es, ui }
	}

	/// The rules' context, for a call into the rules: the same states, with
	/// the interface as the rules' `Interface`.
	pub fn rules(&mut self) -> Cx<'_> {
		Cx {
			gs: self.gs,
			es: self.es,
			ui: self.ui,
		}
	}

	/// The same context reborrowed, for a call that takes it by value.
	pub fn reborrow(&mut self) -> UiCx<'_> {
		UiCx {
			gs: self.gs,
			es: self.es,
			ui: self.ui,
		}
	}

	/// `f`'s calls of the engine on objects that the context holds (an
	/// engine surface or sprite of `es`'s arenas, which `EngineCalls` lends,
	/// a form's surface of `ui`'s windows), with the interface's state
	/// beside them; the posted timer ticks that those calls flush are
	/// handled through the context once `f` has given the objects back.
	pub fn engine<T>(
		&mut self,
		f: impl FnOnce(&mut EngineCalls<'_>, &mut InterfaceState) -> T,
	) -> T {
		let (result, flushes) = {
			let mut calls = EngineCalls::new(self.es);
			let result = f(&mut calls, self.ui);
			(result, calls.flushes)
		};
		for graphics in flushes {
			civ3_engine::window::message_pump::timer_flush_messages(graphics, self);
		}
		result
	}

	/// `f` run on the surface at `at` (lent out of the engine's arena, or a
	/// form's own) and the engine's state, as `engine`.
	pub fn with_surface<T>(
		&mut self,
		at: SurfaceAt,
		f: impl FnOnce(&mut EngineCalls<'_>, &mut Buffer) -> T,
	) -> T {
		self.engine(|calls, ui| match at {
			SurfaceAt::Engine(surface) => calls.with_surface(surface, f),
			SurfaceAt::Form(form) => f(
				calls,
				&mut ui.windows.part_mut::<GraphicWindow>(form).surface,
			),
		})
	}

	/// `f` run on the two different surfaces at `surface` and `target`, both lent out
	/// of their places, and the engine's state, as `engine`: what copies
	/// from one surface to another take.
	pub fn with_surfaces<T>(
		&mut self,
		surface: SurfaceAt,
		target: SurfaceAt,
		f: impl FnOnce(&mut EngineCalls<'_>, &mut Buffer, &mut Buffer) -> T,
	) -> T {
		assert_ne!(surface, target, "a surface lent twice");
		self.engine(|calls, ui| {
			let mut first = take_surface(calls, ui, surface);
			let mut second = take_surface(calls, ui, target);
			let result = f(calls, &mut first, &mut second);
			*surface_place(calls, ui, target) = second;
			*surface_place(calls, ui, surface) = first;
			result
		})
	}
}

/// The surface at `at`, in the engine's arena or a form's part.
fn surface_place<'s>(
	calls: &'s mut EngineCalls<'_>,
	ui: &'s mut InterfaceState,
	at: SurfaceAt,
) -> &'s mut Buffer {
	match at {
		SurfaceAt::Engine(surface) => &mut calls.es.surfaces[surface],
		SurfaceAt::Form(form) => &mut ui.windows.part_mut::<GraphicWindow>(form).surface,
	}
}

fn take_surface(calls: &mut EngineCalls<'_>, ui: &mut InterfaceState, at: SurfaceAt) -> Buffer {
	std::mem::take(surface_place(calls, ui, at))
}

/// The engine's state as the engine's calls on objects that the context
/// holds take it (`UiCx::engine`): the call's object is lent out of its
/// place meanwhile (`with_surface`, `with_sprite`), so the ticks already
/// posted that the call flushes (`TimerSink`) are held back and handled
/// once it is back, and no handler finds it gone. The flushes run in the
/// order the calls asked for them, after the calls; nothing between reads
/// what their handlers change. A surface that the context holds is never
/// made again through its window here (`BufferOwner::resize`): the game
/// reads files only into surfaces of its own frames, which take the
/// context itself.
pub struct EngineCalls<'a> {
	es: &'a mut EngineState,
	flushes: Vec<Option<JglSystemRef>>,
}

impl<'a> EngineCalls<'a> {
	pub fn new(es: &'a mut EngineState) -> Self {
		Self {
			es,
			flushes: Vec::new(),
		}
	}

	/// `f` run on the engine's surface `surface`, lent out of its arena.
	pub fn with_surface<T>(
		&mut self,
		surface: BufferRef,
		f: impl FnOnce(&mut EngineCalls<'_>, &mut Buffer) -> T,
	) -> T {
		let mut lent = std::mem::take(&mut self.es.surfaces[surface]);
		let result = f(self, &mut lent);
		self.es.surfaces[surface] = lent;
		result
	}

	/// `f` run on the engine's sprite `sprite`, lent out of its arena.
	pub fn with_sprite<T>(
		&mut self,
		sprite: SpriteRef,
		f: impl FnOnce(&mut EngineCalls<'_>, &mut Sprite) -> T,
	) -> T {
		let mut lent = std::mem::take(&mut self.es.sprites[sprite]);
		let result = f(self, &mut lent);
		self.es.sprites[sprite] = lent;
		result
	}
}

impl TimerSink for EngineCalls<'_> {
	fn flush_timer_messages(&mut self, graphics: Option<JglSystemRef>) {
		self.flushes.push(graphics);
	}
}

impl BufferOwner for EngineCalls<'_> {
	fn es(&mut self) -> &mut EngineState {
		self.es
	}

	fn resize(
		&mut self,
		_window: WindowId,
		_surface: &mut Buffer,
		_width: i32,
		_height: i32,
		_client: u32,
		_bits: u32,
	) -> u32 {
		unreachable!("a window's own surface is made again only through the context")
	}
}

/// The interface's globals, each named after its original symbol: zero
/// before the game starts but for the original's initialized.data, the
/// start-up constructing each member where the original does. The windows
/// held by value (the screens, and the window system's own) are entries of
/// `windows`, made zero-filled with the state, in the order of these
/// fields; the sprites, surfaces and frames it holds by value are entries
/// of the engine's arenas, made with it.
pub struct InterfaceState {
	pub(crate) phone: Option<Box<crate::phone::Phone>>,
	pub campaign_record_window: Embedded<CampaignRecordWindow>,
	pub conquests_scenario_list: NameList,
	pub control_styles: [SurfaceFrameRef; 3],
	pub credits: Embedded<Credits>,
	pub file_browser_file_icon: SpriteRef,
	pub file_browser_folder_icon: SpriteRef,
	pub file_browser_up_icon: SpriteRef,
	pub fonts: [Option<FontRef>; 25],
	pub hall_of_fame: Embedded<HallOfFame>,
	pub great_books_popup: Embedded<GreatBooksPopup>,
	pub menu_unit_items: MenuUnitItems,
	pub scenario_background: SpriteRef,
	pub scenario_icon_bic: SpriteRef,
	pub scenario_icon_bix: SpriteRef,
	pub scenario_icon_file: SpriteRef,
	pub scenario_pane_bottom: SpriteRef,
	pub scenario_pane_bottom_left: SpriteRef,
	pub scenario_pane_bottom_right: SpriteRef,
	pub scenario_pane_left: SpriteRef,
	pub scenario_pane_right: SpriteRef,
	pub scenario_pane_top: SpriteRef,
	pub scenario_pane_top_left: SpriteRef,
	pub scenario_pane_top_right: SpriteRef,
	pub unused_game_popup_a: Embedded<GamePopup>,
	pub unused_game_popup_b: Embedded<GamePopup>,
	pub domestic_advisor: Embedded<DomesticAdvisor>,
	pub espionage_window: Embedded<EspionageWindow>,
	pub advisor_message_popup: Embedded<AdvisorMessagePopup>,
	pub popup_form: Embedded<GamePopup>,
	pub popup_player_list: u32,
	pub mp_popup: Option<WindowId>,
	pub popup_running: Option<WindowId>,
	pub preferences_screen: Embedded<PreferencesWindow>,
	pub right_click_menu: Embedded<Civ3PullDown>,
	pub scenario_pane_middle: BufferRef,
	pub spaceship_colors: [[i32; 3]; 2],
	pub spaceship_screen: Embedded<SpaceShipView>,
	pub tech_chooser: Embedded<TechChooser>,
	pub tile_info: Embedded<TileStatsWindow>,
	pub wonders_screen: Embedded<WonderWindow>,
	pub culture_advisor: Embedded<CultureAdvisor>,
	pub foreign_advisor: Embedded<ForeignAdvisor>,
	pub military_advisor: Embedded<MilitaryAdvisor>,
	pub button_text_colors: [i32; 3],
	pub button_shadow_colors: [i32; 3],
	pub button_shadow_dx: [i32; 3],
	pub button_shadow_dy: [i32; 3],
	pub button_fonts: [Option<FontRef>; 3],
	pub main_menu: Embedded<MainMenu>,
	pub popup_choices_top: i32,
	pub popup_choices_left: i32,
	pub popup_window_style: u32,
	pub popup_choices_hidden: [u8; 0x118],
	pub popup_button_art: ButtonArt,
	pub popup_edge_padding: [i32; 4],
	pub popup_margin_padding: u32,
	pub popup_object_padding: u32,
	pub popup_backgrounds: [Option<SurfaceAt>; 3],
	pub popup_button_border_color: i32,
	pub popup_button_focus_box_color: i32,
	pub popup_parent: Option<WindowId>,
	pub popup_button_images: [[Option<SpriteRef>; 3]; 2],
	pub trade_advisor: Embedded<TradeAdvisor>,
	pub advisor_ai: AdvisorAi,
	pub advisors: Embedded<AdvisorWindow>,
	pub city_view: Embedded<CityView>,
	pub check_box_images: [Option<SpriteRef>; 3],
	pub choice_grid_frame_color: u32,
	pub city_management: Embedded<CityManagementWindow>,
	pub city_form_shift_held: u8,
	pub city_form_kept_log: u8,
	pub city_form_kept_zoom: u8,
	pub city_form_kept_domestic_advisor: u8,
	pub city_form_kept_military_advisor: u8,
	pub luxury_list: LuxuryList,
	/// citizen_tip_text, the city screen's copy of a citizen's tip, which it
	/// shows. The original's buffer is 0x104 bytes, and a citizen's
	/// 0x106-byte tip copied whole runs two bytes past it, into memory no
	/// code of the exe references; the two are kept here so that the copy
	/// needs no cut.
	pub citizen_tip_text: FixedString<0x106>,
	/// The host's: the production-done popup and its picker, at their
	/// places in the original's frame until the city has taken the choice
	/// (`city::production_done`).
	pub production_done_popup: Option<WindowId>,
	pub production_done_picker: Option<crate::picker::ComboBoxRef>,
	pub civilopedia: Embedded<Civilopedia>,
	pub civilopedia_covers: [SpriteRef; 8],
	pub menu_look: PullDownColors,
	pub menu_colors: PullDownSelectionColors,
	pub menu_item_colors: PullDownMarkedColors,
	pub menu_border: i32,
	pub menu_margin: i32,
	pub font_14: Option<FontRef>,
	pub menu_hooks: PullDownDrawHooks,
	pub diplomacy_window: Embedded<DiplomacyWindow>,
	pub era_splash: Embedded<EraSplash>,
	pub file_browser_settings: FileWindowSettings,
	pub file_window_open: Option<WindowId>,
	pub main_menu_choice: i32,
	pub main_menu_shown: u8,
	pub version_line: FixedString<0x100>,
	pub title_background_sprite: SpriteRef,
	pub ok_button_sprites: [SpriteRef; 3],
	pub close_button_sprites: [SpriteRef; 3],
	pub check_box_sprites: [SpriteRef; 3],
	pub round_button_sprites: [SpriteRef; 9],
	pub advisor_close_sprites: [SpriteRef; 3],
	pub font_table: FontFamily,
	pub popup_frame: SurfaceFrameRef,
	pub game_spy_window: Embedded<GameSpyWindow>,
	pub net_staging_window: Embedded<NetStagingWindow>,
	/// The units' icons, an array of the heap (load_unit_icons's), or null.
	pub unit_icons: Option<Vec<SpriteRef>>,
	/// A record per building, an array of the heap
	/// (load_building_icons's), or null.
	pub building_icons: Option<Vec<BuildingIcon>>,
	pub list_box_drawing: Option<WindowId>,
	pub list_box_shown_row: i32,
	pub list_box_look: ListBoxLook,
	pub list_box_settings: ListBoxSettings,
	pub list_box_notice: u32,
	pub list_part_image_defaults: ListPartImageDefaults,
	pub list_part_live_defaults: ListPartLiveDefaults,
	pub menu_scroll_arrows: [SpriteRef; 2],
	pub keys_off: u8,
	pub zoom_city: i32,
	pub cursor_sprites: [SpriteRef; 23],
	pub cursor_hot_x: [i32; 23],
	pub cursor_hot_y: [i32; 23],
	pub console: Embedded<Console>,
	pub filters_window: Embedded<FiltersWindow>,
	pub connection_window: Embedded<ConnectionWindow>,
	pub gamespy_peer: u32,
	pub mp_hotseat_chosen: u8,
	pub mp_email_chosen: u8,
	pub net_lobby: Embedded<NetLobbyWindow>,
	pub link_loss_window: Embedded<LinkLossWindow>,
	pub player_setup_leader_era: i32,
	pub player_setup_leader_mood: i32,
	/// script_set_path (0x00613760) accepts fewer than 0x50 characters.
	pub script_path: FixedString<0x50>,
	pub popup_button_fonts: [Option<FontRef>; 3],
	pub popup_fonts: [Option<FontRef>; 4],
	pub popup_depth_reset: u32,
	pub popup_owner_size: [u32; 2],
	pub popup_owner: PopupOwner,
	/// The default Cancel and OK labels, blocks of the heap
	/// (popup_set_cancel_text's, popup_set_ok_text's), or null.
	pub popup_cancel_label: Option<Vec<u8>>,
	pub popup_ok_label: Option<Vec<u8>>,
	pub popup_defaults: PopupDefaults,
	pub spot_default_font: Option<FontRef>,
	/// The animator's frames, 0 to 7 (`crate::map::animator`'s): a frame
	/// where it is 0, or the map is drawn anew, gathers the units and
	/// animations to step.
	pub animator_frames: i32,
	/// The screen's shake (`crate::map::map_view`'s): each axis's offset,
	/// and whether its next shake turns it round.
	pub shake_x: i32,
	pub shake_y: i32,
	pub shake_x_back: u8,
	pub shake_y_back: u8,
	pub replay_screen: Embedded<ReplayScreen>,
	pub citizen_art: CitizenArt,
	pub scroll_bar_image_defaults: ScrollBarImageDefaults,
	pub scroll_bar_keyed: u32,
	pub scroll_bar_live_defaults: ScrollBarLiveDefaults,
	pub scroll_arrow_sprites: [SpriteRef; 12],
	pub small_scroll_arrow_sprites: [SpriteRef; 12],
	pub scroll_thumb_sprite: SpriteRef,
	pub small_scroll_thumb_sprite: SpriteRef,
	pub scroll_track_sprite: SpriteRef,
	pub small_scroll_track_sprite: SpriteRef,
	pub victory_status_scrolls: u8,
	pub control_metrics: WindowMetrics,
	pub control_settings: ControlSettings,
	pub control_setting_defaults: ControlSettingDefaults,
	pub wonder_movie: Embedded<WonderSplash>,
	pub aerial_view_lots: [i32; 0xa5c / 4],
	pub aerial_view_lot_layers: [i32; 13 * 17],
	pub aerial_view_corner_x: [i32; 14 * 18],
	pub aerial_view_corner_y: [i32; 14 * 18],
	pub aerial_view_art_shapes: [i32; 0x13c / 4],
	pub popup_background_surface: BufferRef,
	pub foreign_deals_sprite: SpriteRef,
	pub exit_box_sprite: SpriteRef,
	pub harbour_icon: SpriteRef,
	pub airport_icon: SpriteRef,
	pub barracks_icon: SpriteRef,
	pub unit_oval_sprite: SpriteRef,
	pub unit_oval_zoomed_out_sprite: SpriteRef,
	pub domestic_gold_icon: SpriteRef,
	pub slider_track_sprite: SpriteRef,
	pub list_bar_sprite: SpriteRef,
	pub worked_elsewhere_sprite: SpriteRef,
	pub foreign_trade_tab_sprite: SpriteRef,
	pub foreign_tab_sprite: SpriteRef,
	pub advisor_button_sprites: [SpriteRef; 3],
	pub destroyed_city_sprites: [SpriteRef; 3],
	pub exit_x_sprites: [SpriteRef; 3],
	pub espionage_icons: [SpriteRef; 3],
	pub plane_sprites: [SpriteRef; 6],
	pub small_plane_sprites: [SpriteRef; 6],
	pub movement_led_sprites: [SpriteRef; 3],
	/// The initializer at 0x005495a0 covers all three buttons and the adjacent alpha sprite.
	pub title_button_sprites: [SpriteRef; 4],
	/// The initializer at 0x00549730 covers cities followed by their walls.
	pub city_sprites: [SpriteRef; 80],
	pub leader_pictures: Vec<SpriteRef>,
	pub ui_colors_a: EditFieldStyle,
	pub ui_colors_b: EditFieldColors,
	/// The engine's frame sprites for a new window, kept here because its initial
	/// value points at the popup borders, which are the interface's.
	pub window_frame_initial: [Option<SpriteRef>; 11],
	pub popup_border_bottom: SpriteRef,
	pub popup_border_bottom_left: SpriteRef,
	pub popup_border_bottom_right: SpriteRef,
	pub popup_border_left: SpriteRef,
	pub popup_border_right: SpriteRef,
	pub popup_border_top: SpriteRef,
	pub popup_border_top_left: SpriteRef,
	pub popup_border_top_right: SpriteRef,
	pub popup_border_centre_surface: BufferRef,
	pub progress_frame_background: BufferRef,
	pub control_style_backgrounds: [BufferRef; 3],
	pub progress_border_bottom: SpriteRef,
	pub progress_border_bottom_left: SpriteRef,
	pub progress_border_bottom_right: SpriteRef,
	pub progress_border_top: SpriteRef,
	pub progress_border_left: SpriteRef,
	pub progress_border_right: SpriteRef,
	pub progress_border_top_left: SpriteRef,
	pub progress_border_top_right: SpriteRef,
	pub control_border_bottoms: [SpriteRef; 3],
	pub control_border_bottom_lefts: [SpriteRef; 3],
	pub control_border_bottom_rights: [SpriteRef; 3],
	pub control_border_lefts: [SpriteRef; 3],
	pub control_border_rights: [SpriteRef; 3],
	pub control_border_tops: [SpriteRef; 3],
	pub control_border_top_lefts: [SpriteRef; 3],
	pub control_border_top_rights: [SpriteRef; 3],
	pub stealth_target_popup: Embedded<GamePopup>,
	pub telepad_popup: Embedded<GamePopup>,
	pub popup: Embedded<GamePopup>,
	pub demographics: Embedded<Demographics>,
	pub governor: Embedded<Governor>,
	pub histograph_view: Embedded<HistographView>,
	pub palace_view: Embedded<PalaceView>,
	pub tutorial_screen: TutorialScreen,
	pub net_setup_window: Embedded<NetSetupWindow>,
	/// The three lists (scenario_lists_fill's), for what reads them by name.
	pub scenario_list_biq: NameList,
	pub scenario_list_bix: NameList,
	pub scenario_list_bic: NameList,

	// The controls' files' own globals.
	/// scroll_bar_child (0x00cad52c): the next scroll bar made is a child
	/// window (the windows' own scroll bars).
	pub scroll_bar_child: u32,
	/// combo_default_top_bar_sprites (0x00cc37dc): every picker's field's sprites,
	/// where it has none (`combo_set_default_top_bar_sprites`).
	pub combo_default_top_bar_sprites: [Option<SpriteRef>; 3],
	/// combo_default_button_sprites (0x00cc37d0): every picker's button's
	/// (`combo_set_default_button_sprites`).
	pub combo_default_button_sprites: [Option<SpriteRef>; 3],
	/// EditGroup::def_selected_color (0x00cc37b8), copied on construction and reset.
	pub edit_group_default_selected_color: u32,
	/// file_browser_icons_destructed (0x00cc3e28): the guard of the file
	/// browser's icons' exit destructors, a bit each.
	pub file_browser_icons_destructed: u8,
	/// menu_bar_open (0x00730a48, initially -1): the menu bars' open menu.
	pub menu_bar_open: i32,
	/// menu_bar_hover_x (0x00cc3fc4): where the pointer last moved over a
	/// menu bar.
	pub menu_bar_hover_x: i32,
	/// menu_bar_hover_y (0x00cc3fc0)
	pub menu_bar_hover_y: i32,
	/// menu_bar_defaults (0x00730a2c), which nothing reads.
	pub menu_bar_defaults: [u32; 7],
	/// menu_bar_colors (0x00cc3fc8), which nothing reads.
	pub menu_bar_colors: [u32; 2],
	/// radio_list_defaults (0x007303f0): the radio lists' pictures (the
	/// engine's text sprites) and their sound of the mouse onto a row.
	pub radio_list_defaults: RadioButtonDefaults,
	/// How often the focus-lost control has been noted (`set_focus_lost`),
	/// the host's, which no walk reads: the file browser tells a newly lost
	/// focus by it.
	pub focus_lost_writes: u64,

	// The controls' files' own globals.
	/// control_defaults (0x0073000c): a new control's text's offset while
	/// pressed.
	pub control_defaults: [u32; 2],
	/// control_static_word (0x00cad4ac), which nothing reads.
	pub control_static_word: u32,
	/// menu_hover (0x00cadfdc), which a menu's run clears and nothing
	/// reads.
	pub menu_hover: [u32; 2],
	/// menu_open (0x00cadfe8): the menu whose modal loop runs.
	pub menu_open: Option<WindowId>,
	/// menu_keyboard (0x00cadfd8): a menu's choice moved by its keys.
	pub menu_keyboard: u32,
	/// file_browser_running (0x00cc3efc): the file window whose browser
	/// runs.
	pub file_browser_running: Option<WindowId>,
	/// The count of `focus_lost`'s writes as the running browser's modal
	/// loop began, none where no browser runs: the host's, which no walk
	/// reads.
	pub file_browser_run_writes: Option<u64>,
	/// The paths of the pictures the control art was last cut from
	/// (loaded_*, from 0x00b40c20), each read again only where it changes.
	pub loaded_air_and_harbour: FixedString<0x104>,
	pub loaded_barracks_icon: FixedString<0x104>,
	pub loaded_buttons_final: FixedString<0x104>,
	pub loaded_cursor_pcx: FixedString<0x104>,
	pub loaded_exit_box_background: FixedString<0x104>,
	pub loaded_exit_box_states: FixedString<0x104>,
	pub loaded_exit_x: FixedString<0x104>,
	pub loaded_old_interface: FixedString<0x104>,
	pub loaded_popup_borders: FixedString<0x104>,
	pub loaded_progress_bar: FixedString<0x104>,
	pub loaded_pulldown_arrows: FixedString<0x104>,
	pub loaded_scroll: FixedString<0x104>,

	// The screens' statics' files' own globals.
	/// unused_popup_sprites (0x009b4a98): 22 sprites that the start-up
	/// makes and the exit ends, which nothing draws.
	pub unused_popup_sprites: [SpriteRef; 22],
	/// `g_finances_advisor_screen` (0x00a463a0) is constructed but never shown.
	pub finances_advisor: Embedded<FinancesAdvisor>,
	/// `g_soren_advisor_screen` (0x00c8e860) pages through the other players.
	pub soren_advisor: Embedded<SorenAdvisor>,
	/// scenario_statics_destroyed (0x00c8e5a4),
	/// scenario_statics_destroyed_2 (0x00c8e440) and
	/// scenario_lists_destroyed (0x00c8e32c): the guards of the scenario
	/// screen's statics' exit destructors, a bit each.
	pub scenario_statics_destroyed: u8,
	pub scenario_statics_destroyed_2: u8,
	pub scenario_lists_destroyed: u8,
	/// conquests_scenario_list_made (0x00c8e2f8): bit 0 once Conquests!'
	/// list of scenarios is made, at its search's first call.
	pub conquests_scenario_list_made: u8,
	/// victory_status_count (0x00cad3f4): the victory status's count of
	/// its conquest's rivals alive or of the great wonders.
	pub victory_status_count: i32,

	// The window system's, the engine's in the original (engine_state).
	pub focus_lost: Option<WindowId>,
	pub bubble_window: Option<WindowId>,
	pub engine_pump_mask: u32,
	pub mouse_confines_rect: UiRect,
	pub mouse_confines_window: Option<WindowId>,
	pub main_window: Option<WindowId>,
	pub num_windows: u32,
	pub z_order: Box<[Option<WindowId>; 0x800 / 4]>,
	pub bubble_rect: UiRect,
	/// From the heap, or null.
	pub bubble_text: Option<Vec<u8>>,
	pub current_cursor_sprite: Option<SpriteRef>,
	/// SDL moves the image, but the simulated blit includes its old position.
	pub native_cursor_rect: Option<UiRect>,
	pub current_cursor_x: i32,
	pub current_cursor_y: i32,
	pub current_cursor_width: u32,
	pub current_cursor_height: u32,
	pub cursor_dirty_rect: UiRect,
	/// The window's event sink (engine::WindowEventSink, vtable
	/// window_jgl_hook_vtable): its identity, the one field it has. The sink
	/// that jgl's pumps call is the context (`UiCx`), which implements it.
	pub window_jgl_hook: Vtable,
	pub window_pending_surface: BufferRef,
	pub window_screen_surface: BufferRef,
	/// The input and modal windows' fields (window_system()).
	pub window_system: WindowSystemState,
	pub modal_stack: [Option<WindowId>; 4],
	pub co_modal_stack: [Option<WindowId>; 4],
	pub window_frame_defaults: [Option<SpriteRef>; 11],
	pub window_palette: Option<Civ3PaletteRef>,
	pub num_parents: i32,
	pub parents: Box<[Option<WindowId>; 0x80]>,
	pub multi_debug: Embedded<MultiDebug>,
	pub auto_sound_defaults: AutoSoundDefaults,
	pub window_resource_defaults: WindowResourceDefaults,
	pub window_frame_settings: WindowFrameDefaults,
	pub popup_background_hook: Option<BackgroundHook>,
	pub text_flow: TextFlow,

	// The main screen's files' own globals.
	/// turns_ended_unmoved (0x00a283a8): the turns still to end where the
	/// person moved no unit (Console::end_human_turn), which nothing
	/// sets.
	pub turns_ended_unmoved: i32,
	/// turns_left_shown (0x00b4261c): the unit box showed the turns left
	/// of the game's limit.
	pub turns_left_shown: u8,
	/// interface_frame (0x0072be98): the main interface's progress window's
	/// frame, of the progress borders.
	pub interface_frame: SurfaceFrameRef,
	/// input_tick_now (0x009f64f8): the performance counter as the input
	/// timer's tick (or a network game's tick of the main screen) read it.
	pub input_tick_now: i64,
	/// input_blink_since (0x009f64f0): the performance counter at the
	/// selected unit's last blink.
	pub input_blink_since: i64,
	/// goto_redrawn_x (0x00729228) and goto_redrawn_y (0x0072922c): the
	/// dragged go-to's tile at which the map was last drawn anew, -1 for
	/// none.
	pub goto_redrawn_x: i32,
	pub goto_redrawn_y: i32,
	/// debug_unit_type (0x00a283b8), debug_unit_all (0x00a283b4) and
	/// debug_unit_experience (0x00729224): the debug key's popup's unit
	/// type, its All toggle [guess] and the experience chosen, 1 at first.
	pub debug_unit_type: i32,
	pub debug_unit_all: u32,
	pub debug_unit_experience: i32,
	/// menu_font (0x00cadfe4): the tile's menu's font of its units.
	pub menu_font: Option<FontRef>,
	/// The vtable word of the main screen's CNSL record's hold timer, kept
	/// only to write the record back to disk (a record of another release
	/// may carry another).
	pub saved_hold_timer_vtable: u32,

	// The game's interface's own (`crate::main::game_interface`'s
	// GameInterface's members), which no original global stands for: the
	// host's.
	/// The popup forms that the rules build, by the handles they keep
	/// (`civ3_game::interface::PopupForm`).
	pub popup_forms: PopupForms,
	/// The research's context menu and list of techs while it chooses.
	pub research_menu: Option<WindowId>,
	pub research_list: Option<ComboBoxRef>,
	/// The player setup screen while a new game has it open.
	pub player_setup_screen: Option<WindowId>,
	/// The file window while a Save or Load dialog has it open.
	pub alpha_save: Option<WindowId>,
	/// The scenario screen while a load has it open.
	pub scenario_screen: Option<WindowId>,

	// The end screens' and the setup screens' files' own globals.
	/// player_setup_current (0x00c728c0): the player setup screen whose run
	/// animates its leader (`player_setup_animate`).
	pub player_setup_current: Option<WindowId>,
	/// replay_city_tile_count (0x00c885c4): the tiles of the cities the
	/// replay's turn founded that `replay_city_tiles` holds, its free slots
	/// among them.
	pub replay_city_tile_count: u32,
	/// The preferences screen's Remaster Settings button, under the mouse
	/// and pressed: the host's, which no original global stands for and no
	/// walk reads.
	pub remaster_button: crate::screens::preferences_screen::RemasterButtonState,
	/// The players, a bit each, whose first turn of the new game ahead
	/// still takes eightyshields.ini's starting rates on this machine: the
	/// host's, which no original global stands for.
	pub start_rates_pending: u32,
	/// Last screen position of an active middle-mouse drag pan (host-only).
	pub map_pan_drag: Option<(i32, i32)>,

	// The interface's art's and popups' files' own globals.
	/// The paths that the art loaders read last
	/// (`crate::art::interface_art`'s loaded_*): each is read again only
	/// where the scenario resolves it to another path.
	pub loaded_city_art: FixedString<0x104>,
	pub loaded_city_walls: FixedString<0x104>,
	pub loaded_city_destroyed: FixedString<0x104>,
	pub loaded_domestic_aux_icon: FixedString<0x104>,
	pub loaded_foreign_tabs: FixedString<0x104>,
	pub loaded_more_civs_button: FixedString<0x104>,
	pub loaded_espionage_icons: FixedString<0x104>,
	pub loaded_movement_leds: FixedString<0x104>,
	/// espionage_icons_file (0x0072be6c), art\Cities\city icons.pcx
	pub espionage_icons_file: Text,
	/// citizen_heads_file (0x006860c4), art\smallHeads\popHeads.pcx
	pub citizen_heads_file: Text,
	/// citizen_labels_file (0x006860c8), text\labels.txt
	pub citizen_labels_file: Text,
	/// text_flow_buffer (0x00caae78): the line the paragraph cursor builds.
	pub text_flow_buffer: FixedString<1024>,
	/// popup_depth (0x00cadeac): the popups being run inside each other.
	pub popup_depth: u32,
	/// popup_last_place (0x00cadf98): where the last popup run was.
	pub popup_last_place: [i32; 2],
	/// popup_cancelled (0x00730140): what a cancelled popup's show gives.
	pub popup_cancelled: i32,
	/// popup_drawing (0x00cadea0): the popup whose picture is being drawn.
	pub popup_drawing: Option<WindowId>,
	/// unit_art_sound_pan (0x006804d8), unit_art_sound_pitch (0x006804dc)
	/// and unit_art_sound_flip (0x0073da34): a unit art's sound's pan and
	/// pitch [guess] stepped as it plays, which its play reads not.
	pub unit_art_sound_pan: i32,
	pub unit_art_sound_pitch: i32,
	pub unit_art_sound_flip: u8,

	// The window system's files' own globals.
	/// timer_selected (0x00cc37cc): the one timer whose ticks fire while
	/// it is set, which nothing sets.
	pub timer_selected: Option<TimerAt>,
	/// legacy_network_manager (0x00cccbc8): the old network layer's
	/// manager, which nothing makes.
	pub legacy_network_manager: Option<LegacyNetworkManager>,
	/// The places of the timers whose ticks the window has carried, by
	/// their identity less one (`TimerAt::tick_object`).
	pub timer_ticks: Vec<TimerAt>,
	/// typed_keys (0x00cad414): the last ten characters typed, a ring.
	pub typed_keys: [u8; 10],
	/// typed_keys_cursor (0x0072ff88): where the next character goes in
	/// `typed_keys`, the original's pointer into it.
	pub typed_keys_cursor: u32,
	/// window_last_key (0x00cad3f8)
	pub window_last_key: u32,
	/// pointer_screen (0x00cac330): the screen point that the pointer's
	/// window is found for.
	pub pointer_screen: PointerPosition,
	/// current_cursor_hotspot (0x00cad31c)
	pub current_cursor_hotspot: PointerPosition,
	/// window_resize_cursor (0x00cad410)
	pub window_resize_cursor: u32,
	/// window_tooltip_color (0x0072ff5c)
	pub window_tooltip_color: u32,
	/// flip_callback (0x00cad32c), which nothing sets.
	pub flip_callback: Option<PresentHook>,
	/// window_static_guards (0x00cacb38): the exit's destructions of the
	/// pending (1) and screen (2) surfaces done.
	pub window_static_guards: u8,
	/// GraphicWin::clear_table (0x00cac2ec) stays null in the game.
	pub window_clear_table: u32,
	/// engine_start_flags (0x00cc37c0)
	pub engine_start_flags: u32,
	/// engine_cursor_width (0x00ccd1a4)
	pub engine_cursor_width: u32,
	/// engine_cursor_height (0x00ccd1a8)
	pub engine_cursor_height: u32,
	/// engine_cursor_sprite (0x00ccd5b4), a sprite of its own.
	pub engine_cursor_sprite: SpriteRef,
	/// engine_cursor_sprite_guard (0x00ccd5b0)
	pub engine_cursor_sprite_guard: u8,
	/// The interface's static objects' exit destructors, in the order
	/// their start-up registers them (`window_statics::at_exit`).
	pub exit_destroyers: Vec<ExitDestroyer>,

	// The lobby's file's own globals.
	/// gamespy_connected (0x0090f4c4): whether the lobby's GameSpy connect
	/// connected.
	pub gamespy_connected: u32,
	/// mp_lobby_hosting (0x007cd43c): set as the lobby hosts a game, cleared
	/// as its set-up runs and as it joins one.
	pub mp_lobby_hosting: u8,
	/// mp_lobby_host_pending (0x007cd43d): set as the lobby hosts a game,
	/// cleared as it joins one.
	pub mp_lobby_host_pending: u8,
	/// mp_session_game_made (0x0090f5fc): bit 0 once the session's
	/// description is made.
	pub mp_session_game_made: u8,
	/// mp_session_game (0x0090f4d0): the session's description, a game of
	/// the lobby's kind, made once (`mp_lobby::mp_session_describe`).
	pub mp_session_game: MpGame,
	// The front end's and the screens' files' own globals.
	/// version_text (0x00b423c4): the version, "%d.%02d%c".
	pub version_text: FixedString<0x20>,
	/// version_remark (0x00b423e8): Text\version.txt's REMARK.
	pub version_remark: FixedString<0x100>,
	/// sound_opened (0x00b42610): the sound device opened for a network
	/// game where the preferences have none.
	pub sound_opened: u8,
	/// 0x00b421e8, cleared on entering network setup. No later code reads it.
	pub network_setup_reset_word: u32,
	/// mp_lock_held (0x00b4260b): the session's lock taken for a network
	/// game's choice.
	pub mp_lock_held: u8,
	/// The paths of the title's pictures it last read (loaded_*, from
	/// 0x00b40800), each read again only where it changes.
	pub loaded_popup_background: FixedString<0x104>,
	pub loaded_title_background: FixedString<0x104>,
	pub loaded_title_buttons: FixedString<0x104>,
	pub loaded_title_alpha: FixedString<0x104>,
	pub loaded_ok_close_states: FixedString<0x104>,
	pub loaded_check_boxes: FixedString<0x104>,
	pub loaded_combo_topbar: FixedString<0x104>,
	pub loaded_combo_buttons: FixedString<0x104>,
	/// unread_spaceship_colors (0x009c34f0): a copy of the spaceship
	/// screen's colours that another of its sources defines and nothing
	/// reads.
	pub unread_spaceship_colors: [[i32; 3]; 2],
	/// The Hall of Fame's high scores, blocks of the heap
	/// (`HighScoreList`).
	pub high_scores: HighScores,

	/// The network game's state.
	pub net: Box<NetworkState>,
	/// Every window object, and every picker (`Windows::pickers`).
	pub windows: Windows,
	/// The nodes of the windows' lists of controls.
	pub control_nodes: Arena<ControlNode>,
	/// Every menu bar, of which none is made (`crate::menu_bar`).
	pub menu_bars: Arena<MenuBar>,
}

impl InterfaceState {
	/// The interface's state as the rules' context holds it, its
	/// `Interface`: what the interface's records and callbacks that the rules
	/// call find their state in.
	pub fn of<'a>(cx: &'a mut Cx<'_>) -> &'a mut InterfaceState {
		let ui: &mut dyn std::any::Any = cx.ui;
		ui.downcast_mut::<InterfaceState>()
			.expect("the rules' interface is the interface's state")
	}

	/// The main screen's interface (the_main_gui, the screen's game_interface).
	pub fn game_interface(&self) -> WindowId {
		self.windows
			.part::<Console>(self.console.id)
			.game_interface
			.id
	}

	/// The main screen's turn window (the_turn_window).
	pub fn turn_window(&self) -> WindowId {
		self.windows.part::<Console>(self.console.id).turn_window.id
	}

	/// The main screen's animator (the_animator).
	pub fn animator(&self) -> &ConsoleRender {
		&self.windows.part::<Console>(self.console.id).render
	}

	pub fn animator_mut(&mut self) -> &mut ConsoleRender {
		&mut self.windows.part_mut::<Console>(self.console.id).render
	}

	/// The player whose screen it is (screen_player, the main screen's).
	pub fn screen_player(&self) -> i32 {
		self.windows.part::<Console>(self.console.id).screen_player
	}

	/// The state before the game starts, its windows made zero-filled in
	/// the order of the fields, and the engine objects it holds by value
	/// made in the engine's arenas.
	pub fn new(es: &mut EngineState) -> Self {
		let mut windows = Windows::new();
		let mut ui = Self {
			campaign_record_window: windows.make::<CampaignRecordWindow>(es),
			conquests_scenario_list: NameList::default(),
			control_styles: std::array::from_fn(|_| {
				es.surface_frames.insert(SurfaceFrame::default())
			}),
			credits: windows.make::<Credits>(es),
			file_browser_file_icon: es.sprites.insert(Sprite::default()),
			file_browser_folder_icon: es.sprites.insert(Sprite::default()),
			file_browser_up_icon: es.sprites.insert(Sprite::default()),
			fonts: [None; 25],
			hall_of_fame: windows.make::<HallOfFame>(es),
			great_books_popup: windows.make::<GreatBooksPopup>(es),
			menu_unit_items: MenuUnitItems::default(),
			scenario_background: es.sprites.insert(Sprite::default()),
			scenario_icon_bic: es.sprites.insert(Sprite::default()),
			scenario_icon_bix: es.sprites.insert(Sprite::default()),
			scenario_icon_file: es.sprites.insert(Sprite::default()),
			scenario_pane_bottom: es.sprites.insert(Sprite::default()),
			scenario_pane_bottom_left: es.sprites.insert(Sprite::default()),
			scenario_pane_bottom_right: es.sprites.insert(Sprite::default()),
			scenario_pane_left: es.sprites.insert(Sprite::default()),
			scenario_pane_right: es.sprites.insert(Sprite::default()),
			scenario_pane_top: es.sprites.insert(Sprite::default()),
			scenario_pane_top_left: es.sprites.insert(Sprite::default()),
			scenario_pane_top_right: es.sprites.insert(Sprite::default()),
			unused_game_popup_a: windows.make::<GamePopup>(es),
			unused_game_popup_b: windows.make::<GamePopup>(es),
			domestic_advisor: windows.make::<DomesticAdvisor>(es),
			espionage_window: windows.make::<EspionageWindow>(es),
			advisor_message_popup: windows.make::<AdvisorMessagePopup>(es),
			popup_form: windows.make::<GamePopup>(es),
			popup_player_list: 0,
			mp_popup: None,
			popup_running: None,
			phone: None,
			preferences_screen: windows.make::<PreferencesWindow>(es),
			right_click_menu: windows.make::<Civ3PullDown>(es),
			scenario_pane_middle: es.surfaces.insert(Buffer::default()),
			spaceship_colors: [[0; 3]; 2],
			spaceship_screen: windows.make::<SpaceShipView>(es),
			tech_chooser: windows.make::<TechChooser>(es),
			tile_info: windows.make::<TileStatsWindow>(es),
			wonders_screen: windows.make::<WonderWindow>(es),
			culture_advisor: windows.make::<CultureAdvisor>(es),
			foreign_advisor: windows.make::<ForeignAdvisor>(es),
			military_advisor: windows.make::<MilitaryAdvisor>(es),
			button_text_colors: [0, -1, -1],
			button_shadow_colors: [-1, -1, -1],
			button_shadow_dx: [1, 1, 1],
			button_shadow_dy: [1, 1, 1],
			button_fonts: [None; 3],
			main_menu: windows.make::<MainMenu>(es),
			popup_choices_top: 0,
			popup_choices_left: 0,
			popup_window_style: 0,
			popup_choices_hidden: [0; 0x118],
			popup_button_art: ButtonArt::default(),
			popup_edge_padding: [0; 4],
			popup_margin_padding: 10,
			popup_object_padding: 4,
			popup_backgrounds: [None; 3],
			popup_button_border_color: 0,
			popup_button_focus_box_color: 0,
			popup_parent: None,
			popup_button_images: [[None; 3]; 2],
			trade_advisor: windows.make::<TradeAdvisor>(es),
			advisor_ai: AdvisorAi::default(),
			advisors: windows.make::<AdvisorWindow>(es),
			city_view: windows.make::<CityView>(es),
			check_box_images: es.engine_check_box_sprites.map(Some),
			choice_grid_frame_color: 0,
			city_management: windows.make::<CityManagementWindow>(es),
			city_form_shift_held: 0,
			city_form_kept_log: 0,
			city_form_kept_zoom: 0,
			city_form_kept_domestic_advisor: 0,
			city_form_kept_military_advisor: 0,
			luxury_list: LuxuryList::default(),
			citizen_tip_text: FixedString::new(),
			production_done_popup: None,
			production_done_picker: None,
			civilopedia: windows.make::<Civilopedia>(es),
			civilopedia_covers: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			menu_look: PullDownColors::INITIAL,
			menu_colors: PullDownSelectionColors::default(),
			menu_item_colors: PullDownMarkedColors::INITIAL,
			menu_border: 2,
			menu_margin: 10,
			font_14: None,
			menu_hooks: PullDownDrawHooks::default(),
			diplomacy_window: windows.make::<DiplomacyWindow>(es),
			era_splash: windows.make::<EraSplash>(es),
			file_browser_settings: FileWindowSettings::default(),
			file_window_open: None,
			main_menu_choice: -1,
			main_menu_shown: 0,
			version_line: FixedString::new(),
			title_background_sprite: es.sprites.insert(Sprite::default()),
			ok_button_sprites: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			close_button_sprites: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			check_box_sprites: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			round_button_sprites: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			advisor_close_sprites: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			font_table: FontFamily::default(),
			popup_frame: es.surface_frames.insert(SurfaceFrame::default()),
			game_spy_window: windows.make::<GameSpyWindow>(es),
			net_staging_window: windows.make::<NetStagingWindow>(es),
			unit_icons: None,
			building_icons: None,
			list_box_drawing: None,
			list_box_shown_row: 0,
			list_box_look: ListBoxLook::default(),
			list_box_settings: ListBoxSettings::default(),
			list_box_notice: 0,
			list_part_image_defaults: ListPartImageDefaults::default(),
			list_part_live_defaults: ListPartLiveDefaults::default(),
			menu_scroll_arrows: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			keys_off: 1,
			zoom_city: -1,
			cursor_sprites: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			cursor_hot_x: [0; 23],
			cursor_hot_y: [0; 23],
			console: windows.make::<Console>(es),
			filters_window: windows.make::<FiltersWindow>(es),
			connection_window: windows.make::<ConnectionWindow>(es),
			gamespy_peer: 0,
			mp_hotseat_chosen: 0,
			mp_email_chosen: 0,
			net_lobby: windows.make::<NetLobbyWindow>(es),
			link_loss_window: windows.make::<LinkLossWindow>(es),
			player_setup_leader_era: -1,
			player_setup_leader_mood: 90,
			script_path: FixedString::new(),
			popup_button_fonts: [None; 3],
			popup_fonts: [None; 4],
			popup_depth_reset: 0,
			popup_owner_size: [100, 100],
			popup_owner: PopupOwner::default(),
			popup_cancel_label: None,
			popup_ok_label: None,
			popup_defaults: PopupDefaults::default(),
			spot_default_font: None,
			animator_frames: 0,
			shake_x: 0,
			shake_y: 0,
			shake_x_back: 0,
			shake_y_back: 0,
			replay_screen: windows.make::<ReplayScreen>(es),
			citizen_art: CitizenArt::zeroed(es),
			scroll_bar_image_defaults: ScrollBarImageDefaults::default(),
			scroll_bar_keyed: 0,
			scroll_bar_live_defaults: ScrollBarLiveDefaults::default(),
			scroll_arrow_sprites: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			small_scroll_arrow_sprites: std::array::from_fn(|_| {
				es.sprites.insert(Sprite::default())
			}),
			scroll_thumb_sprite: es.sprites.insert(Sprite::default()),
			small_scroll_thumb_sprite: es.sprites.insert(Sprite::default()),
			scroll_track_sprite: es.sprites.insert(Sprite::default()),
			small_scroll_track_sprite: es.sprites.insert(Sprite::default()),
			victory_status_scrolls: 0,
			control_metrics: WindowMetrics::default(),
			control_settings: ControlSettings::INITIAL,
			control_setting_defaults: ControlSettingDefaults::default(),
			wonder_movie: windows.make::<WonderSplash>(es),
			aerial_view_lots: LOT_TABLE,
			aerial_view_lot_layers: LOT_LAYERS,
			aerial_view_corner_x: GRID_X,
			aerial_view_corner_y: GRID_Y,
			aerial_view_art_shapes: ART_SHAPES,
			popup_background_surface: es.surfaces.insert(Buffer::default()),
			foreign_deals_sprite: es.sprites.insert(Sprite::default()),
			exit_box_sprite: es.sprites.insert(Sprite::default()),
			harbour_icon: es.sprites.insert(Sprite::default()),
			airport_icon: es.sprites.insert(Sprite::default()),
			barracks_icon: es.sprites.insert(Sprite::default()),
			unit_oval_sprite: es.sprites.insert(Sprite::default()),
			unit_oval_zoomed_out_sprite: es.sprites.insert(Sprite::default()),
			domestic_gold_icon: es.sprites.insert(Sprite::default()),
			slider_track_sprite: es.sprites.insert(Sprite::default()),
			list_bar_sprite: es.sprites.insert(Sprite::default()),
			worked_elsewhere_sprite: es.sprites.insert(Sprite::default()),
			foreign_trade_tab_sprite: es.sprites.insert(Sprite::default()),
			foreign_tab_sprite: es.sprites.insert(Sprite::default()),
			advisor_button_sprites: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			destroyed_city_sprites: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			exit_x_sprites: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			espionage_icons: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			plane_sprites: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			small_plane_sprites: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			movement_led_sprites: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			title_button_sprites: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			city_sprites: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			leader_pictures: (0..384)
				.map(|_| es.sprites.insert(Sprite::default()))
				.collect(),
			ui_colors_a: EditFieldStyle::INITIAL,
			ui_colors_b: EditFieldColors::default(),
			window_frame_initial: [None; 11],
			popup_border_bottom: es.sprites.insert(Sprite::default()),
			popup_border_bottom_left: es.sprites.insert(Sprite::default()),
			popup_border_bottom_right: es.sprites.insert(Sprite::default()),
			popup_border_left: es.sprites.insert(Sprite::default()),
			popup_border_right: es.sprites.insert(Sprite::default()),
			popup_border_top: es.sprites.insert(Sprite::default()),
			popup_border_top_left: es.sprites.insert(Sprite::default()),
			popup_border_top_right: es.sprites.insert(Sprite::default()),
			popup_border_centre_surface: es.surfaces.insert(Buffer::default()),
			progress_frame_background: es.surfaces.insert(Buffer::default()),
			control_style_backgrounds: std::array::from_fn(|_| {
				es.surfaces.insert(Buffer::default())
			}),
			progress_border_bottom: es.sprites.insert(Sprite::default()),
			progress_border_bottom_left: es.sprites.insert(Sprite::default()),
			progress_border_bottom_right: es.sprites.insert(Sprite::default()),
			progress_border_top: es.sprites.insert(Sprite::default()),
			progress_border_left: es.sprites.insert(Sprite::default()),
			progress_border_right: es.sprites.insert(Sprite::default()),
			progress_border_top_left: es.sprites.insert(Sprite::default()),
			progress_border_top_right: es.sprites.insert(Sprite::default()),
			control_border_bottoms: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			control_border_bottom_lefts: std::array::from_fn(|_| {
				es.sprites.insert(Sprite::default())
			}),
			control_border_bottom_rights: std::array::from_fn(|_| {
				es.sprites.insert(Sprite::default())
			}),
			control_border_lefts: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			control_border_rights: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			control_border_tops: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			control_border_top_lefts: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			control_border_top_rights: std::array::from_fn(|_| {
				es.sprites.insert(Sprite::default())
			}),
			stealth_target_popup: windows.make::<GamePopup>(es),
			telepad_popup: windows.make::<GamePopup>(es),
			popup: windows.make::<GamePopup>(es),
			demographics: windows.make::<Demographics>(es),
			governor: windows.make::<Governor>(es),
			histograph_view: windows.make::<HistographView>(es),
			palace_view: windows.make::<PalaceView>(es),
			tutorial_screen: TutorialScreen::zeroed(&mut windows, es),
			net_setup_window: windows.make::<NetSetupWindow>(es),
			scenario_list_biq: NameList::default(),
			scenario_list_bix: NameList::default(),
			scenario_list_bic: NameList::default(),
			scroll_bar_child: 0,
			combo_default_top_bar_sprites: [None; 3],
			combo_default_button_sprites: [None; 3],
			edit_group_default_selected_color: 0,
			file_browser_icons_destructed: 0,
			menu_bar_open: -1,
			menu_bar_hover_x: 0,
			menu_bar_hover_y: 0,
			menu_bar_defaults: [
				0xf7, 0xff, 7, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff,
			],
			menu_bar_colors: [0; 2],
			radio_list_defaults: RadioButtonDefaults {
				images: es.text_sprites.map(Some),
				sound: Some(civ3_base::literals::source::STR_MOUSEOVERLEFT),
			},
			focus_lost_writes: 0,
			focus_lost: None,
			bubble_window: None,
			engine_pump_mask: 0,
			mouse_confines_rect: UiRect::default(),
			mouse_confines_window: None,
			main_window: None,
			num_windows: 0,
			z_order: Box::new([None; 0x800 / 4]),
			bubble_rect: UiRect::default(),
			bubble_text: None,
			current_cursor_sprite: None,
			native_cursor_rect: None,
			current_cursor_x: 0,
			current_cursor_y: 0,
			current_cursor_width: 0,
			current_cursor_height: 0,
			cursor_dirty_rect: UiRect::default(),
			window_jgl_hook: Vtable::NONE,
			window_pending_surface: es.surfaces.insert(Buffer::default()),
			window_screen_surface: es.surfaces.insert(Buffer::default()),
			window_system: WindowSystemState::default(),
			modal_stack: [None; 4],
			co_modal_stack: [None; 4],
			window_frame_defaults: [None; 11],
			window_palette: None,
			num_parents: 0,
			parents: Box::new([None; 0x80]),
			multi_debug: windows.make::<MultiDebug>(es),
			auto_sound_defaults: AutoSoundDefaults::default(),
			window_resource_defaults: WindowResourceDefaults::default(),
			window_frame_settings: WindowFrameDefaults {
				background_color: 247,
				title_height: 24,
				title_colors: [-1, 1, 1],
				border: 8,
				bottom_border: -1,
				frame_light: 7,
				margin: 2,
			},
			popup_background_hook: None,
			text_flow: TextFlow::default(),
			turns_ended_unmoved: 0,
			turns_left_shown: 0,
			interface_frame: es.surface_frames.insert(SurfaceFrame::default()),
			input_tick_now: 0,
			input_blink_since: 0,
			goto_redrawn_x: -1,
			goto_redrawn_y: -1,
			debug_unit_type: 0,
			debug_unit_all: 0,
			debug_unit_experience: 1,
			menu_font: None,
			saved_hold_timer_vtable: 0,
			popup_forms: PopupForms::new(),
			research_menu: None,
			research_list: None,
			player_setup_screen: None,
			alpha_save: None,
			scenario_screen: None,
			player_setup_current: None,
			replay_city_tile_count: 0,
			remaster_button: Default::default(),
			start_rates_pending: 0,
			map_pan_drag: None,
			loaded_city_art: FixedString::new(),
			loaded_city_walls: FixedString::new(),
			loaded_city_destroyed: FixedString::new(),
			loaded_domestic_aux_icon: FixedString::new(),
			loaded_foreign_tabs: FixedString::new(),
			loaded_more_civs_button: FixedString::new(),
			loaded_espionage_icons: FixedString::new(),
			loaded_movement_leds: FixedString::new(),
			espionage_icons_file:
				crate::art::interface_art::source_literals::STR_CITY_ICONS_FILE_TEXT,
			citizen_heads_file:
				crate::art::scenario_art::source_literals::STR_CITIZEN_HEADS_FILE_TEXT,
			citizen_labels_file: crate::art::interface_art::source_literals::STR_MAIN_GUI_LABELS,
			text_flow_buffer: FixedString::new(),
			popup_depth: 0,
			popup_last_place: [0; 2],
			popup_cancelled: -1,
			popup_drawing: None,
			unit_art_sound_pan: 500,
			unit_art_sound_pitch: 120,
			unit_art_sound_flip: 0,
			timer_selected: None,
			legacy_network_manager: None,
			timer_ticks: Vec::new(),
			typed_keys: [0; 10],
			typed_keys_cursor: 0,
			window_last_key: 0,
			pointer_screen: PointerPosition::default(),
			current_cursor_hotspot: PointerPosition::default(),
			window_resize_cursor: 0,
			window_tooltip_color: 0xff,
			flip_callback: None,
			window_static_guards: 0,
			window_clear_table: 0,
			engine_start_flags: 0,
			engine_cursor_width: 0,
			engine_cursor_height: 0,
			engine_cursor_sprite: es.sprites.insert(Sprite::default()),
			engine_cursor_sprite_guard: 0,
			control_defaults: [2, 2],
			control_static_word: 0,
			menu_hover: [0; 2],
			menu_open: None,
			menu_keyboard: 0,
			file_browser_running: None,
			file_browser_run_writes: None,
			loaded_air_and_harbour: FixedString::new(),
			loaded_barracks_icon: FixedString::new(),
			loaded_buttons_final: FixedString::new(),
			loaded_cursor_pcx: FixedString::new(),
			loaded_exit_box_background: FixedString::new(),
			loaded_exit_box_states: FixedString::new(),
			loaded_exit_x: FixedString::new(),
			loaded_old_interface: FixedString::new(),
			loaded_popup_borders: FixedString::new(),
			loaded_progress_bar: FixedString::new(),
			loaded_pulldown_arrows: FixedString::new(),
			loaded_scroll: FixedString::new(),
			unused_popup_sprites: std::array::from_fn(|_| es.sprites.insert(Sprite::default())),
			finances_advisor: windows.make::<FinancesAdvisor>(es),
			soren_advisor: windows.make::<SorenAdvisor>(es),
			scenario_statics_destroyed: 0,
			scenario_statics_destroyed_2: 0,
			scenario_lists_destroyed: 0,
			conquests_scenario_list_made: 0,
			victory_status_count: 0,
			exit_destroyers: Vec::new(),
			gamespy_connected: 0,
			mp_lobby_hosting: 0,
			mp_lobby_host_pending: 0,
			mp_session_game_made: 0,
			mp_session_game: MpGame::default(),
			version_text: FixedString::new(),
			version_remark: FixedString::new(),
			sound_opened: 0,
			network_setup_reset_word: 0,
			mp_lock_held: 0,
			loaded_popup_background: FixedString::new(),
			loaded_title_background: FixedString::new(),
			loaded_title_buttons: FixedString::new(),
			loaded_title_alpha: FixedString::new(),
			loaded_ok_close_states: FixedString::new(),
			loaded_check_boxes: FixedString::new(),
			loaded_combo_topbar: FixedString::new(),
			loaded_combo_buttons: FixedString::new(),
			unread_spaceship_colors: [[0; 3]; 2],
			high_scores: Arena::new(),
			net: Box::new(NetworkState::new()),
			control_nodes: Arena::new(),
			menu_bars: Arena::new(),
			windows: Windows::new(),
		};
		ui.windows = windows;
		// What the original's initial values point at: the popups' borders,
		// which the popups' frame and a new window's frame start with.
		es.surface_frames[ui.popup_frame] = SurfaceFrame {
			corners: [
				Some(ui.popup_border_top_left),
				Some(ui.popup_border_top_right),
				Some(ui.popup_border_bottom_left),
				Some(ui.popup_border_bottom_right),
			],
			horizontal: [Some(ui.popup_border_top), Some(ui.popup_border_bottom)],
			vertical: [Some(ui.popup_border_left), Some(ui.popup_border_right)],
			background: Some(ui.popup_background_surface),
			key: 7,
		};
		es.surface_frames[ui.interface_frame] = SurfaceFrame {
			corners: [
				Some(ui.progress_border_top_left),
				Some(ui.progress_border_top_right),
				Some(ui.progress_border_bottom_left),
				Some(ui.progress_border_bottom_right),
			],
			horizontal: [
				Some(ui.progress_border_top),
				Some(ui.progress_border_bottom),
			],
			vertical: [
				Some(ui.progress_border_left),
				Some(ui.progress_border_right),
			],
			background: Some(ui.progress_frame_background),
			key: 0,
		};
		ui.window_frame_initial = [
			Some(ui.popup_border_top_left),
			Some(ui.popup_border_top_right),
			Some(ui.popup_border_bottom_left),
			Some(ui.popup_border_bottom_right),
			Some(ui.popup_border_top),
			Some(ui.popup_border_left),
			Some(ui.popup_border_right),
			Some(ui.popup_border_bottom),
			Some(ui.popup_border_top),
			Some(ui.popup_border_top_left),
			Some(ui.popup_border_top_right),
		];
		ui
	}
}

/// The initial `aerial_view_lots` (lot_table).
const LOT_TABLE: [i32; 0xa5c / 4] = [
	-8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8,
	-8, -8, 56, -7, 3, 74, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, 12, -7, -7, -7, -6, 2, -6,
	-8, -8, -8, -8, -8, -8, -8, -8, -8, 8, -7, -7, 0, -7, -7, -6, 1, -7, -8, -8, -8, -8, -8, -8,
	-8, -8, 41, -7, 48, -6, 78, 37, 50, -6, 55, -6, -8, -8, -8, -8, -8, -8, -8, -7, -7, 76, -6, -4,
	43, -7, -6, -7, 21, -6, -8, -8, -8, -8, -8, -8, -6, 5, 38, -7, -5, -7, -7, 25, 39, 59, -10, -8,
	-8, -8, -8, -8, -8, 4, -7, -6, 34, -5, 6, -6, -8, -8, -7, -9, -8, -8, -8, -8, -8, -8, -6, -6,
	54, -7, -5, 9, -6, -8, 49, -10, -8, -8, -8, -8, -8, -8, -8, -8, -6, -6, -7, -3, -6, -6, -8, -7,
	-8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, 44, -7, 75, -7,
	28, -6, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -6, -7, -7, -7, -7, -6, 57, -7, -8, -8, -8, -8,
	-8, -8, -8, -6, -6, -8, -8, 56, -7, 3, 74, -8, -8, 42, -7, -8, -8, -8, -8, -8, 10, -8, 12, -7,
	-7, -7, -6, 2, -6, -8, -7, -7, -8, -8, -8, -8, -8, -6, 8, -7, -7, 0, -7, -7, -6, 1, -7, -8, -6,
	-8, -8, -8, -8, 11, -7, 41, -7, 48, -6, 78, 37, 50, -6, 55, -6, -8, -6, -8, -8, -8, -7, -7, -7,
	-7, 76, -6, -4, 43, -7, -6, -7, 21, -6, -10, -8, -8, -8, -8, -6, -6, 5, 38, -7, -5, -7, -7, 25,
	39, 59, -10, -9, -8, -8, -8, -8, -8, 4, -7, -6, 34, -5, 6, -6, -8, -8, -7, -9, -8, -8, -8, -8,
	-8, -8, -6, -6, 54, -7, -5, 9, -6, -8, 49, -10, -8, -8, -8, -8, -8, -8, -8, -8, -6, -6, -7, -3,
	-6, -6, -8, -7, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -6, 66, 21, -6, 19, -6, -8, -8, -8,
	-8, -8, -8, -8, -8, -8, -6, 51, -6, -6, -6, -6, -6, 63, -6, -8, -8, -8, -8, -8, -8, -8, -8, -6,
	44, -7, 75, -7, 28, -6, 22, 65, 62, -7, -8, -8, -8, -6, -6, -6, -6, -7, -7, -7, -7, -6, 57, -7,
	46, -6, 20, -6, -8, 70, 15, -6, -6, -8, -8, 56, -7, 3, 74, -8, -8, 42, -7, -6, -6, -8, -6, -6,
	10, -8, 12, -7, -7, -7, -6, 2, 67, -8, -7, -7, 16, 64, -8, -8, -6, -6, 8, -7, -7, 0, -7, -7,
	-6, 1, -7, -8, -6, 14, 13, -8, 69, 11, -7, 41, -7, 48, -6, 78, 37, 50, -6, 55, -6, -8, -6, -10,
	-8, 21, -7, -7, -7, -7, 76, -6, -4, 43, -7, 68, -7, 21, -6, -10, -9, -9, -6, -6, 72, -6, 5, 38,
	-7, -5, -7, -7, 25, 39, 59, -10, -9, -10, -10, -8, -8, 73, 4, -7, -6, 34, -5, 6, -6, -8, -8,
	-7, -9, -8, -8, -8, -8, -8, -8, -6, 71, 54, -7, -5, 9, -6, -8, 49, -10, -8, -8, -8, -8, -8, -8,
	-8, -8, -6, -6, -7, -3, -6, -6, -8, -7, -8, -8, -8, -8, -8,
];

/// The initial `aerial_view_lot_layers` (lot_layers).
const LOT_LAYERS: [i32; 13 * 17] = [
	2, 2, 2, 2, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 2, 2, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 2, 2, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 2, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 2, 2, 2, 0, 3, 3, 1, 1, 1, 1, 3, 0, 0, 0, 0, 0, 0, 2, 2, 2, 3, 1, 1, 1, 1, 1, 1, 1,
	3, 0, 0, 0, 0, 0, 2, 2, 2, 3, 1, 1, 1, 1, 1, 1, 1, 1, 3, 0, 0, 0, 0, 2, 2, 2, 1, 1, 1, 1, 1, 1,
	1, 1, 1, 1, 3, 0, 0, 0, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 2, 2, 2, 1, 1, 1, 1,
	1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 2, 2, 2, 1, 1,
	1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 2, 2, 2, 3, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0,
];

/// The initial `aerial_view_corner_x` (grid_x).
const GRID_X: [i32; 14 * 18] = [
	-141, -102, -63, -24, 15, 54, 93, 132, 171, 210, 249, 288, 327, 366, 405, 444, 483, 522, -102,
	-63, -24, 15, 54, 93, 132, 171, 210, 249, 288, 327, 366, 405, 444, 483, 522, 561, -63, -24, 15,
	54, 93, 132, 171, 210, 249, 288, 327, 366, 405, 444, 483, 522, 561, 600, -24, 15, 54, 93, 132,
	171, 210, 249, 288, 327, 366, 405, 444, 483, 522, 561, 600, 639, 15, 54, 93, 132, 171, 210,
	249, 288, 327, 366, 405, 444, 483, 522, 561, 600, 639, 678, 54, 93, 132, 171, 210, 249, 288,
	327, 366, 405, 444, 483, 522, 561, 600, 639, 678, 717, 93, 132, 171, 210, 249, 288, 327, 366,
	405, 444, 483, 522, 561, 600, 639, 678, 717, 756, 132, 171, 210, 249, 288, 327, 366, 405, 444,
	483, 522, 561, 600, 639, 678, 717, 756, 795, 171, 210, 249, 288, 327, 366, 405, 444, 483, 522,
	561, 600, 639, 678, 717, 756, 795, 834, 210, 249, 288, 327, 366, 405, 444, 483, 522, 561, 600,
	639, 678, 717, 756, 795, 834, 873, 249, 288, 327, 366, 405, 444, 483, 522, 561, 600, 639, 678,
	717, 756, 795, 834, 873, 912, 288, 327, 366, 405, 444, 483, 522, 561, 600, 639, 678, 717, 756,
	795, 834, 873, 912, 951, 327, 366, 405, 444, 483, 522, 561, 600, 639, 678, 717, 756, 795, 834,
	873, 912, 951, 990, 366, 405, 444, 483, 522, 561, 600, 639, 678, 717, 756, 795, 834, 873, 912,
	951, 990, 1029,
];

/// The initial `aerial_view_corner_y` (grid_y).
const GRID_Y: [i32; 14 * 18] = [
	366, 351, 336, 321, 306, 291, 276, 261, 246, 231, 216, 201, 186, 171, 156, 141, 126, 111, 382,
	367, 352, 337, 322, 307, 292, 277, 262, 247, 232, 217, 202, 187, 172, 157, 142, 127, 398, 383,
	368, 353, 338, 323, 308, 293, 278, 263, 248, 233, 218, 203, 188, 173, 158, 143, 414, 399, 384,
	369, 354, 339, 324, 309, 294, 279, 264, 249, 234, 219, 204, 189, 174, 159, 430, 415, 400, 385,
	370, 355, 340, 325, 310, 295, 280, 265, 250, 235, 220, 205, 190, 175, 446, 431, 416, 401, 386,
	371, 356, 341, 326, 311, 296, 281, 266, 251, 236, 221, 206, 191, 462, 447, 432, 417, 402, 387,
	372, 357, 342, 327, 312, 297, 282, 267, 252, 237, 222, 207, 478, 463, 448, 433, 418, 403, 388,
	373, 358, 343, 328, 313, 298, 283, 268, 253, 238, 223, 494, 479, 464, 449, 434, 419, 404, 389,
	374, 359, 344, 329, 314, 299, 284, 269, 254, 239, 510, 495, 480, 465, 450, 435, 420, 405, 390,
	375, 360, 345, 330, 315, 300, 285, 270, 255, 526, 511, 496, 481, 466, 451, 436, 421, 406, 391,
	376, 361, 346, 331, 316, 301, 286, 271, 542, 527, 512, 497, 482, 467, 452, 437, 422, 407, 392,
	377, 362, 347, 332, 317, 302, 287, 558, 543, 528, 513, 498, 483, 468, 453, 438, 423, 408, 393,
	378, 363, 348, 333, 318, 303, 574, 559, 544, 529, 514, 499, 484, 469, 454, 439, 424, 409, 394,
	439, 364, 349, 334, 319,
];

/// The initial `aerial_view_art_shapes` (art_shapes).
const ART_SHAPES: [i32; 0x13c / 4] = [
	2, 1, 0, 0, 1, 0, 0, -1, -1, 0, 0, 4, 4, 0, 0, 0, 0, -1, -1, 0, 0, 0, 0, -1, -1, -1, -1, -1, 0,
	-1, -1, -1, -1, -1, 5, -1, -1, 0, 1, 0, 0, 4, 4, 4, 4, -1, 0, -1, 0, 3, 0, 0, 0, 3, 0, 3, 4, 1,
	-1, 3, -1, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 4, 0,
];
