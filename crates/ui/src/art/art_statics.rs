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
	at_exit(cx, ExitDestroyer::Art(destroy))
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
	at_exit(cx, ExitDestroyer::Art(destroy))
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
	at_exit(cx, ExitDestroyer::Art(destroy))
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
	at_exit(cx, ExitDestroyer::Art(destroy))
}

/// The array's destructors, the last element first.
fn sprites_destroy(cx: &mut UiCx<'_>, objects: &[SpriteRef]) -> u32 {
	for &object in objects.iter().rev() {
		sprite_destroy(cx, object);
	}
	0
}

/// The interface's art statics, by the exit destructor each registers.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ArtStatic {
	PopupBorderCentreSurface,
	ProgressFrameBackground,
	PopupBackgroundSurface,
	ControlStyleBackgrounds,
	ForeignDealsSprite,
	ExitBoxSprite,
	HarbourIcon,
	AirportIcon,
	BarracksIcon,
	UnitOvalSprite,
	UnitOvalZoomedOutSprite,
	DomesticGoldIcon,
	PopupBorderBottom,
	PopupBorderBottomLeft,
	PopupBorderBottomRight,
	PopupBorderLeft,
	PopupBorderRight,
	PopupBorderTop,
	PopupBorderTopLeft,
	PopupBorderTopRight,
	ProgressBorderBottom,
	ProgressBorderBottomLeft,
	ProgressBorderBottomRight,
	ProgressBorderTop,
	ProgressBorderLeft,
	ProgressBorderRight,
	ProgressBorderTopLeft,
	ProgressBorderTopRight,
	ScrollTrackSprite,
	SliderTrackSprite,
	SmallScrollTrackSprite,
	ListBarSprite,
	ScrollThumbSprite,
	SmallScrollThumbSprite,
	WorkedElsewhereSprite,
	TitleBackgroundSprite,
	ForeignTradeTabSprite,
	ForeignTabSprite,
	AdvisorButtonSprites,
	ControlBorderBottoms,
	ControlBorderBottomLefts,
	ControlBorderBottomRights,
	ControlBorderLefts,
	ControlBorderRights,
	ControlBorderTops,
	ControlBorderTopLefts,
	ControlBorderTopRights,
	CloseButtonSprites,
	CheckBoxSprites,
	DestroyedCitySprites,
	ExitXSprites,
	CityIconSprites,
	AdvisorCloseSprites,
	PlaneSprites,
	SmallPlaneSprites,
	MovementLedSprites,
	MenuScrollArrows,
	TitleButtonSprites,
	OkButtonSprites,
	ScrollArrowSprites,
	SmallScrollArrowSprites,
	RoundButtonSprites,
	CitySprites,
	LeaderPictures,
}

impl ArtStatic {
	/// The static's exit destructor.
	pub fn destroy(self, cx: &mut UiCx<'_>) -> u32 {
		match self {
			ArtStatic::PopupBorderCentreSurface => popup_border_centre_surface_destroy(cx),
			ArtStatic::ProgressFrameBackground => progress_frame_background_destroy(cx),
			ArtStatic::PopupBackgroundSurface => popup_background_surface_destroy(cx),
			ArtStatic::ControlStyleBackgrounds => control_style_backgrounds_destroy(cx),
			ArtStatic::ForeignDealsSprite => foreign_deals_sprite_destroy(cx),
			ArtStatic::ExitBoxSprite => exit_box_sprite_destroy(cx),
			ArtStatic::HarbourIcon => harbour_icon_destroy(cx),
			ArtStatic::AirportIcon => airport_icon_destroy(cx),
			ArtStatic::BarracksIcon => barracks_icon_destroy(cx),
			ArtStatic::UnitOvalSprite => unit_oval_sprite_destroy(cx),
			ArtStatic::UnitOvalZoomedOutSprite => unit_oval_zoomed_out_sprite_destroy(cx),
			ArtStatic::DomesticGoldIcon => domestic_gold_icon_destroy(cx),
			ArtStatic::PopupBorderBottom => popup_border_bottom_destroy(cx),
			ArtStatic::PopupBorderBottomLeft => popup_border_bottom_left_destroy(cx),
			ArtStatic::PopupBorderBottomRight => popup_border_bottom_right_destroy(cx),
			ArtStatic::PopupBorderLeft => popup_border_left_destroy(cx),
			ArtStatic::PopupBorderRight => popup_border_right_destroy(cx),
			ArtStatic::PopupBorderTop => popup_border_top_destroy(cx),
			ArtStatic::PopupBorderTopLeft => popup_border_top_left_destroy(cx),
			ArtStatic::PopupBorderTopRight => popup_border_top_right_destroy(cx),
			ArtStatic::ProgressBorderBottom => progress_border_bottom_destroy(cx),
			ArtStatic::ProgressBorderBottomLeft => progress_border_bottom_left_destroy(cx),
			ArtStatic::ProgressBorderBottomRight => progress_border_bottom_right_destroy(cx),
			ArtStatic::ProgressBorderTop => progress_border_top_destroy(cx),
			ArtStatic::ProgressBorderLeft => progress_border_left_destroy(cx),
			ArtStatic::ProgressBorderRight => progress_border_right_destroy(cx),
			ArtStatic::ProgressBorderTopLeft => progress_border_top_left_destroy(cx),
			ArtStatic::ProgressBorderTopRight => progress_border_top_right_destroy(cx),
			ArtStatic::ScrollTrackSprite => scroll_track_sprite_destroy(cx),
			ArtStatic::SliderTrackSprite => slider_track_sprite_destroy(cx),
			ArtStatic::SmallScrollTrackSprite => small_scroll_track_sprite_destroy(cx),
			ArtStatic::ListBarSprite => list_bar_sprite_destroy(cx),
			ArtStatic::ScrollThumbSprite => scroll_thumb_sprite_destroy(cx),
			ArtStatic::SmallScrollThumbSprite => small_scroll_thumb_sprite_destroy(cx),
			ArtStatic::WorkedElsewhereSprite => worked_elsewhere_sprite_destroy(cx),
			ArtStatic::TitleBackgroundSprite => title_background_sprite_destroy(cx),
			ArtStatic::ForeignTradeTabSprite => foreign_trade_tab_sprite_destroy(cx),
			ArtStatic::ForeignTabSprite => foreign_tab_sprite_destroy(cx),
			ArtStatic::AdvisorButtonSprites => advisor_button_sprites_destroy(cx),
			ArtStatic::ControlBorderBottoms => control_border_bottoms_destroy(cx),
			ArtStatic::ControlBorderBottomLefts => control_border_bottom_lefts_destroy(cx),
			ArtStatic::ControlBorderBottomRights => control_border_bottom_rights_destroy(cx),
			ArtStatic::ControlBorderLefts => control_border_lefts_destroy(cx),
			ArtStatic::ControlBorderRights => control_border_rights_destroy(cx),
			ArtStatic::ControlBorderTops => control_border_tops_destroy(cx),
			ArtStatic::ControlBorderTopLefts => control_border_top_lefts_destroy(cx),
			ArtStatic::ControlBorderTopRights => control_border_top_rights_destroy(cx),
			ArtStatic::CloseButtonSprites => close_button_sprites_destroy(cx),
			ArtStatic::CheckBoxSprites => check_box_sprites_destroy(cx),
			ArtStatic::DestroyedCitySprites => destroyed_city_sprites_destroy(cx),
			ArtStatic::ExitXSprites => exit_x_sprites_destroy(cx),
			ArtStatic::CityIconSprites => city_icon_sprites_destroy(cx),
			ArtStatic::AdvisorCloseSprites => advisor_close_sprites_destroy(cx),
			ArtStatic::PlaneSprites => plane_sprites_destroy(cx),
			ArtStatic::SmallPlaneSprites => small_plane_sprites_destroy(cx),
			ArtStatic::MovementLedSprites => movement_led_sprites_destroy(cx),
			ArtStatic::MenuScrollArrows => menu_scroll_arrows_destroy(cx),
			ArtStatic::TitleButtonSprites => title_button_sprites_destroy(cx),
			ArtStatic::OkButtonSprites => ok_button_sprites_destroy(cx),
			ArtStatic::ScrollArrowSprites => scroll_arrow_sprites_destroy(cx),
			ArtStatic::SmallScrollArrowSprites => small_scroll_arrow_sprites_destroy(cx),
			ArtStatic::RoundButtonSprites => round_button_sprites_destroy(cx),
			ArtStatic::CitySprites => city_sprites_destroy(cx),
			ArtStatic::LeaderPictures => leader_pictures_destroy(cx),
		}
	}
}

pub fn popup_border_centre_surface_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_centre_surface;
	surface(cx, object, ArtStatic::PopupBorderCentreSurface)
}

pub fn popup_border_centre_surface_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_centre_surface;
	surface_destroy(cx, object)
}

pub fn progress_frame_background_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_frame_background;
	surface(cx, object, ArtStatic::ProgressFrameBackground)
}

pub fn progress_frame_background_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_frame_background;
	surface_destroy(cx, object)
}

pub fn popup_background_surface_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_background_surface;
	surface(cx, object, ArtStatic::PopupBackgroundSurface)
}

pub fn popup_background_surface_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_background_surface;
	surface_destroy(cx, object)
}

pub fn control_style_backgrounds_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_style_backgrounds;
	surfaces(cx, &objects, ArtStatic::ControlStyleBackgrounds)
}

pub fn control_style_backgrounds_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_style_backgrounds;
	surfaces_destroy(cx, &objects)
}

pub fn foreign_deals_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.foreign_deals_sprite;
	sprite(cx, object, ArtStatic::ForeignDealsSprite)
}

pub fn foreign_deals_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.foreign_deals_sprite;
	sprite_destroy(cx, object)
}

pub fn exit_box_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.exit_box_sprite;
	sprite(cx, object, ArtStatic::ExitBoxSprite)
}

pub fn exit_box_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.exit_box_sprite;
	sprite_destroy(cx, object)
}

pub fn harbour_icon_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.harbour_icon;
	sprite(cx, object, ArtStatic::HarbourIcon)
}

pub fn harbour_icon_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.harbour_icon;
	sprite_destroy(cx, object)
}

pub fn airport_icon_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.airport_icon;
	sprite(cx, object, ArtStatic::AirportIcon)
}

pub fn airport_icon_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.airport_icon;
	sprite_destroy(cx, object)
}

pub fn barracks_icon_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.barracks_icon;
	sprite(cx, object, ArtStatic::BarracksIcon)
}

pub fn barracks_icon_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.barracks_icon;
	sprite_destroy(cx, object)
}

pub fn unit_oval_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.unit_oval_sprite;
	sprite(cx, object, ArtStatic::UnitOvalSprite)
}

pub fn unit_oval_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.unit_oval_sprite;
	sprite_destroy(cx, object)
}

pub fn unit_oval_zoomed_out_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.unit_oval_zoomed_out_sprite;
	sprite(cx, object, ArtStatic::UnitOvalZoomedOutSprite)
}

pub fn unit_oval_zoomed_out_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.unit_oval_zoomed_out_sprite;
	sprite_destroy(cx, object)
}

pub fn domestic_gold_icon_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.domestic_gold_icon;
	sprite(cx, object, ArtStatic::DomesticGoldIcon)
}

pub fn domestic_gold_icon_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.domestic_gold_icon;
	sprite_destroy(cx, object)
}

pub fn popup_border_bottom_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_bottom;
	sprite(cx, object, ArtStatic::PopupBorderBottom)
}

pub fn popup_border_bottom_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_bottom;
	sprite_destroy(cx, object)
}

pub fn popup_border_bottom_left_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_bottom_left;
	sprite(cx, object, ArtStatic::PopupBorderBottomLeft)
}

pub fn popup_border_bottom_left_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_bottom_left;
	sprite_destroy(cx, object)
}

pub fn popup_border_bottom_right_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_bottom_right;
	sprite(cx, object, ArtStatic::PopupBorderBottomRight)
}

pub fn popup_border_bottom_right_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_bottom_right;
	sprite_destroy(cx, object)
}

pub fn popup_border_left_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_left;
	sprite(cx, object, ArtStatic::PopupBorderLeft)
}

pub fn popup_border_left_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_left;
	sprite_destroy(cx, object)
}

pub fn popup_border_right_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_right;
	sprite(cx, object, ArtStatic::PopupBorderRight)
}

pub fn popup_border_right_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_right;
	sprite_destroy(cx, object)
}

pub fn popup_border_top_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_top;
	sprite(cx, object, ArtStatic::PopupBorderTop)
}

pub fn popup_border_top_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_top;
	sprite_destroy(cx, object)
}

pub fn popup_border_top_left_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_top_left;
	sprite(cx, object, ArtStatic::PopupBorderTopLeft)
}

pub fn popup_border_top_left_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_top_left;
	sprite_destroy(cx, object)
}

pub fn popup_border_top_right_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_top_right;
	sprite(cx, object, ArtStatic::PopupBorderTopRight)
}

pub fn popup_border_top_right_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.popup_border_top_right;
	sprite_destroy(cx, object)
}

pub fn progress_border_bottom_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_bottom;
	sprite(cx, object, ArtStatic::ProgressBorderBottom)
}

pub fn progress_border_bottom_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_bottom;
	sprite_destroy(cx, object)
}

pub fn progress_border_bottom_left_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_bottom_left;
	sprite(cx, object, ArtStatic::ProgressBorderBottomLeft)
}

pub fn progress_border_bottom_left_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_bottom_left;
	sprite_destroy(cx, object)
}

pub fn progress_border_bottom_right_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_bottom_right;
	sprite(cx, object, ArtStatic::ProgressBorderBottomRight)
}

pub fn progress_border_bottom_right_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_bottom_right;
	sprite_destroy(cx, object)
}

pub fn progress_border_top_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_top;
	sprite(cx, object, ArtStatic::ProgressBorderTop)
}

pub fn progress_border_top_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_top;
	sprite_destroy(cx, object)
}

pub fn progress_border_left_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_left;
	sprite(cx, object, ArtStatic::ProgressBorderLeft)
}

pub fn progress_border_left_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_left;
	sprite_destroy(cx, object)
}

pub fn progress_border_right_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_right;
	sprite(cx, object, ArtStatic::ProgressBorderRight)
}

pub fn progress_border_right_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_right;
	sprite_destroy(cx, object)
}

pub fn progress_border_top_left_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_top_left;
	sprite(cx, object, ArtStatic::ProgressBorderTopLeft)
}

pub fn progress_border_top_left_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_top_left;
	sprite_destroy(cx, object)
}

pub fn progress_border_top_right_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_top_right;
	sprite(cx, object, ArtStatic::ProgressBorderTopRight)
}

pub fn progress_border_top_right_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.progress_border_top_right;
	sprite_destroy(cx, object)
}

pub fn scroll_track_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.scroll_track_sprite;
	sprite(cx, object, ArtStatic::ScrollTrackSprite)
}

pub fn scroll_track_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.scroll_track_sprite;
	sprite_destroy(cx, object)
}

pub fn slider_track_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.slider_track_sprite;
	sprite(cx, object, ArtStatic::SliderTrackSprite)
}

pub fn slider_track_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.slider_track_sprite;
	sprite_destroy(cx, object)
}

pub fn small_scroll_track_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.small_scroll_track_sprite;
	sprite(cx, object, ArtStatic::SmallScrollTrackSprite)
}

pub fn small_scroll_track_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.small_scroll_track_sprite;
	sprite_destroy(cx, object)
}

pub fn list_bar_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.list_bar_sprite;
	sprite(cx, object, ArtStatic::ListBarSprite)
}

pub fn list_bar_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.list_bar_sprite;
	sprite_destroy(cx, object)
}

pub fn scroll_thumb_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.scroll_thumb_sprite;
	sprite(cx, object, ArtStatic::ScrollThumbSprite)
}

pub fn scroll_thumb_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.scroll_thumb_sprite;
	sprite_destroy(cx, object)
}

pub fn small_scroll_thumb_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.small_scroll_thumb_sprite;
	sprite(cx, object, ArtStatic::SmallScrollThumbSprite)
}

pub fn small_scroll_thumb_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.small_scroll_thumb_sprite;
	sprite_destroy(cx, object)
}

pub fn worked_elsewhere_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.worked_elsewhere_sprite;
	sprite(cx, object, ArtStatic::WorkedElsewhereSprite)
}

pub fn worked_elsewhere_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.worked_elsewhere_sprite;
	sprite_destroy(cx, object)
}

pub fn title_background_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.title_background_sprite;
	sprite(cx, object, ArtStatic::TitleBackgroundSprite)
}

pub fn title_background_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.title_background_sprite;
	sprite_destroy(cx, object)
}

pub fn foreign_trade_tab_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.foreign_trade_tab_sprite;
	sprite(cx, object, ArtStatic::ForeignTradeTabSprite)
}

pub fn foreign_trade_tab_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.foreign_trade_tab_sprite;
	sprite_destroy(cx, object)
}

pub fn foreign_tab_sprite_initialize(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.foreign_tab_sprite;
	sprite(cx, object, ArtStatic::ForeignTabSprite)
}

pub fn foreign_tab_sprite_destroy(cx: &mut UiCx<'_>) -> u32 {
	let object = cx.ui.foreign_tab_sprite;
	sprite_destroy(cx, object)
}

pub fn advisor_button_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.advisor_button_sprites;
	sprites(cx, &objects, ArtStatic::AdvisorButtonSprites)
}

pub fn advisor_button_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.advisor_button_sprites;
	sprites_destroy(cx, &objects)
}

pub fn control_border_bottoms_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_bottoms;
	sprites(cx, &objects, ArtStatic::ControlBorderBottoms)
}

pub fn control_border_bottoms_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_bottoms;
	sprites_destroy(cx, &objects)
}

pub fn control_border_bottom_lefts_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_bottom_lefts;
	sprites(cx, &objects, ArtStatic::ControlBorderBottomLefts)
}

pub fn control_border_bottom_lefts_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_bottom_lefts;
	sprites_destroy(cx, &objects)
}

pub fn control_border_bottom_rights_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_bottom_rights;
	sprites(cx, &objects, ArtStatic::ControlBorderBottomRights)
}

pub fn control_border_bottom_rights_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_bottom_rights;
	sprites_destroy(cx, &objects)
}

pub fn control_border_lefts_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_lefts;
	sprites(cx, &objects, ArtStatic::ControlBorderLefts)
}

pub fn control_border_lefts_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_lefts;
	sprites_destroy(cx, &objects)
}

pub fn control_border_rights_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_rights;
	sprites(cx, &objects, ArtStatic::ControlBorderRights)
}

pub fn control_border_rights_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_rights;
	sprites_destroy(cx, &objects)
}

pub fn control_border_tops_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_tops;
	sprites(cx, &objects, ArtStatic::ControlBorderTops)
}

pub fn control_border_tops_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_tops;
	sprites_destroy(cx, &objects)
}

pub fn control_border_top_lefts_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_top_lefts;
	sprites(cx, &objects, ArtStatic::ControlBorderTopLefts)
}

pub fn control_border_top_lefts_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_top_lefts;
	sprites_destroy(cx, &objects)
}

pub fn control_border_top_rights_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_top_rights;
	sprites(cx, &objects, ArtStatic::ControlBorderTopRights)
}

pub fn control_border_top_rights_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.control_border_top_rights;
	sprites_destroy(cx, &objects)
}

pub fn close_button_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.close_button_sprites;
	sprites(cx, &objects, ArtStatic::CloseButtonSprites)
}

pub fn close_button_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.close_button_sprites;
	sprites_destroy(cx, &objects)
}

pub fn check_box_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.check_box_sprites;
	sprites(cx, &objects, ArtStatic::CheckBoxSprites)
}

pub fn check_box_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.check_box_sprites;
	sprites_destroy(cx, &objects)
}

pub fn destroyed_city_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.destroyed_city_sprites;
	sprites(cx, &objects, ArtStatic::DestroyedCitySprites)
}

pub fn destroyed_city_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.destroyed_city_sprites;
	sprites_destroy(cx, &objects)
}

pub fn exit_x_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.exit_x_sprites;
	sprites(cx, &objects, ArtStatic::ExitXSprites)
}

pub fn exit_x_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.exit_x_sprites;
	sprites_destroy(cx, &objects)
}

pub fn city_icon_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.city_icon_sprites;
	sprites(cx, &objects, ArtStatic::CityIconSprites)
}

pub fn city_icon_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.city_icon_sprites;
	sprites_destroy(cx, &objects)
}

pub fn advisor_close_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.advisor_close_sprites;
	sprites(cx, &objects, ArtStatic::AdvisorCloseSprites)
}

pub fn advisor_close_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.advisor_close_sprites;
	sprites_destroy(cx, &objects)
}

pub fn plane_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.plane_sprites;
	sprites(cx, &objects, ArtStatic::PlaneSprites)
}

pub fn plane_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.plane_sprites;
	sprites_destroy(cx, &objects)
}

pub fn small_plane_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.small_plane_sprites;
	sprites(cx, &objects, ArtStatic::SmallPlaneSprites)
}

pub fn small_plane_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.small_plane_sprites;
	sprites_destroy(cx, &objects)
}

pub fn movement_led_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.movement_led_sprites;
	sprites(cx, &objects, ArtStatic::MovementLedSprites)
}

pub fn movement_led_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.movement_led_sprites;
	sprites_destroy(cx, &objects)
}

pub fn menu_scroll_arrows_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.menu_scroll_arrows;
	sprites(cx, &objects, ArtStatic::MenuScrollArrows)
}

pub fn menu_scroll_arrows_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.menu_scroll_arrows;
	sprites_destroy(cx, &objects)
}

pub fn title_button_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.title_button_sprites;
	sprites(cx, &objects, ArtStatic::TitleButtonSprites)
}

pub fn title_button_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.title_button_sprites;
	sprites_destroy(cx, &objects)
}

pub fn ok_button_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.ok_button_sprites;
	sprites(cx, &objects, ArtStatic::OkButtonSprites)
}

pub fn ok_button_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.ok_button_sprites;
	sprites_destroy(cx, &objects)
}

pub fn scroll_arrow_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.scroll_arrow_sprites;
	sprites(cx, &objects, ArtStatic::ScrollArrowSprites)
}

pub fn scroll_arrow_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.scroll_arrow_sprites;
	sprites_destroy(cx, &objects)
}

pub fn small_scroll_arrow_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.small_scroll_arrow_sprites;
	sprites(cx, &objects, ArtStatic::SmallScrollArrowSprites)
}

pub fn small_scroll_arrow_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.small_scroll_arrow_sprites;
	sprites_destroy(cx, &objects)
}

pub fn round_button_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.round_button_sprites;
	sprites(cx, &objects, ArtStatic::RoundButtonSprites)
}

pub fn round_button_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.round_button_sprites;
	sprites_destroy(cx, &objects)
}

pub fn city_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.city_sprites;
	sprites(cx, &objects, ArtStatic::CitySprites)
}

pub fn city_sprites_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.city_sprites;
	sprites_destroy(cx, &objects)
}

pub fn leader_pictures_initialize(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.leader_pictures;
	sprites(cx, &objects, ArtStatic::LeaderPictures)
}

pub fn leader_pictures_destroy(cx: &mut UiCx<'_>) -> u32 {
	let objects = cx.ui.leader_pictures;
	sprites_destroy(cx, &objects)
}
