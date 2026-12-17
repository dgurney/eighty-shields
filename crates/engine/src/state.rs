//! The engine's state shared across files and layers.

use civ3_base::crt::Rand;
use civ3_base::literals::Text;
use civ3_base::{Arena, Fields, FixedString};
use civ3_jgl::graphsy::JglSystemRef;
use civ3_jgl::state::JglState;

use crate::animation::{Animation, UnitArtInfoDisplays, UnitArtPalettes, UnitTypeArt};
use crate::arena::{Arena as MemoryArena, ArenaRef};
use crate::arena_list::ArenaListNode;
use crate::audio::{Sound, SoundDevice, SoundMember, SoundMembers, SoundRef};
use crate::drawing::{Font, FontRef, GlSystem};
use crate::files::{AssetIndexes, MappedFile, StringPool, TextIndex, TextReader};
use crate::flc::{
	ByteAt, Civ3Palette, Civ3PaletteRef, FlicAnim, PaletteList, PaletteListItem, Sprite, SpriteRef,
};
use crate::frame::{SurfaceFrame, SurfaceFrameRef};
use crate::image_strings;
use crate::list_template::ListNode;
use crate::pcx::Buffer;
use crate::snippets::{SnippetChoice, SnippetLink, SnippetList};
use crate::ui::name_list::{NameItem, PictureItem};
use crate::unit_art::UnitArt;

/// A button's art as a new button takes it: its states' fills, then its
/// nine frame pieces' sprites by state (Button's state_fills and
/// piece_sprites).
#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
#[save(none)]
pub struct ButtonArt {
	#[hash(skip)]
	pub state_fills: [Option<SurfaceFrameRef>; 3],
	#[hash(skip)]
	pub piece_sprites: [[Option<SpriteRef>; 3]; 9],
}

/// The DirectDraw objects the engine's end releases, which nothing makes:
/// no pointer to one is ever set.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum DirectDraw {}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum DirectDrawSurface {}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum DirectDrawClipper {}

/// The engine's globals, each named after its original symbol, zero before
/// the game starts but for the original's initialized.data; the start-up
/// constructs its members where the original does. The window system's
/// members are the interface's.
///
/// The objects the engine allocates and points to are values of its
/// arenas, and so are the objects at fixed places that something points to
/// (the primary, secondary and static palettes, the global font and sprite,
/// the check box and text sprites): those fields hold their handles, made
/// with the state. jgl's state is the engine's, as the rules reach jgl only
/// through the engine.
#[derive(Debug)]
pub struct EngineState {
	pub text_param_links: [SnippetLink; 10],
	pub text_param_lists: [SnippetList; 10],
	pub text_param_default_gender: i32,
	pub text_param_default_plural: i32,
	pub language: u32,
	pub text_reader: TextReader,
	pub text_buffer: StringPool,
	pub temp_str: Box<FixedString<0x1000>>,
	pub default_palette: Option<Civ3PaletteRef>,
	pub default_font: Option<FontRef>,
	pub buffer_resizing: u32,
	pub palette_primary: Civ3PaletteRef,
	pub palette_list: PaletteList,
	pub wave_device: SoundDevice,
	pub midi_device: SoundDevice,
	pub wave_in_device: SoundDevice,
	/// The graphics object (`the_jgl`).
	pub jgl: Option<JglSystemRef>,
	pub color_key: u32,
	pub font_global: FontRef,
	pub key_swallowed: u8,
	pub object_arena: Option<ArenaRef>,
	pub opengl_renderer: GlSystem,
	pub sprite_temporary_surface: Box<Buffer>,
	pub text_back_color: u32,
	pub unit_art_mirror: [u32; 8],
	pub unit_art_palettes: Option<Box<UnitArtPalettes>>,
	pub unit_art_info_displays: Option<Box<UnitArtInfoDisplays>>,
	/// Where the preferences' values are read and parsed: a place in the
	/// global text reader's line, whose buffer the original's pointer is
	/// set to (`prefs_line_cursor_init`) and moves through.
	pub prefs_line_cursor: Option<ByteAt>,
	pub button_art: ButtonArt,
	pub last_text_x: u32,
	pub scroll_bar_width: i32,
	pub unit_art_actions: [i32; 19 * 9],
	pub unit_art_directions: [i32; 19 * 9],
	pub resource_shade: Option<Vec<u16>>,
	pub unit_art: UnitArt,
	pub engine_check_box_sprites: [SpriteRef; 3],
	pub text_sprites: [SpriteRef; 3],
	pub animation_kind_names: [Text; 19],
	pub script_keywords: [Text; 24],
	pub bic_in_tmp_name: Text,
	pub bic_out_tmp_name: Text,
	pub labels_file: Text,
	pub script_file: Text,
	pub entered_text: Box<[FixedString<0x1000>; 10]>,
	pub static_palette: Civ3PaletteRef,
	pub text_palette: Option<Civ3PaletteRef>,
	pub instance_mutex: u32,
	/// The `Yumbo` preference sets `bYumbo` only for 0x38b. Nothing reads it.
	pub yumbo: u8,
	/// `CGameObj::MaxRamp` and `CGameObj::RampInc` are initialized together.
	pub unit_art_max_ramp: u32,
	pub unit_art_ramp_increment: u32,
	/// The C runtime's rand state (`holdrand`, the game thread's), which
	/// the engine and the rules draw from; jgl keeps a seed of its own.
	pub rand: Rand,
	/// The static objects' destructors that their start-up registered (the
	/// C runtime's atexit), which the game runs, the last registered first,
	/// before `civ3_core::lifetime::exit`: they need the engine's state.
	pub exit_destructors: Vec<fn(&mut EngineState)>,

	// `crate::engine_statics`'s.
	pub sprite_temporary_destructed: u8,
	pub unread_dword: u32,
	pub screen_bits: u32,
	pub direct_draw: Option<DirectDraw>,
	pub direct_draw_surface: Option<DirectDrawSurface>,
	pub direct_draw_clipper: Option<DirectDrawClipper>,
	pub file_window_title: Option<Vec<u8>>,
	// `crate::files`'s.
	pub search_paths: Box<[u8; 0x400]>,
	// `crate::graphics::engine_check_box_sprites`'s.
	pub engine_check_box_sprite_destructed: u8,
	// `crate::audio`'s: the loaded sounds' list.
	pub sound_first: Option<SoundRef>,
	pub sound_last: Option<SoundRef>,
	pub sound_initialized: u32,
	pub sound_module: u32,
	// `crate::audio_boot`'s, with no original address: whether the wave
	// manager is constructed.
	pub wave_device_live: bool,
	// `crate::graphics::palette_list`'s.
	pub palette_secondary: Civ3PaletteRef,
	pub palette_list_destroyed: u8,
	pub sprite_global: SpriteRef,
	pub sprite_global_destroyed: u8,
	// `crate::graphics::drawing_helpers`'s.
	pub legacy_font_default: Option<FontRef>,
	// `crate::graphics::snippet_sprites`'s.
	pub text_sprite_destructed: u8,
	// `crate::graphics::flc`'s.
	pub flic_last_public_palette: Option<Civ3PaletteRef>,
	// `crate::graphics::snippets`'s: the parameters and their saved copies.
	// Save and restore copy all 20 numbers from `text_param_saved_numbers`
	// (0x0061bb80 and 0x0061bc10); the last ten overlap the start of
	// `text_param_saved_links`, which each routine copies later.
	pub text_param_numbers: [i32; 20],
	pub text_param_colors: [u32; 10],
	pub text_param_plurals: [u32; 10],
	pub text_param_choices: [SnippetChoice; 10],
	pub text_param_saved_strings: Box<[FixedString<0x1000>; 10]>,
	pub text_param_saved_genders: [u32; 10],
	pub text_param_saved_numbers: [i32; 20],
	pub text_param_saved_plurals: [u32; 10],
	pub text_param_saved_choices: [SnippetChoice; 10],
	pub text_param_saved_links: [SnippetLink; 10],
	pub text_param_saved_gender: i32,
	pub text_param_saved_plural: i32,
	// `crate::graphics::surface`'s.
	pub surface_markup: u32,
	pub buffer_last_public_palette: Option<Civ3PaletteRef>,
	// `crate::timer`'s.
	pub timer_system_users: u32,
	// `crate::text::text_fields`'s (the labels' count and path follow the
	// labels' load to the rules).
	/// A place in the global text reader's field buffer, which
	/// `prefs_field_start_init` points it to.
	pub prefs_field_start: Option<ByteAt>,
	pub text_indexes: [TextIndex; 4],
	/// Host indexes shared by readers during one load or turn.
	pub asset_indexes: Option<AssetIndexes>,
	/// With no original address: whether the text buffer is constructed.
	pub text_buffer_live: bool,
	/// With no original address: whether the text indexes are constructed.
	pub text_indexes_live: bool,
	// `crate::ui::map::regions`'s.
	pub hot_spots_moving: u32,

	/// jgl.dll's state.
	pub jgl_state: Box<JglState>,
	/// The memory arenas that objects and lists keep pointers to.
	pub arenas: Arena<MemoryArena>,
	pub palettes: Arena<Civ3Palette>,
	pub sprites: Arena<Sprite>,
	pub flcs: Arena<FlicAnim>,
	pub fonts: Arena<Font>,
	pub sounds: Arena<Sound>,
	pub sound_members: Arena<SoundMember>,
	pub(crate) channel_members: SoundMembers,
	pub mapped_files: Arena<MappedFile>,
	pub unit_type_arts: Arena<UnitTypeArt>,
	/// The nodes of unit art's lists of arts.
	pub unit_art_nodes: Arena<ListNode<UnitTypeArt>>,
	/// The engine's surfaces made on the heap.
	pub surfaces: Arena<Buffer>,
	/// The animations made in a frame that the animator lists while the
	/// frame runs (a strike's battle effects).
	pub animations: Arena<Animation>,
	pub surface_frames: Arena<SurfaceFrame>,
	pub palette_nodes: Arena<ArenaListNode<PaletteListItem>>,
	pub palette_items: Arena<PaletteListItem>,
	pub name_nodes: Arena<ArenaListNode<NameItem>>,
	pub name_items: Arena<NameItem>,
	pub picture_nodes: Arena<ArenaListNode<PictureItem>>,
	pub picture_items: Arena<PictureItem>,
}

impl EngineState {
	/// The state before the game starts: its globals zero but for the
	/// original's initialized.data, and the objects at fixed places in
	/// their arenas, zero, for their static constructors to construct.
	pub fn new() -> Self {
		let mut palettes = Arena::new();
		let palette_primary = palettes.insert(Civ3Palette::default());
		let static_palette = palettes.insert(Civ3Palette::default());
		let palette_secondary = palettes.insert(Civ3Palette::default());
		let mut fonts = Arena::new();
		let font_global = fonts.insert(Font::default());
		let mut sprites = Arena::new();
		let engine_check_box_sprites = std::array::from_fn(|_| sprites.insert(Sprite::default()));
		let text_sprites = std::array::from_fn(|_| sprites.insert(Sprite::default()));
		let sprite_global = sprites.insert(Sprite::default());
		Self {
			text_param_links: [SnippetLink::default(); 10],
			text_param_lists: [SnippetList::default(); 10],
			text_param_default_gender: 0,
			text_param_default_plural: 0,
			language: 0,
			text_reader: TextReader::default(),
			text_buffer: StringPool::default(),
			temp_str: Box::new(FixedString::new()),
			default_palette: None,
			default_font: None,
			buffer_resizing: 0,
			palette_primary,
			palette_list: PaletteList::default(),
			wave_device: SoundDevice::default(),
			midi_device: SoundDevice::default(),
			wave_in_device: SoundDevice::default(),
			jgl: None,
			color_key: 0xff,
			font_global,
			key_swallowed: 0,
			object_arena: None,
			opengl_renderer: GlSystem::default(),
			sprite_temporary_surface: Box::default(),
			text_back_color: 0xff,
			unit_art_mirror: [0; 8],
			unit_art_palettes: None,
			unit_art_info_displays: None,
			prefs_line_cursor: None,
			button_art: ButtonArt::default(),
			last_text_x: 0,
			scroll_bar_width: 0,
			unit_art_actions: [0; 19 * 9],
			unit_art_directions: [0; 19 * 9],
			resource_shade: None,
			unit_art: UnitArt::default(),
			engine_check_box_sprites,
			text_sprites,
			animation_kind_names: image_strings::ANIMATION_KIND_NAMES,
			script_keywords: image_strings::SCRIPT_KEYWORDS,
			bic_in_tmp_name: image_strings::STR_BIC_IN_TMP_NAME_TEXT,
			bic_out_tmp_name: image_strings::STR_BIC_OUT_TMP_NAME_TEXT,
			labels_file: image_strings::STR_LABELS_FILE_TEXT,
			script_file: image_strings::STR_SCRIPT_FILE_TEXT,
			entered_text: Box::new(std::array::from_fn(|_| FixedString::new())),
			static_palette,
			text_palette: None,
			instance_mutex: 0,
			yumbo: 0,
			unit_art_max_ramp: 0,
			unit_art_ramp_increment: 0,
			rand: Rand::new(),
			exit_destructors: Vec::new(),
			sprite_temporary_destructed: 0,
			unread_dword: 0,
			screen_bits: 0,
			direct_draw: None,
			direct_draw_surface: None,
			direct_draw_clipper: None,
			file_window_title: None,
			search_paths: Box::new([0; 0x400]),
			engine_check_box_sprite_destructed: 0,
			sound_first: None,
			sound_last: None,
			sound_initialized: 0,
			sound_module: 0,
			wave_device_live: false,
			palette_secondary,
			palette_list_destroyed: 0,
			sprite_global,
			sprite_global_destroyed: 0,
			legacy_font_default: None,
			text_sprite_destructed: 0,
			flic_last_public_palette: None,
			text_param_numbers: [0; 20],
			text_param_colors: [0; 10],
			text_param_plurals: [0; 10],
			text_param_choices: [SnippetChoice::default(); 10],
			text_param_saved_strings: Box::new(std::array::from_fn(|_| FixedString::new())),
			text_param_saved_genders: [0; 10],
			text_param_saved_numbers: [0; 20],
			text_param_saved_plurals: [0; 10],
			text_param_saved_choices: [SnippetChoice::default(); 10],
			text_param_saved_links: [SnippetLink::default(); 10],
			text_param_saved_gender: 0,
			text_param_saved_plural: 0,
			surface_markup: 1,
			buffer_last_public_palette: None,
			timer_system_users: 0,
			prefs_field_start: None,
			text_indexes: std::array::from_fn(|_| TextIndex::default()),
			asset_indexes: None,
			text_buffer_live: false,
			text_indexes_live: false,
			hot_spots_moving: 0,
			jgl_state: Box::default(),
			arenas: Arena::new(),
			palettes,
			sprites,
			flcs: Arena::new(),
			fonts,
			sounds: Arena::new(),
			sound_members: Arena::new(),
			channel_members: SoundMembers::default(),
			mapped_files: Arena::new(),
			unit_type_arts: Arena::new(),
			unit_art_nodes: Arena::new(),
			surfaces: Arena::new(),
			animations: Arena::new(),
			surface_frames: Arena::new(),
			palette_nodes: Arena::new(),
			palette_items: Arena::new(),
			name_nodes: Arena::new(),
			name_items: Arena::new(),
			picture_nodes: Arena::new(),
			picture_items: Arena::new(),
		}
	}

	/// `text` appended to `temp_str`.
	pub fn temp_append(&mut self, text: &[u8]) {
		self.temp_str.append(text);
	}

	/// `destructor` registered for the game's exit: 0, as atexit answers.
	pub fn on_exit(&mut self, destructor: fn(&mut EngineState)) {
		self.exit_destructors.push(destructor);
	}

	/// The registered destructors run, the last registered first.
	pub fn run_exit_destructors(&mut self) {
		while let Some(destructor) = self.exit_destructors.pop() {
			destructor(self);
		}
	}

	/// The graphics object as the window code calls it.
	pub fn window_graphics(&self) -> Option<JglSystemRef> {
		self.jgl
	}
}

impl Default for EngineState {
	fn default() -> Self {
		Self::new()
	}
}
