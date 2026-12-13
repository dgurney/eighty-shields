//! jgl's objects' classes, and the methods called through their vtables,
//! each the function its vtable's slot holds. A class's identity is its
//! `vtable` field. Where a base class's vtable holds other functions than
//! its one derived class's (graphsy's and the font's bases, whose slots
//! trap), the base's slots are functions of their own, which the object's
//! vtable picks while it is the base's.

use civ3_base::diagnostics::{vtable_dropped_trap, vtable_purecall_trap};

use crate::font::{FontHolderId, GsFont, JglFont, JglFontRef};
use crate::graphsy::{self, EventSink, GraphSystem, GrowingArray, JglSystem, JglSystemRef, Mode};
use crate::object::{GsObject, Holders, ObjectRef};
use crate::palette::{JglPalette, JglPaletteRef, PaletteHolder, PaletteHolderId};
use crate::rect::Rect;
use crate::sprite::{JglSprite, JglSpriteRef, SpriteHolderId};
use crate::state::JglState;
use crate::surface::{EngineBuffer, EngineBufferId, JglBuffer, JglBufferRef, PixelAt};

impl GsObject {
	/// The object deleted and freed through slot 0 of its vtable, its scalar
	/// deleting destructor: its class's, its holder found through `holders`.
	/// jgl::gs_object_vtable's own slot 0, which no object keeps, the
	/// original's tables drop.
	pub fn delete(jgl: &mut JglState, holders: &mut dyn Holders, object: ObjectRef) {
		match object {
			ObjectRef::Surface(surface) => {
				let holder = jgl.surfaces.get(surface).and_then(|s| s.holder);
				let holder = holder.and_then(|id| holders.engine_surface(id));
				JglBuffer::delete(jgl, surface, holder);
			}
			ObjectRef::Sprite(sprite) => {
				let holder = jgl.sprites.get(sprite).and_then(|s| s.holder);
				let holder = holder.and_then(|id| holders.sprite_holder(id));
				JglSprite::delete(jgl, sprite, holder);
			}
			ObjectRef::Palette(palette) => {
				let holder = jgl.palettes.get(palette).and_then(|p| p.holder);
				let holder = holder.and_then(|id| holders.palette_holder(id));
				JglPalette::delete(jgl, palette, holder);
			}
			ObjectRef::Font(font) => {
				let holder = jgl.fonts.get(font).and_then(|f| f.holder);
				let holder = holder.and_then(|id| holders.font_holder(id));
				JglFont::delete(jgl, font, holder);
			}
		}
	}
}

/// jgl::jgl_buffer_vtable.
impl JglBuffer {
	pub fn init(
		jgl: &mut JglState,
		surface: JglBufferRef,
		width: u32,
		height: u32,
		bits: u32,
		_flags: u32,
	) -> u32 {
		Self::do_init(jgl, surface, width as i32, height as i32, bits as i32)
	}

	pub fn get_data_16_at(&mut self, x: i32, y: i32) -> Option<PixelAt> {
		self.get_data_8_at(x, y)
	}

	pub fn get_data_16(&mut self) -> Option<PixelAt> {
		self.get_data_8()
	}

	pub fn release_data(&mut self, count: u32) -> u32 {
		self.do_release_data(count as i32) as u32
	}

	pub fn release_hdc(&mut self, count: u32) -> u32 {
		self.do_release_hdc(count as i32) as u32
	}

	pub fn copy_mask(
		jgl: &mut JglState,
		surface: JglBufferRef,
		onto: JglBufferRef,
		x: u32,
		y: u32,
		to_x: u32,
		to_y: u32,
		width: u32,
		height: u32,
		key: u32,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		Self::draw_behind(
			jgl,
			surface,
			onto,
			x as i32,
			y as i32,
			to_x as i32,
			to_y as i32,
			width as i32,
			height as i32,
			key,
			global,
		)
	}

	pub fn draw(
		jgl: &mut JglState,
		surface: JglBufferRef,
		onto: Option<JglBufferRef>,
		x: u32,
		y: u32,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		Self::do_draw(jgl, surface, onto, x as i32, y as i32, global)
	}

	pub fn draw_mono(&mut self, _x: u32, _y: u32, _colour: u32) -> u32 {
		graphsy::unsupported_buffer_draw()
	}

	pub fn draw_dest(&mut self, _x: u32, _y: u32, _table: u32) -> u32 {
		graphsy::unsupported_buffer_draw()
	}

	pub fn draw_multi_table_dest_16(&mut self, _x: u32, _y: u32, _table: u32) -> u32 {
		graphsy::unsupported_buffer_draw()
	}

	pub fn draw_multi_table_dest_8(&mut self, _x: u32, _y: u32, _table: u32) -> u32 {
		graphsy::unsupported_buffer_draw()
	}

	/// `font` is what the holder's font pointer (`Font**`) holds.
	pub fn select_font(jgl: &mut JglState, surface: JglBufferRef, font: Option<JglFontRef>) {
		Self::do_select_font(jgl, surface, font);
	}

	pub fn deselect_font(&mut self) {
		self.do_deselect_font();
	}

	pub fn set_text_index(&mut self, index: u32) {
		self.text_index(index as u16);
	}

	pub fn set_text_rgb(&mut self, red: u32, green: u32, blue: u32) {
		self.text_rgb(red as u8, green as u8, blue as u8);
	}

	pub fn write_text(&mut self, x: u32, y: u32, text: &[u8], length: u32) {
		self.do_write_text(x as i32, y as i32, text, length as i32);
	}
}

/// jgl::jgl_sprite_vtable. `global` is the global palette holder
/// (`JglState::global_palette_holder`), resolved by the caller.
impl JglSprite {
	pub fn copy_from(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		from: Option<JglSpriteRef>,
	) -> Option<JglSpriteRef> {
		Self::copy(jgl, sprite, from)
	}

	/// The palette set; the original returns it.
	pub fn set_palette(&mut self, palette: Option<JglPaletteRef>) -> Option<JglPaletteRef> {
		self.do_set_palette(palette)
	}

	pub fn palette(&self) -> Option<JglPaletteRef> {
		self.do_get_palette()
	}

	pub fn set_seethru(&mut self, key: u32) {
		self.do_set_seethru(key as i32);
	}

	/// After its pixels were used, which does nothing: 0.
	pub fn release_data(&mut self, _flag: u32) -> u32 {
		0
	}

	pub fn color_depth(&self) -> u32 {
		self.do_color_depth() as u32
	}

	pub fn pitch(&self) -> u32 {
		self.do_pitch() as u32
	}

	pub fn width(&self) -> u32 {
		self.do_width() as u32
	}

	pub fn height(&self) -> u32 {
		self.do_height() as u32
	}

	pub fn draw(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		surface: Option<JglBufferRef>,
		x: u32,
		y: u32,
		palette: Option<JglPaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		Self::do_draw(jgl, sprite, surface, x as i32, y as i32, palette, global)
	}

	pub fn draw_antialiased(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		alpha: Option<JglSpriteRef>,
		under: Option<JglBufferRef>,
		onto: Option<JglBufferRef>,
		x: u32,
		y: u32,
		palette: Option<JglPaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		Self::do_draw_antialiased(
			jgl, sprite, alpha, under, onto, x as i32, y as i32, palette, global,
		)
	}

	pub fn draw_with_alpha(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		mask: Option<JglSpriteRef>,
		surface: Option<JglBufferRef>,
		x: u32,
		y: u32,
		palette: Option<JglPaletteRef>,
	) -> u32 {
		Self::do_draw_with_alpha(jgl, sprite, mask, surface, x as i32, y as i32, palette)
	}

	pub fn draw_254(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		surface: Option<JglBufferRef>,
		x: u32,
		y: u32,
		palette: Option<JglPaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		Self::do_draw_254(jgl, sprite, surface, x as i32, y as i32, palette, global)
	}

	pub fn draw_mono(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		surface: Option<JglBufferRef>,
		x: u32,
		y: u32,
		colour: u32,
		palette: Option<JglPaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		Self::do_draw_mono(
			jgl,
			sprite,
			surface,
			x as i32,
			y as i32,
			colour as i32,
			palette,
			global,
		)
	}

	pub fn draw_multi_table_dest(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		surface: Option<JglBufferRef>,
		x: u32,
		y: u32,
		table: &[u16],
		palette: Option<JglPaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		Self::do_draw_multi_table_dest(
			jgl, sprite, surface, x as i32, y as i32, table, palette, global,
		)
	}

	/// Its table is the shaded draw's, of 16-bit entries, which the exe
	/// declares as bytes.
	pub fn draw_16_shadows(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		surface: Option<JglBufferRef>,
		x: u32,
		y: u32,
		table: &[u16],
		palette: Option<JglPaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		Self::do_draw_16_shadows(
			jgl, sprite, surface, x as i32, y as i32, table, palette, global,
		)
	}

	pub fn draw_civ3_units_scaled(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		under: Option<JglBufferRef>,
		onto: Option<JglBufferRef>,
		x: u32,
		y: u32,
		scale_x: u32,
		scale_y: u32,
		unit: u32,
		shades: &[u16],
		palette: Option<JglPaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		Self::do_draw_civ3_units_scaled(
			jgl,
			sprite,
			under,
			onto,
			x as i32,
			y as i32,
			scale_x as i32,
			scale_y as i32,
			unit as i32,
			shades,
			palette,
			global,
		)
	}

	pub fn draw_civ3_units(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		under: Option<JglBufferRef>,
		onto: Option<JglBufferRef>,
		x: u32,
		y: u32,
		shades: &[u16],
		palette: Option<JglPaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		Self::do_draw_civ3_units(
			jgl, sprite, under, onto, x as i32, y as i32, shades, palette, global,
		)
	}

	/// Slot 0x94: the translucent draw.
	pub fn draw_translucent(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		surface: Option<JglBufferRef>,
		x: u32,
		y: u32,
		level_bits: u32,
		palette: Option<JglPaletteRef>,
		skip_last_eight: u32,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		Self::do_draw_translucent(
			jgl,
			sprite,
			surface,
			x as i32,
			y as i32,
			level_bits,
			palette,
			skip_last_eight as u8 != 0,
			global,
		)
	}
}

/// jgl::jgl_palette_vtable.
impl JglPalette {
	pub fn init(&mut self) {
		self.do_init();
	}

	pub fn set(jgl: &mut JglState, _palette: JglPaletteRef) {
		Self::do_set(jgl);
	}

	pub fn get_entries(&self, out: &mut [u8], first: u32, count: u32) {
		self.do_get_entries(out, first, count as i32);
	}

	pub fn set_entries(&mut self, input: &[u8], first: u32, count: u32) {
		self.do_set_entries(input, first, count as i32);
	}
}

/// jgl::jgl_font_vtable (its slots 0x04 to 0x0c are `font`'s init_from_file,
/// init and close), and the object base's
/// jgl::jgl_font_object_vtable.
impl JglFont {
	pub fn width(jgl: &mut JglState, font: JglFontRef, text: &[u8], length: u32) -> u32 {
		Self::do_width(jgl, font, text, length) as u32
	}
}

/// gs_font_vtable's slots, which the original's tables drop or thunk to
/// graphsy's shared methods: the font's while it is constructed or
/// destroyed.
impl GsFont {
	pub fn delete_font() -> ! {
		vtable_dropped_trap("jgl::gs_font_vtable", 0x0, "interface_vtables")
	}

	pub fn init_from_file(_size: u32, _style: u32) -> u32 {
		graphsy::unsupported_buffer_draw()
	}

	pub fn init() -> ! {
		vtable_dropped_trap("jgl::gs_font_vtable", 0x8, "interface_vtables")
	}

	pub fn close() -> ! {
		vtable_dropped_trap("jgl::gs_font_vtable", 0xc, "interface_vtables")
	}

	pub fn width() -> ! {
		vtable_dropped_trap("jgl::gs_font_vtable", 0x10, "interface_vtables")
	}
}

/// jgl::jgl_system_vtable, whose slots are graphsy's while its vtable is its
/// own; its base's (graph_system_vtable) while it is the base's.
impl JglSystem {
	pub fn close_app(sink: &mut dyn EventSink, graphsy: JglSystemRef) {
		Self::do_close_app(sink, graphsy);
	}

	pub fn set_window_pos(sink: &mut dyn EventSink, x: u32, y: u32, width: u32, height: u32) {
		Self::do_set_window_pos(sink, x as i32, y as i32, width as i32, height as i32);
	}

	pub fn get_cursor_pos(sink: &mut dyn EventSink, x: &mut i32, y: &mut i32) {
		(*x, *y) = Self::cursor_pos(sink);
	}

	pub fn init_display_with_refresh(
		sink: &mut dyn EventSink,
		graphsy: JglSystemRef,
		width: u32,
		height: u32,
		bits: u32,
		keep: u32,
		wanted: u32,
	) -> u32 {
		Self::do_init_display_with_refresh(
			sink,
			graphsy,
			width as i32,
			height as i32,
			bits as i32,
			keep as u8 != 0,
			wanted as i32,
		)
	}

	pub fn display_modes(jgl: &mut JglState) -> &GrowingArray<Mode> {
		Self::do_display_modes(jgl)
	}

	pub fn set_temporary_resolution(&mut self, width: i32, height: i32) -> u32 {
		self.do_set_temporary_resolution(width as u32, height as u32)
	}

	/// Slot 0x74: a font made of the holder whose font pointer (`Font**`)
	/// `holder` names.
	pub fn get_font_data(jgl: &mut JglState, holder: Option<FontHolderId>) -> Option<JglFontRef> {
		Self::allocate_font_data(jgl, holder)
	}

	pub fn get_palette_data(
		jgl: &mut JglState,
		holder: Option<PaletteHolderId>,
	) -> Option<JglPaletteRef> {
		Self::allocate_palette_data(jgl, holder)
	}

	pub fn get_buffer_data(
		jgl: &mut JglState,
		holder: Option<EngineBufferId>,
		_flags: u32,
	) -> Option<JglBufferRef> {
		Self::allocate_buffer_data(jgl, holder)
	}

	pub fn get_sprite_data(
		jgl: &mut JglState,
		holder: Option<SpriteHolderId>,
		_flags: u32,
	) -> Option<JglSpriteRef> {
		Self::allocate_sprite_data(jgl, holder)
	}

	pub fn delete_font_data(
		jgl: &mut JglState,
		holders: &mut dyn Holders,
		font: Option<JglFontRef>,
	) {
		Self::delete_graphics_object(jgl, holders, font.map(ObjectRef::Font));
	}

	pub fn delete_buffer_data(
		jgl: &mut JglState,
		holders: &mut dyn Holders,
		surface: Option<JglBufferRef>,
	) {
		Self::delete_graphics_object(jgl, holders, surface.map(ObjectRef::Surface));
	}

	pub fn delete_palette_data(
		jgl: &mut JglState,
		holders: &mut dyn Holders,
		palette: Option<JglPaletteRef>,
	) {
		Self::delete_graphics_object(jgl, holders, palette.map(ObjectRef::Palette));
	}

	pub fn delete_sprite_data(
		jgl: &mut JglState,
		holders: &mut dyn Holders,
		sprite: Option<JglSpriteRef>,
	) {
		Self::delete_graphics_object(jgl, holders, sprite.map(ObjectRef::Sprite));
	}

	pub fn set_sprite_scale(jgl: &mut JglState, x: u32, y: u32, unit: u32) -> u32 {
		Self::scale_set(jgl, x as i32, y as i32, unit as i32) as u32
	}

	pub fn get_sprite_scale(jgl: &JglState, x: &mut u32, y: &mut u32, unit: &mut u32) {
		let (sx, sy, su) = Self::scale(jgl);
		(*x, *y, *unit) = (sx as u32, sy as u32, su as u32);
	}

	pub fn flip(
		jgl: &mut JglState,
		rect: Option<&Rect>,
		screen: &mut dyn EngineBuffer,
		global: Option<&mut dyn PaletteHolder>,
	) {
		Self::do_flip(jgl, rect, screen, global);
	}

	pub fn screen_width(&self) -> u32 {
		self.do_screen_width() as u32
	}

	pub fn screen_height(&self) -> u32 {
		self.do_screen_height() as u32
	}

	pub fn screen_mask(&self) -> u32 {
		0
	}

	pub fn close_font_system(jgl: &mut JglState) {
		graphsy::close_font_dc(jgl);
	}

	pub fn flush_keyboard(sink: &mut dyn EventSink) {
		Self::do_flush_keyboard(sink);
	}

	pub fn flush_mouse(sink: &mut dyn EventSink) {
		Self::do_flush_mouse(sink);
	}
}

/// graph_system_vtable's slots: pure (`_purecall`), dropped by the
/// original's tables, or thunks to graphsy's shared methods.
impl GraphSystem {
	fn pure(slot: u32) -> ! {
		vtable_purecall_trap("jgl::graph_system_vtable", slot, "_purecall")
	}

	pub fn delete_object() -> ! {
		vtable_dropped_trap("jgl::graph_system_vtable", 0x0, "interface_vtables")
	}

	pub fn init_app() -> ! {
		Self::pure(0x4)
	}

	pub fn close_app() -> ! {
		Self::pure(0x8)
	}

	pub fn cleanup_system() -> ! {
		Self::pure(0xc)
	}

	pub fn show_app() -> ! {
		Self::pure(0x10)
	}

	pub fn window_handle() -> u32 {
		0
	}

	pub fn app_instance() -> u32 {
		0
	}

	pub fn set_window_pos() -> ! {
		vtable_dropped_trap("jgl::graph_system_vtable", 0x28, "interface_vtables")
	}

	pub fn get_cursor_pos() -> ! {
		Self::pure(0x2c)
	}

	pub fn invalidate_rect() -> ! {
		Self::pure(0x30)
	}

	pub fn window_rect() -> ! {
		Self::pure(0x38)
	}

	pub fn init_display_quick() -> ! {
		Self::pure(0x58)
	}

	pub fn init_display_with_refresh() -> ! {
		Self::pure(0x5c)
	}

	pub fn init_display_keep_resolution() -> ! {
		Self::pure(0x60)
	}

	pub fn init_display() -> ! {
		Self::pure(0x64)
	}

	pub fn display_modes() -> ! {
		Self::pure(0x68)
	}

	pub fn set_temporary_resolution() -> ! {
		Self::pure(0x6c)
	}

	pub fn reset_temporary_resolution() -> ! {
		Self::pure(0x70)
	}

	pub fn get_font_data() -> ! {
		Self::pure(0x74)
	}

	pub fn get_palette_data() -> ! {
		Self::pure(0x78)
	}

	pub fn get_buffer_data() -> ! {
		Self::pure(0x7c)
	}

	pub fn get_sprite_data() -> ! {
		Self::pure(0x80)
	}

	pub fn delete_font_data() -> ! {
		Self::pure(0x88)
	}

	pub fn delete_buffer_data() -> ! {
		Self::pure(0x8c)
	}

	pub fn delete_palette_data() -> ! {
		Self::pure(0x90)
	}

	pub fn delete_sprite_data() -> ! {
		Self::pure(0x94)
	}

	pub fn set_sprite_scale() -> ! {
		Self::pure(0x9c)
	}

	pub fn get_sprite_scale() -> ! {
		Self::pure(0xa0)
	}

	pub fn flip() -> ! {
		Self::pure(0xa4)
	}

	pub fn screen_width() -> ! {
		Self::pure(0xa8)
	}

	pub fn screen_height() -> ! {
		Self::pure(0xac)
	}

	pub fn screen_bpp() -> ! {
		Self::pure(0xb0)
	}

	pub fn screen_mask() -> ! {
		Self::pure(0xb4)
	}

	pub fn init_font_system() -> ! {
		Self::pure(0xb8)
	}

	pub fn close_font_system() -> ! {
		Self::pure(0xbc)
	}

	pub fn init_palette_system() -> ! {
		Self::pure(0xc0)
	}

	pub fn close_palette_system() -> ! {
		Self::pure(0xc4)
	}

	pub fn wait_task() -> ! {
		Self::pure(0x124)
	}

	pub fn do_task() -> ! {
		Self::pure(0x128)
	}

	pub fn do_non_input() -> ! {
		Self::pure(0x12c)
	}

	pub fn do_draw() -> ! {
		Self::pure(0x130)
	}

	pub fn do_key() -> ! {
		Self::pure(0x134)
	}

	pub fn do_char() -> ! {
		Self::pure(0x138)
	}

	pub fn do_mouse() -> ! {
		Self::pure(0x13c)
	}

	pub fn flush_keyboard() -> ! {
		Self::pure(0x148)
	}

	pub fn flush_mouse() -> ! {
		Self::pure(0x14c)
	}

	pub fn flush_timer() -> ! {
		Self::pure(0x150)
	}
}
