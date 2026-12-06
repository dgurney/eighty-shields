//! jgl's objects' classes, and the methods called through their vtables,
//! each the function its vtable's slot holds. A class's identity is its
//! `vtable` field. Where a base class's vtable holds other functions than
//! its one derived class's (graphsy's and the font's bases, whose slots
//! trap), the base's slots are functions of their own, which the object's
//! vtable picks while it is the base's.

use civ3_base::diagnostics::{vtable_dropped_trap, vtable_purecall_trap};

use crate::font::{Font, FontBase, FontHolderId, FontRef};
use crate::graphsy::{self, EventSink, Graphsy, GraphsyBase, GraphsyRef, GrowingArray, Mode};
use crate::object::{Holders, Object, ObjectNode, ObjectNodeRef, ObjectRef};
use crate::palette::{Palette, PaletteHolder, PaletteHolderId, PaletteRef};
use crate::rect::Rect;
use crate::sprite::{Sprite, SpriteHolderId, SpriteRef};
use crate::state::JglState;
use crate::surface::{EngineSurface, EngineSurfaceId, PixelAt, Surface, SurfaceFormat, SurfaceRef};

impl Object {
	/// Slot 0 of the object's vtable, its scalar deleting destructor: its
	/// class's, its holder found through `holders`. jgl::object_vtable's
	/// own slot 0, which no object keeps, the original's tables drop.
	pub fn delete_object(
		jgl: &mut JglState,
		holders: &mut dyn Holders,
		object: ObjectRef,
		flags: u32,
	) {
		match object {
			ObjectRef::Surface(surface) => {
				let holder = jgl.surfaces.get(surface).and_then(|s| s.holder);
				let holder = holder.and_then(|id| holders.engine_surface(id));
				Surface::delete_object(jgl, surface, flags, holder);
			}
			ObjectRef::Sprite(sprite) => {
				let holder = jgl.sprites.get(sprite).and_then(|s| s.holder);
				let holder = holder.and_then(|id| holders.sprite_holder(id));
				Sprite::delete_object(jgl, sprite, flags, holder);
			}
			ObjectRef::Palette(palette) => {
				let holder = jgl.palettes.get(palette).and_then(|p| p.holder);
				let holder = holder.and_then(|id| holders.palette_holder(id));
				Palette::delete_object(jgl, palette, flags, holder);
			}
			ObjectRef::Font(font) => {
				let holder = jgl.fonts.get(font).and_then(|f| f.holder);
				let holder = holder.and_then(|id| holders.font_holder(id));
				Font::delete_object(jgl, font, flags, holder);
			}
		}
	}
}

impl ObjectNode {
	/// jgl::object_node_vtable's slot 0: its scalar deleting destructor.
	pub fn delete_object(
		jgl: &mut JglState,
		node: ObjectNodeRef,
		flags: u32,
	) -> Option<ObjectNodeRef> {
		Self::scalar_deleting_destructor(jgl, node, flags)
	}
}

/// jgl::surface_vtable.
impl Surface {
	pub fn delete_object(
		jgl: &mut JglState,
		surface: SurfaceRef,
		flags: u32,
		holder: Option<&mut dyn EngineSurface>,
	) -> Option<SurfaceRef> {
		Self::scalar_deleting_destructor(jgl, surface, flags, holder)
	}

	pub fn create(
		jgl: &mut JglState,
		surface: SurfaceRef,
		width: u32,
		height: u32,
		bits: u32,
		flags: u32,
	) -> u32 {
		Self::do_create(
			jgl,
			surface,
			width as i32,
			height as i32,
			bits as i32,
			flags,
		)
	}

	pub fn pixel16(&mut self, x: i32, y: i32) -> Option<PixelAt> {
		self.pixel8(x, y)
	}

	pub fn bits16(&mut self) -> Option<PixelAt> {
		self.bits8()
	}

	pub fn unlock(&mut self, count: u32) -> u32 {
		self.do_unlock(count as i32) as u32
	}

	pub fn release_dc(&mut self, count: u32) -> u32 {
		self.do_release_dc(count as i32) as u32
	}

	pub fn copy_masked_area(
		jgl: &mut JglState,
		surface: SurfaceRef,
		onto: SurfaceRef,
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

	pub fn copy_at(
		jgl: &mut JglState,
		surface: SurfaceRef,
		onto: Option<SurfaceRef>,
		x: u32,
		y: u32,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		Self::draw(jgl, surface, onto, x as i32, y as i32, global)
	}

	pub fn copy_keyed(&mut self, _onto: Option<SurfaceRef>, x: u32, y: u32, key: u32) -> u32 {
		graphsy::unimplemented_4(0, x, y, key)
	}

	pub fn copy_blended(&mut self, _onto: Option<SurfaceRef>, x: u32, y: u32, alpha: u32) -> u32 {
		graphsy::unimplemented_4(0, x, y, alpha)
	}

	pub fn copy_shaded(&mut self, _onto: Option<SurfaceRef>, x: u32, y: u32, shade: u32) -> u32 {
		graphsy::unimplemented_4(0, x, y, shade)
	}

	pub fn copy_filtered(&mut self, _onto: Option<SurfaceRef>, x: u32, y: u32, filter: u32) -> u32 {
		graphsy::unimplemented_4(0, x, y, filter)
	}

	/// `font` is what the holder's font pointer (`Font**`) holds.
	pub fn select_font(jgl: &mut JglState, surface: SurfaceRef, font: Option<FontRef>) {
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

	pub fn text_out(&mut self, x: u32, y: u32, text: &[u8], length: u32) {
		self.do_text_out(x as i32, y as i32, text, length as i32);
	}

	/// Its clip copied out; the original returns `out`'s address.
	pub fn get_clip(&self, out: &mut Rect) {
		self.do_get_clip(out);
	}

	pub fn clip_rect(&self) -> &Rect {
		self.do_clip()
	}

	pub fn get_bounds(&self, out: &mut Rect) {
		self.do_get_bounds(out);
	}

	pub fn bounds_rect(&self) -> &Rect {
		self.do_bounds()
	}

	pub fn get_width(&self) -> u32 {
		self.do_width() as u32
	}

	pub fn get_height(&self) -> u32 {
		self.do_height() as u32
	}

	pub fn get_pitch(&self) -> u32 {
		self.do_pitch() as u32
	}

	pub fn format(&self) -> &SurfaceFormat {
		self.do_format()
	}

	pub fn get_palette(&self) -> Option<PaletteRef> {
		self.do_palette()
	}
}

/// jgl::sprite_vtable. `global` is the global palette holder
/// (`JglState::global_palette_holder`), resolved by the caller.
impl Sprite {
	pub fn delete_object(
		jgl: &mut JglState,
		sprite: SpriteRef,
		flags: u32,
		holder: Option<&mut Option<SpriteRef>>,
	) -> Option<SpriteRef> {
		Self::do_delete_object(jgl, sprite, flags, holder)
	}

	pub fn copy_from(
		jgl: &mut JglState,
		sprite: SpriteRef,
		from: Option<SpriteRef>,
	) -> Option<SpriteRef> {
		Self::copy(jgl, sprite, from)
	}

	/// The palette set; the original returns it.
	pub fn set_palette(&mut self, palette: Option<PaletteRef>) -> Option<PaletteRef> {
		self.do_set_palette(palette)
	}

	pub fn get_palette(&self) -> Option<PaletteRef> {
		self.do_get_palette()
	}

	pub fn set_key(&mut self, key: u32) {
		self.do_set_key(key as i32);
	}

	/// After its pixels were used, which does nothing: 0.
	pub fn written(&mut self, flag: u32) -> u32 {
		graphsy::ignored_1(flag);
		0
	}

	pub fn bit_depth(&self) -> u32 {
		self.do_bit_depth() as u32
	}

	pub fn get_pitch(&self) -> u32 {
		self.do_pitch() as u32
	}

	pub fn get_width(&self) -> u32 {
		self.do_width() as u32
	}

	pub fn get_height(&self) -> u32 {
		self.do_height() as u32
	}

	pub fn draw(
		jgl: &mut JglState,
		sprite: SpriteRef,
		surface: Option<SurfaceRef>,
		x: u32,
		y: u32,
		palette: Option<PaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		Self::do_draw(jgl, sprite, surface, x as i32, y as i32, palette, global)
	}

	pub fn draw_alpha(
		jgl: &mut JglState,
		sprite: SpriteRef,
		alpha: Option<SpriteRef>,
		under: Option<SurfaceRef>,
		onto: Option<SurfaceRef>,
		x: u32,
		y: u32,
		palette: Option<PaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		Self::do_draw_alpha(
			jgl, sprite, alpha, under, onto, x as i32, y as i32, palette, global,
		)
	}

	pub fn draw_masked(
		jgl: &mut JglState,
		sprite: SpriteRef,
		mask: Option<SpriteRef>,
		surface: Option<SurfaceRef>,
		x: u32,
		y: u32,
		palette: Option<PaletteRef>,
	) -> u32 {
		Self::do_draw_masked(jgl, sprite, mask, surface, x as i32, y as i32, palette)
	}

	pub fn draw_direct(
		jgl: &mut JglState,
		sprite: SpriteRef,
		surface: Option<SurfaceRef>,
		x: u32,
		y: u32,
		palette: Option<PaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		Self::do_draw_direct(jgl, sprite, surface, x as i32, y as i32, palette, global)
	}

	pub fn draw_keyed(
		jgl: &mut JglState,
		sprite: SpriteRef,
		surface: Option<SurfaceRef>,
		x: u32,
		y: u32,
		colour: u32,
		palette: Option<PaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		Self::do_draw_keyed(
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

	pub fn draw_shaded(
		jgl: &mut JglState,
		sprite: SpriteRef,
		surface: Option<SurfaceRef>,
		x: u32,
		y: u32,
		table: &[u16],
		palette: Option<PaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		Self::do_draw_shaded(
			jgl, sprite, surface, x as i32, y as i32, table, palette, global,
		)
	}

	/// Its table is the shaded draw's, of 16-bit entries, which the exe
	/// declares as bytes.
	pub fn draw_filtered(
		jgl: &mut JglState,
		sprite: SpriteRef,
		surface: Option<SurfaceRef>,
		x: u32,
		y: u32,
		table: &[u16],
		palette: Option<PaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		Self::do_draw_filtered(
			jgl, sprite, surface, x as i32, y as i32, table, palette, global,
		)
	}

	pub fn draw_blended_scaled(
		jgl: &mut JglState,
		sprite: SpriteRef,
		under: Option<SurfaceRef>,
		onto: Option<SurfaceRef>,
		x: u32,
		y: u32,
		scale_x: u32,
		scale_y: u32,
		unit: u32,
		shades: &[u16],
		palette: Option<PaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		Self::do_draw_blended_scaled(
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

	pub fn draw_blended(
		jgl: &mut JglState,
		sprite: SpriteRef,
		under: Option<SurfaceRef>,
		onto: Option<SurfaceRef>,
		x: u32,
		y: u32,
		shades: &[u16],
		palette: Option<PaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		Self::do_draw_blended(
			jgl, sprite, under, onto, x as i32, y as i32, shades, palette, global,
		)
	}

	/// Slot 0x94: the translucent draw.
	pub fn draw_tinted(
		jgl: &mut JglState,
		sprite: SpriteRef,
		surface: Option<SurfaceRef>,
		x: u32,
		y: u32,
		level_bits: u32,
		palette: Option<PaletteRef>,
		skip_last_eight: u32,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		Self::draw_translucent(
			jgl,
			sprite,
			surface,
			x as i32,
			y as i32,
			level_bits,
			palette,
			skip_last_eight,
			global,
		)
	}
}

/// jgl::palette_vtable.
impl Palette {
	pub fn delete_object(
		jgl: &mut JglState,
		palette: PaletteRef,
		flags: u32,
		holder: Option<&mut dyn PaletteHolder>,
	) -> Option<PaletteRef> {
		Self::do_delete_object(jgl, palette, flags, holder)
	}

	pub fn reset(&mut self) {
		self.do_reset();
	}

	pub fn animate(jgl: &mut JglState, palette: PaletteRef) {
		Self::do_animate(jgl, palette);
	}

	pub fn get_entries(&self, out: &mut [u8], first: u32, count: u32) -> u32 {
		self.do_get_entries(out, first, count as i32)
	}

	pub fn set_entries(&mut self, input: &[u8], first: u32, count: u32) -> u32 {
		self.do_set_entries(input, first, count as i32)
	}
}

/// jgl::font_vtable (its slots 0x04 to 0x0c are `font`'s load_font,
/// make_font and release_font), and the object base's
/// jgl::font_object_vtable.
impl Font {
	/// jgl::font_object_vtable's slot 0: the font deleted from its base.
	pub fn delete_object(
		jgl: &mut JglState,
		font: FontRef,
		flags: u32,
		holder: Option<&mut Option<FontRef>>,
	) -> Option<FontRef> {
		crate::font::delete_from_base(jgl, font, flags, holder)
	}

	pub fn delete_font(
		jgl: &mut JglState,
		font: FontRef,
		flags: u32,
		holder: Option<&mut Option<FontRef>>,
	) -> Option<FontRef> {
		Self::do_delete_object(jgl, font, flags, holder)
	}

	pub fn text_width(jgl: &mut JglState, font: FontRef, text: &[u8], length: u32) -> u32 {
		Self::do_text_width(jgl, font, text, length) as u32
	}
}

/// font_base_vtable's slots, which the original's tables drop or thunk to
/// graphsy's shared methods: the font's while it is constructed or
/// destroyed.
impl FontBase {
	pub fn delete_font(_font: &mut Font, _flags: u32) -> ! {
		vtable_dropped_trap("jgl::font_base_vtable", 0x0, "interface_vtables")
	}

	pub fn load_font(_font: &mut Font, _path: &[u8], _face: &[u8], size: u32, style: u32) -> u32 {
		graphsy::unimplemented_4(0, 0, size, style)
	}

	pub fn make_font(_font: &mut Font, _face: &[u8], _size: u32, _style: u32) -> ! {
		vtable_dropped_trap("jgl::font_base_vtable", 0x8, "interface_vtables")
	}

	pub fn release_font(_font: &mut Font) -> ! {
		vtable_dropped_trap("jgl::font_base_vtable", 0xc, "interface_vtables")
	}

	pub fn text_width(_font: &mut Font, _text: &[u8], _length: u32) -> ! {
		vtable_dropped_trap("jgl::font_base_vtable", 0x10, "interface_vtables")
	}
}

/// jgl::graphsy_vtable, whose slots are graphsy's while its vtable is its
/// own; its base's (graphsy_base_vtable) while it is the base's.
impl Graphsy {
	pub fn delete_object(
		jgl: &mut JglState,
		graphsy: GraphsyRef,
		flags: u32,
	) -> Option<GraphsyRef> {
		Self::do_delete_object(jgl, graphsy, flags)
	}

	pub fn shutdown(sink: &mut dyn EventSink, graphsy: GraphsyRef) {
		Self::do_shutdown(sink, graphsy);
	}

	pub fn place_window(sink: &mut dyn EventSink, x: u32, y: u32, width: u32, height: u32) {
		Self::do_place_window(sink, x as i32, y as i32, width as i32, height as i32);
	}

	pub fn screen_to_client(sink: &mut dyn EventSink, x: &mut i32, y: &mut i32) {
		Self::pointer(sink, x, y);
	}

	pub fn window_rect(rect: &mut Rect) {
		Self::do_window_rect(rect);
	}

	pub fn set_mode_refresh(
		sink: &mut dyn EventSink,
		graphsy: GraphsyRef,
		width: u32,
		height: u32,
		bits: u32,
		keep: u32,
		wanted: u32,
	) -> u32 {
		Self::do_set_mode_refresh(
			sink,
			graphsy,
			width as i32,
			height as i32,
			bits as i32,
			keep,
			wanted as i32,
		)
	}

	pub fn modes(jgl: &mut JglState) -> &GrowingArray<Mode> {
		Self::do_modes(jgl)
	}

	pub fn switch_mode(&mut self, width: i32, height: i32) -> u32 {
		self.do_switch_mode(width as u32, height as u32)
	}

	/// Slot 0x74: a font made of the holder whose font pointer (`Font**`)
	/// `holder` names.
	pub fn make_font(jgl: &mut JglState, holder: Option<FontHolderId>) -> Option<FontRef> {
		Self::new_font(jgl, holder)
	}

	pub fn make_palette(jgl: &mut JglState, holder: Option<PaletteHolderId>) -> Option<PaletteRef> {
		Self::new_palette(jgl, holder)
	}

	pub fn make_surface(
		jgl: &mut JglState,
		holder: Option<EngineSurfaceId>,
		flags: u32,
	) -> Option<SurfaceRef> {
		Self::new_surface(jgl, holder, flags)
	}

	pub fn make_sprite(
		jgl: &mut JglState,
		holder: Option<SpriteHolderId>,
		flags: u32,
	) -> Option<SpriteRef> {
		Self::new_sprite(jgl, holder, flags)
	}

	pub fn destroy_font(jgl: &mut JglState, holders: &mut dyn Holders, font: Option<FontRef>) {
		Self::delete_graphics_object(jgl, holders, font.map(ObjectRef::Font));
	}

	pub fn destroy_surface(
		jgl: &mut JglState,
		holders: &mut dyn Holders,
		surface: Option<SurfaceRef>,
	) -> u32 {
		Self::delete_graphics_object(jgl, holders, surface.map(ObjectRef::Surface));
		0
	}

	pub fn destroy_palette(
		jgl: &mut JglState,
		holders: &mut dyn Holders,
		palette: Option<PaletteRef>,
	) {
		Self::delete_graphics_object(jgl, holders, palette.map(ObjectRef::Palette));
	}

	pub fn destroy_sprite(
		jgl: &mut JglState,
		holders: &mut dyn Holders,
		sprite: Option<SpriteRef>,
	) {
		Self::delete_graphics_object(jgl, holders, sprite.map(ObjectRef::Sprite));
	}

	pub fn set_sprite_scale(jgl: &mut JglState, x: u32, y: u32, unit: u32) -> u32 {
		Self::scale_set(jgl, x as i32, y as i32, unit as i32) as u32
	}

	pub fn get_sprite_scale(jgl: &JglState, x: &mut u32, y: &mut u32, unit: &mut u32) {
		let (mut sx, mut sy, mut su) = (0, 0, 0);
		Self::scale_get(jgl, &mut sx, &mut sy, &mut su);
		*x = sx as u32;
		*y = sy as u32;
		*unit = su as u32;
	}

	pub fn present(
		jgl: &mut JglState,
		rect: Option<&Rect>,
		screen: &mut dyn EngineSurface,
		global: Option<&mut dyn PaletteHolder>,
	) {
		Self::do_present(jgl, rect, screen, global);
	}

	pub fn screen_width(&self) -> u32 {
		self.do_width() as u32
	}

	pub fn screen_height(&self) -> u32 {
		self.do_height() as u32
	}

	pub fn is_rgb565(&self) -> u32 {
		graphsy::is_rgb565()
	}

	pub fn shutdown_fonts(jgl: &mut JglState) {
		Self::fonts_end(jgl);
	}

	pub fn discard_keys(sink: &mut dyn EventSink) {
		Self::do_discard_keys(sink);
	}

	pub fn discard_mouse(sink: &mut dyn EventSink) {
		Self::do_discard_mouse(sink);
	}
}

/// graphsy_base_vtable's slots: pure (`_purecall`), dropped by the
/// original's tables, or thunks to graphsy's shared methods.
impl GraphsyBase {
	fn pure(slot: u32) -> ! {
		vtable_purecall_trap("jgl::graphsy_base_vtable", slot, "_purecall")
	}

	pub fn delete_object() -> ! {
		vtable_dropped_trap("jgl::graphsy_base_vtable", 0x0, "interface_vtables")
	}

	pub fn initialize() -> ! {
		Self::pure(0x4)
	}

	pub fn shutdown() -> ! {
		Self::pure(0x8)
	}

	pub fn release() -> ! {
		Self::pure(0xc)
	}

	pub fn start() -> ! {
		Self::pure(0x10)
	}

	pub fn window_handle() -> u32 {
		graphsy::is_rgb565()
	}

	pub fn instance_handle() -> u32 {
		graphsy::is_rgb565()
	}

	pub fn place_window() -> ! {
		vtable_dropped_trap("jgl::graphsy_base_vtable", 0x28, "interface_vtables")
	}

	pub fn screen_to_client() -> ! {
		Self::pure(0x2c)
	}

	pub fn invalidate_window() -> ! {
		Self::pure(0x30)
	}

	pub fn window_rect() -> ! {
		Self::pure(0x38)
	}

	pub fn set_mode() -> ! {
		Self::pure(0x58)
	}

	pub fn set_mode_refresh() -> ! {
		Self::pure(0x5c)
	}

	pub fn keep_mode() -> ! {
		Self::pure(0x60)
	}

	pub fn change_mode() -> ! {
		Self::pure(0x64)
	}

	pub fn modes() -> ! {
		Self::pure(0x68)
	}

	pub fn switch_mode() -> ! {
		Self::pure(0x6c)
	}

	pub fn restore_mode() -> ! {
		Self::pure(0x70)
	}

	pub fn make_font() -> ! {
		Self::pure(0x74)
	}

	pub fn make_palette() -> ! {
		Self::pure(0x78)
	}

	pub fn make_surface() -> ! {
		Self::pure(0x7c)
	}

	pub fn make_sprite() -> ! {
		Self::pure(0x80)
	}

	pub fn destroy_font() -> ! {
		Self::pure(0x88)
	}

	pub fn destroy_surface() -> ! {
		Self::pure(0x8c)
	}

	pub fn destroy_palette() -> ! {
		Self::pure(0x90)
	}

	pub fn destroy_sprite() -> ! {
		Self::pure(0x94)
	}

	pub fn set_sprite_scale() -> ! {
		Self::pure(0x9c)
	}

	pub fn get_sprite_scale() -> ! {
		Self::pure(0xa0)
	}

	pub fn present() -> ! {
		Self::pure(0xa4)
	}

	pub fn screen_width() -> ! {
		Self::pure(0xa8)
	}

	pub fn screen_height() -> ! {
		Self::pure(0xac)
	}

	pub fn screen_bits() -> ! {
		Self::pure(0xb0)
	}

	pub fn is_rgb565() -> ! {
		Self::pure(0xb4)
	}

	pub fn initialize_fonts() -> ! {
		Self::pure(0xb8)
	}

	pub fn shutdown_fonts() -> ! {
		Self::pure(0xbc)
	}

	pub fn init_global_palette() -> ! {
		Self::pure(0xc0)
	}

	pub fn release_global_palette() -> ! {
		Self::pure(0xc4)
	}

	pub fn pump_frame() -> ! {
		Self::pure(0x124)
	}

	pub fn pump_message() -> ! {
		Self::pure(0x128)
	}

	pub fn pump_other() -> ! {
		Self::pure(0x12c)
	}

	pub fn pump_paint() -> ! {
		Self::pure(0x130)
	}

	pub fn pump_key() -> ! {
		Self::pure(0x134)
	}

	pub fn pump_char() -> ! {
		Self::pure(0x138)
	}

	pub fn pump_mouse() -> ! {
		Self::pure(0x13c)
	}

	pub fn discard_keys() -> ! {
		Self::pure(0x148)
	}

	pub fn discard_mouse() -> ! {
		Self::pure(0x14c)
	}

	pub fn pump_timers() -> ! {
		Self::pure(0x150)
	}
}
