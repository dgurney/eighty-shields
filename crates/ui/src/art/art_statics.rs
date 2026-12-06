//! The static constructors and exit destructors of the interface's art
//! (0x0068018c to 0x00680288). The objects are `InterfaceState`'s entries
//! of the engine's arenas, made zero-filled with the state; each
//! constructor constructs its object there and registers its destructor,
//! which the interface's exit runs.

use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::{Surface, SurfaceRef};

use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::state::UiCx;

fn surface(cx: &mut UiCx<'_>, object: SurfaceRef, destroy: ArtStatic) -> u32 {
	let made = Surface::new(cx);
	cx.es.surfaces[object] = made;
	at_exit(cx, ExitDestroyer::art(destroy))
}

fn surface_destroy(cx: &mut UiCx<'_>, object: SurfaceRef) -> u32 {
	let mut lent = std::mem::take(&mut cx.es.surfaces[object]);
	lent.destruct(cx);
	cx.es.surfaces[object] = lent;
	0
}

fn surfaces(cx: &mut UiCx<'_>, objects: &[SurfaceRef], destroy: ArtStatic) -> u32 {
	for &object in objects {
		let made = Surface::new(cx);
		cx.es.surfaces[object] = made;
	}
	at_exit(cx, ExitDestroyer::art(destroy))
}

/// The array's destructors, the last element first.
fn surfaces_destroy(cx: &mut UiCx<'_>, objects: &[SurfaceRef]) -> u32 {
	for &object in objects.iter().rev() {
		surface_destroy(cx, object);
	}
	0
}

fn sprite(cx: &mut UiCx<'_>, object: SpriteRef, destroy: ArtStatic) -> u32 {
	cx.es.sprites[object] = Sprite::new();
	at_exit(cx, ExitDestroyer::art(destroy))
}

// These initializers' matching destructors inline the sprite's destructor,
// which is its release.
fn sprite_destroy(cx: &mut UiCx<'_>, object: SpriteRef) -> u32 {
	let mut lent = std::mem::take(&mut cx.es.sprites[object]);
	lent.destruct(cx.es);
	cx.es.sprites[object] = lent;
	0
}

fn sprites(cx: &mut UiCx<'_>, objects: &[SpriteRef], destroy: ArtStatic) -> u32 {
	for &object in objects {
		cx.es.sprites[object] = Sprite::new();
	}
	at_exit(cx, ExitDestroyer::art(destroy))
}

/// The array's destructors, the last element first.
fn sprites_destroy(cx: &mut UiCx<'_>, objects: &[SpriteRef]) -> u32 {
	for &object in objects.iter().rev() {
		sprite_destroy(cx, object);
	}
	0
}

/// The interface's art statics, by the exit destructor each registers.
#[allow(non_camel_case_types)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ArtStatic {
	popup_border_centre_surface,
	progress_frame_background,
	popup_background_surface,
	control_style_backgrounds,
	foreign_deals_sprite,
	exit_box_sprite,
	harbour_icon,
	airport_icon,
	barracks_icon,
	unit_oval_sprite,
	unit_oval_zoomed_out_sprite,
	domestic_gold_icon,
	popup_border_bottom,
	popup_border_bottom_left,
	popup_border_bottom_right,
	popup_border_left,
	popup_border_right,
	popup_border_top,
	popup_border_top_left,
	popup_border_top_right,
	progress_border_bottom,
	progress_border_bottom_left,
	progress_border_bottom_right,
	progress_border_top,
	progress_border_left,
	progress_border_right,
	progress_border_top_left,
	progress_border_top_right,
	scroll_track_sprite,
	slider_track_sprite,
	small_scroll_track_sprite,
	list_bar_sprite,
	scroll_thumb_sprite,
	small_scroll_thumb_sprite,
	worked_elsewhere_sprite,
	title_background_sprite,
	foreign_trade_tab_sprite,
	foreign_tab_sprite,
	advisor_button_sprites,
	control_border_bottoms,
	control_border_bottom_lefts,
	control_border_bottom_rights,
	control_border_lefts,
	control_border_rights,
	control_border_tops,
	control_border_top_lefts,
	control_border_top_rights,
	close_button_sprites,
	check_box_sprites,
	destroyed_city_sprites,
	exit_x_sprites,
	city_icon_sprites,
	advisor_close_sprites,
	plane_sprites,
	small_plane_sprites,
	movement_led_sprites,
	menu_scroll_arrows,
	title_button_sprites,
	ok_button_sprites,
	scroll_arrow_sprites,
	small_scroll_arrow_sprites,
	round_button_sprites,
	city_sprites,
	leader_pictures,
}

impl ArtStatic {
	/// The static's exit destructor.
	pub fn destroy(self, cx: &mut UiCx<'_>) -> u32 {
		match self {
			ArtStatic::popup_border_centre_surface => popup_border_centre_surface_destroy(cx),
			ArtStatic::progress_frame_background => progress_frame_background_destroy(cx),
			ArtStatic::popup_background_surface => popup_background_surface_destroy(cx),
			ArtStatic::control_style_backgrounds => control_style_backgrounds_destroy(cx),
			ArtStatic::foreign_deals_sprite => foreign_deals_sprite_destroy(cx),
			ArtStatic::exit_box_sprite => exit_box_sprite_destroy(cx),
			ArtStatic::harbour_icon => harbour_icon_destroy(cx),
			ArtStatic::airport_icon => airport_icon_destroy(cx),
			ArtStatic::barracks_icon => barracks_icon_destroy(cx),
			ArtStatic::unit_oval_sprite => unit_oval_sprite_destroy(cx),
			ArtStatic::unit_oval_zoomed_out_sprite => unit_oval_zoomed_out_sprite_destroy(cx),
			ArtStatic::domestic_gold_icon => domestic_gold_icon_destroy(cx),
			ArtStatic::popup_border_bottom => popup_border_bottom_destroy(cx),
			ArtStatic::popup_border_bottom_left => popup_border_bottom_left_destroy(cx),
			ArtStatic::popup_border_bottom_right => popup_border_bottom_right_destroy(cx),
			ArtStatic::popup_border_left => popup_border_left_destroy(cx),
			ArtStatic::popup_border_right => popup_border_right_destroy(cx),
			ArtStatic::popup_border_top => popup_border_top_destroy(cx),
			ArtStatic::popup_border_top_left => popup_border_top_left_destroy(cx),
			ArtStatic::popup_border_top_right => popup_border_top_right_destroy(cx),
			ArtStatic::progress_border_bottom => progress_border_bottom_destroy(cx),
			ArtStatic::progress_border_bottom_left => progress_border_bottom_left_destroy(cx),
			ArtStatic::progress_border_bottom_right => progress_border_bottom_right_destroy(cx),
			ArtStatic::progress_border_top => progress_border_top_destroy(cx),
			ArtStatic::progress_border_left => progress_border_left_destroy(cx),
			ArtStatic::progress_border_right => progress_border_right_destroy(cx),
			ArtStatic::progress_border_top_left => progress_border_top_left_destroy(cx),
			ArtStatic::progress_border_top_right => progress_border_top_right_destroy(cx),
			ArtStatic::scroll_track_sprite => scroll_track_sprite_destroy(cx),
			ArtStatic::slider_track_sprite => slider_track_sprite_destroy(cx),
			ArtStatic::small_scroll_track_sprite => small_scroll_track_sprite_destroy(cx),
			ArtStatic::list_bar_sprite => list_bar_sprite_destroy(cx),
			ArtStatic::scroll_thumb_sprite => scroll_thumb_sprite_destroy(cx),
			ArtStatic::small_scroll_thumb_sprite => small_scroll_thumb_sprite_destroy(cx),
			ArtStatic::worked_elsewhere_sprite => worked_elsewhere_sprite_destroy(cx),
			ArtStatic::title_background_sprite => title_background_sprite_destroy(cx),
			ArtStatic::foreign_trade_tab_sprite => foreign_trade_tab_sprite_destroy(cx),
			ArtStatic::foreign_tab_sprite => foreign_tab_sprite_destroy(cx),
			ArtStatic::advisor_button_sprites => advisor_button_sprites_destroy(cx),
			ArtStatic::control_border_bottoms => control_border_bottoms_destroy(cx),
			ArtStatic::control_border_bottom_lefts => control_border_bottom_lefts_destroy(cx),
			ArtStatic::control_border_bottom_rights => control_border_bottom_rights_destroy(cx),
			ArtStatic::control_border_lefts => control_border_lefts_destroy(cx),
			ArtStatic::control_border_rights => control_border_rights_destroy(cx),
			ArtStatic::control_border_tops => control_border_tops_destroy(cx),
			ArtStatic::control_border_top_lefts => control_border_top_lefts_destroy(cx),
			ArtStatic::control_border_top_rights => control_border_top_rights_destroy(cx),
			ArtStatic::close_button_sprites => close_button_sprites_destroy(cx),
			ArtStatic::check_box_sprites => check_box_sprites_destroy(cx),
			ArtStatic::destroyed_city_sprites => destroyed_city_sprites_destroy(cx),
			ArtStatic::exit_x_sprites => exit_x_sprites_destroy(cx),
			ArtStatic::city_icon_sprites => city_icon_sprites_destroy(cx),
			ArtStatic::advisor_close_sprites => advisor_close_sprites_destroy(cx),
			ArtStatic::plane_sprites => plane_sprites_destroy(cx),
			ArtStatic::small_plane_sprites => small_plane_sprites_destroy(cx),
			ArtStatic::movement_led_sprites => movement_led_sprites_destroy(cx),
			ArtStatic::menu_scroll_arrows => menu_scroll_arrows_destroy(cx),
			ArtStatic::title_button_sprites => title_button_sprites_destroy(cx),
			ArtStatic::ok_button_sprites => ok_button_sprites_destroy(cx),
			ArtStatic::scroll_arrow_sprites => scroll_arrow_sprites_destroy(cx),
			ArtStatic::small_scroll_arrow_sprites => small_scroll_arrow_sprites_destroy(cx),
			ArtStatic::round_button_sprites => round_button_sprites_destroy(cx),
			ArtStatic::city_sprites => city_sprites_destroy(cx),
			ArtStatic::leader_pictures => leader_pictures_destroy(cx),
		}
	}
}

pub fn popup_border_centre_surface_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_centre_surface;
	surface(cx, object, ArtStatic::popup_border_centre_surface)
}

pub fn popup_border_centre_surface_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_centre_surface;
	surface_destroy(cx, object)
}

pub fn progress_frame_background_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_frame_background;
	surface(cx, object, ArtStatic::progress_frame_background)
}

pub fn progress_frame_background_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_frame_background;
	surface_destroy(cx, object)
}

pub fn popup_background_surface_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_background_surface;
	surface(cx, object, ArtStatic::popup_background_surface)
}

pub fn popup_background_surface_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_background_surface;
	surface_destroy(cx, object)
}

pub fn control_style_backgrounds_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_style_backgrounds;
	surfaces(cx, &objects, ArtStatic::control_style_backgrounds)
}

pub fn control_style_backgrounds_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_style_backgrounds;
	surfaces_destroy(cx, &objects)
}

pub fn foreign_deals_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.foreign_deals_sprite;
	sprite(cx, object, ArtStatic::foreign_deals_sprite)
}

pub fn foreign_deals_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.foreign_deals_sprite;
	sprite_destroy(cx, object)
}

pub fn exit_box_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.exit_box_sprite;
	sprite(cx, object, ArtStatic::exit_box_sprite)
}

pub fn exit_box_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.exit_box_sprite;
	sprite_destroy(cx, object)
}

pub fn harbour_icon_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.harbour_icon;
	sprite(cx, object, ArtStatic::harbour_icon)
}

pub fn harbour_icon_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.harbour_icon;
	sprite_destroy(cx, object)
}

pub fn airport_icon_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.airport_icon;
	sprite(cx, object, ArtStatic::airport_icon)
}

pub fn airport_icon_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.airport_icon;
	sprite_destroy(cx, object)
}

pub fn barracks_icon_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.barracks_icon;
	sprite(cx, object, ArtStatic::barracks_icon)
}

pub fn barracks_icon_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.barracks_icon;
	sprite_destroy(cx, object)
}

pub fn unit_oval_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.unit_oval_sprite;
	sprite(cx, object, ArtStatic::unit_oval_sprite)
}

pub fn unit_oval_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.unit_oval_sprite;
	sprite_destroy(cx, object)
}

pub fn unit_oval_zoomed_out_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.unit_oval_zoomed_out_sprite;
	sprite(cx, object, ArtStatic::unit_oval_zoomed_out_sprite)
}

pub fn unit_oval_zoomed_out_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.unit_oval_zoomed_out_sprite;
	sprite_destroy(cx, object)
}

pub fn domestic_gold_icon_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.domestic_gold_icon;
	sprite(cx, object, ArtStatic::domestic_gold_icon)
}

pub fn domestic_gold_icon_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.domestic_gold_icon;
	sprite_destroy(cx, object)
}

pub fn popup_border_bottom_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_bottom;
	sprite(cx, object, ArtStatic::popup_border_bottom)
}

pub fn popup_border_bottom_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_bottom;
	sprite_destroy(cx, object)
}

pub fn popup_border_bottom_left_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_bottom_left;
	sprite(cx, object, ArtStatic::popup_border_bottom_left)
}

pub fn popup_border_bottom_left_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_bottom_left;
	sprite_destroy(cx, object)
}

pub fn popup_border_bottom_right_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_bottom_right;
	sprite(cx, object, ArtStatic::popup_border_bottom_right)
}

pub fn popup_border_bottom_right_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_bottom_right;
	sprite_destroy(cx, object)
}

pub fn popup_border_left_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_left;
	sprite(cx, object, ArtStatic::popup_border_left)
}

pub fn popup_border_left_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_left;
	sprite_destroy(cx, object)
}

pub fn popup_border_right_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_right;
	sprite(cx, object, ArtStatic::popup_border_right)
}

pub fn popup_border_right_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_right;
	sprite_destroy(cx, object)
}

pub fn popup_border_top_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_top;
	sprite(cx, object, ArtStatic::popup_border_top)
}

pub fn popup_border_top_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_top;
	sprite_destroy(cx, object)
}

pub fn popup_border_top_left_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_top_left;
	sprite(cx, object, ArtStatic::popup_border_top_left)
}

pub fn popup_border_top_left_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_top_left;
	sprite_destroy(cx, object)
}

pub fn popup_border_top_right_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_top_right;
	sprite(cx, object, ArtStatic::popup_border_top_right)
}

pub fn popup_border_top_right_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_top_right;
	sprite_destroy(cx, object)
}

pub fn progress_border_bottom_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_bottom;
	sprite(cx, object, ArtStatic::progress_border_bottom)
}

pub fn progress_border_bottom_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_bottom;
	sprite_destroy(cx, object)
}

pub fn progress_border_bottom_left_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_bottom_left;
	sprite(cx, object, ArtStatic::progress_border_bottom_left)
}

pub fn progress_border_bottom_left_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_bottom_left;
	sprite_destroy(cx, object)
}

pub fn progress_border_bottom_right_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_bottom_right;
	sprite(cx, object, ArtStatic::progress_border_bottom_right)
}

pub fn progress_border_bottom_right_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_bottom_right;
	sprite_destroy(cx, object)
}

pub fn progress_border_top_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_top;
	sprite(cx, object, ArtStatic::progress_border_top)
}

pub fn progress_border_top_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_top;
	sprite_destroy(cx, object)
}

pub fn progress_border_left_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_left;
	sprite(cx, object, ArtStatic::progress_border_left)
}

pub fn progress_border_left_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_left;
	sprite_destroy(cx, object)
}

pub fn progress_border_right_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_right;
	sprite(cx, object, ArtStatic::progress_border_right)
}

pub fn progress_border_right_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_right;
	sprite_destroy(cx, object)
}

pub fn progress_border_top_left_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_top_left;
	sprite(cx, object, ArtStatic::progress_border_top_left)
}

pub fn progress_border_top_left_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_top_left;
	sprite_destroy(cx, object)
}

pub fn progress_border_top_right_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_top_right;
	sprite(cx, object, ArtStatic::progress_border_top_right)
}

pub fn progress_border_top_right_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_top_right;
	sprite_destroy(cx, object)
}

pub fn scroll_track_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.scroll_track_sprite;
	sprite(cx, object, ArtStatic::scroll_track_sprite)
}

pub fn scroll_track_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.scroll_track_sprite;
	sprite_destroy(cx, object)
}

pub fn slider_track_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.slider_track_sprite;
	sprite(cx, object, ArtStatic::slider_track_sprite)
}

pub fn slider_track_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.slider_track_sprite;
	sprite_destroy(cx, object)
}

pub fn small_scroll_track_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.small_scroll_track_sprite;
	sprite(cx, object, ArtStatic::small_scroll_track_sprite)
}

pub fn small_scroll_track_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.small_scroll_track_sprite;
	sprite_destroy(cx, object)
}

pub fn list_bar_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.list_bar_sprite;
	sprite(cx, object, ArtStatic::list_bar_sprite)
}

pub fn list_bar_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.list_bar_sprite;
	sprite_destroy(cx, object)
}

pub fn scroll_thumb_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.scroll_thumb_sprite;
	sprite(cx, object, ArtStatic::scroll_thumb_sprite)
}

pub fn scroll_thumb_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.scroll_thumb_sprite;
	sprite_destroy(cx, object)
}

pub fn small_scroll_thumb_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.small_scroll_thumb_sprite;
	sprite(cx, object, ArtStatic::small_scroll_thumb_sprite)
}

pub fn small_scroll_thumb_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.small_scroll_thumb_sprite;
	sprite_destroy(cx, object)
}

pub fn worked_elsewhere_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.worked_elsewhere_sprite;
	sprite(cx, object, ArtStatic::worked_elsewhere_sprite)
}

pub fn worked_elsewhere_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.worked_elsewhere_sprite;
	sprite_destroy(cx, object)
}

pub fn title_background_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.title_background_sprite;
	sprite(cx, object, ArtStatic::title_background_sprite)
}

pub fn title_background_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.title_background_sprite;
	sprite_destroy(cx, object)
}

pub fn foreign_trade_tab_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.foreign_trade_tab_sprite;
	sprite(cx, object, ArtStatic::foreign_trade_tab_sprite)
}

pub fn foreign_trade_tab_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.foreign_trade_tab_sprite;
	sprite_destroy(cx, object)
}

pub fn foreign_tab_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.foreign_tab_sprite;
	sprite(cx, object, ArtStatic::foreign_tab_sprite)
}

pub fn foreign_tab_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.foreign_tab_sprite;
	sprite_destroy(cx, object)
}

pub fn advisor_button_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.advisor_button_sprites;
	sprites(cx, &objects, ArtStatic::advisor_button_sprites)
}

pub fn advisor_button_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.advisor_button_sprites;
	sprites_destroy(cx, &objects)
}

pub fn control_border_bottoms_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_bottoms;
	sprites(cx, &objects, ArtStatic::control_border_bottoms)
}

pub fn control_border_bottoms_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_bottoms;
	sprites_destroy(cx, &objects)
}

pub fn control_border_bottom_lefts_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_bottom_lefts;
	sprites(cx, &objects, ArtStatic::control_border_bottom_lefts)
}

pub fn control_border_bottom_lefts_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_bottom_lefts;
	sprites_destroy(cx, &objects)
}

pub fn control_border_bottom_rights_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_bottom_rights;
	sprites(cx, &objects, ArtStatic::control_border_bottom_rights)
}

pub fn control_border_bottom_rights_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_bottom_rights;
	sprites_destroy(cx, &objects)
}

pub fn control_border_lefts_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_lefts;
	sprites(cx, &objects, ArtStatic::control_border_lefts)
}

pub fn control_border_lefts_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_lefts;
	sprites_destroy(cx, &objects)
}

pub fn control_border_rights_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_rights;
	sprites(cx, &objects, ArtStatic::control_border_rights)
}

pub fn control_border_rights_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_rights;
	sprites_destroy(cx, &objects)
}

pub fn control_border_tops_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_tops;
	sprites(cx, &objects, ArtStatic::control_border_tops)
}

pub fn control_border_tops_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_tops;
	sprites_destroy(cx, &objects)
}

pub fn control_border_top_lefts_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_top_lefts;
	sprites(cx, &objects, ArtStatic::control_border_top_lefts)
}

pub fn control_border_top_lefts_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_top_lefts;
	sprites_destroy(cx, &objects)
}

pub fn control_border_top_rights_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_top_rights;
	sprites(cx, &objects, ArtStatic::control_border_top_rights)
}

pub fn control_border_top_rights_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_top_rights;
	sprites_destroy(cx, &objects)
}

pub fn close_button_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.close_button_sprites;
	sprites(cx, &objects, ArtStatic::close_button_sprites)
}

pub fn close_button_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.close_button_sprites;
	sprites_destroy(cx, &objects)
}

pub fn check_box_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.check_box_sprites;
	sprites(cx, &objects, ArtStatic::check_box_sprites)
}

pub fn check_box_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.check_box_sprites;
	sprites_destroy(cx, &objects)
}

pub fn destroyed_city_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.destroyed_city_sprites;
	sprites(cx, &objects, ArtStatic::destroyed_city_sprites)
}

pub fn destroyed_city_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.destroyed_city_sprites;
	sprites_destroy(cx, &objects)
}

pub fn exit_x_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.exit_x_sprites;
	sprites(cx, &objects, ArtStatic::exit_x_sprites)
}

pub fn exit_x_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.exit_x_sprites;
	sprites_destroy(cx, &objects)
}

pub fn city_icon_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.city_icon_sprites;
	sprites(cx, &objects, ArtStatic::city_icon_sprites)
}

pub fn city_icon_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.city_icon_sprites;
	sprites_destroy(cx, &objects)
}

pub fn advisor_close_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.advisor_close_sprites;
	sprites(cx, &objects, ArtStatic::advisor_close_sprites)
}

pub fn advisor_close_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.advisor_close_sprites;
	sprites_destroy(cx, &objects)
}

pub fn plane_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.plane_sprites;
	sprites(cx, &objects, ArtStatic::plane_sprites)
}

pub fn plane_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.plane_sprites;
	sprites_destroy(cx, &objects)
}

pub fn small_plane_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.small_plane_sprites;
	sprites(cx, &objects, ArtStatic::small_plane_sprites)
}

pub fn small_plane_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.small_plane_sprites;
	sprites_destroy(cx, &objects)
}

pub fn movement_led_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.movement_led_sprites;
	sprites(cx, &objects, ArtStatic::movement_led_sprites)
}

pub fn movement_led_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.movement_led_sprites;
	sprites_destroy(cx, &objects)
}

pub fn menu_scroll_arrows_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.menu_scroll_arrows;
	sprites(cx, &objects, ArtStatic::menu_scroll_arrows)
}

pub fn menu_scroll_arrows_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.menu_scroll_arrows;
	sprites_destroy(cx, &objects)
}

pub fn title_button_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.title_button_sprites;
	sprites(cx, &objects, ArtStatic::title_button_sprites)
}

pub fn title_button_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.title_button_sprites;
	sprites_destroy(cx, &objects)
}

pub fn ok_button_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.ok_button_sprites;
	sprites(cx, &objects, ArtStatic::ok_button_sprites)
}

pub fn ok_button_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.ok_button_sprites;
	sprites_destroy(cx, &objects)
}

pub fn scroll_arrow_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.scroll_arrow_sprites;
	sprites(cx, &objects, ArtStatic::scroll_arrow_sprites)
}

pub fn scroll_arrow_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.scroll_arrow_sprites;
	sprites_destroy(cx, &objects)
}

pub fn small_scroll_arrow_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.small_scroll_arrow_sprites;
	sprites(cx, &objects, ArtStatic::small_scroll_arrow_sprites)
}

pub fn small_scroll_arrow_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.small_scroll_arrow_sprites;
	sprites_destroy(cx, &objects)
}

pub fn round_button_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.round_button_sprites;
	sprites(cx, &objects, ArtStatic::round_button_sprites)
}

pub fn round_button_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.round_button_sprites;
	sprites_destroy(cx, &objects)
}

pub fn city_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.city_sprites;
	sprites(cx, &objects, ArtStatic::city_sprites)
}

pub fn city_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.city_sprites;
	sprites_destroy(cx, &objects)
}

pub fn leader_pictures_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.leader_pictures;
	sprites(cx, &objects, ArtStatic::leader_pictures)
}

pub fn leader_pictures_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.leader_pictures;
	sprites_destroy(cx, &objects)
}
