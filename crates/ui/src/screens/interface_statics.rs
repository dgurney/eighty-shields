//! The interface's static objects that the C runtime's table of
//! initialisers constructs before WinMain (the start-up has their order),
//! and the destructors they give atexit: the spaceship screen's colours,
//! what the advisors say, the cursor's sprites, the citizens' art, the
//! victory status, the preferences screen and a network game's join; and
//! the Campaigns screen's and the citizens' art's deleting destructors.

use civ3_base::literals::source::str_none;
use civ3_engine::flc::Sprite;
use civ3_engine::regions::WindowId;

use crate::advisors::AdvisorWords;
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::hall_of_fame_screen::CampaignScreen;
use crate::preferences_screen::AudioPreferences;
use crate::scenario_art::CitizenArt;
use crate::state::UiCx;
use crate::victory_status::VictoryStatus;

fn color(rgb: &mut [i32; 3], r: i32, g: i32, b: i32) {
	rgb[0] = r;
	rgb[1] = g;
	rgb[2] = b;
}

/// The spaceship screen's two colours, each its own static constructor,
/// and a copy of them that another of the screen's sources defines and
/// nothing reads.
pub fn spaceship_colors_initialize(cx: &mut UiCx<'_>) {
	color(&mut cx.ui.spaceship_colors[0], -0x44, 0x73, 0x34);
}
pub fn spaceship_ready_colors_initialize(cx: &mut UiCx<'_>) {
	color(&mut cx.ui.spaceship_colors[1], 0x17, 0x5d, 0x40);
}
pub fn unread_spaceship_colors_initialize(cx: &mut UiCx<'_>) {
	color(&mut cx.ui.unread_spaceship_colors[0], -0x44, 0x73, 0x34);
}
pub fn unread_spaceship_ready_colors_initialize(cx: &mut UiCx<'_>) {
	color(&mut cx.ui.unread_spaceship_colors[1], 0x17, 0x5d, 0x40);
}

/// What the advisors say, whose constructor is inlined: its vtable, and
/// its destructor, which only puts the class's vtable back, given atexit.
pub fn advisor_words_initialize(cx: &mut UiCx<'_>) -> u32 {
	cx.ui.advisor_words.vtable = civ3_base::vtable!(advisor_words_vtable);
	at_exit(cx, ExitDestroyer::advisor_words_destroy)
}
pub fn advisor_words_destroy(cx: &mut UiCx<'_>) {
	cx.ui.advisor_words.vtable = civ3_base::vtable!(advisor_words_vtable);
}

impl AdvisorWords {
	/// The advisors' words' scalar deleting destructor, slot 0 of their
	/// vtable: the destructor. The words are the interface state's member,
	/// which nothing deletes, so the block's freeing of bit 0 has nothing
	/// to free.
	pub fn delete_with(cx: &mut UiCx<'_>, _flags: u32) {
		advisor_words_destroy(cx);
	}
}

/// The cursor's sprites, each element constructed in order and destroyed
/// from the last, as the C runtime's iterators do.
pub fn cursor_sprites_initialize(cx: &mut UiCx<'_>) -> u32 {
	for sprite in cx.ui.cursor_sprites {
		cx.es.sprites[sprite] = Sprite::new();
	}
	at_exit(cx, ExitDestroyer::cursor_sprites_destroy)
}
pub fn cursor_sprites_destroy(cx: &mut UiCx<'_>) {
	for sprite in cx.ui.cursor_sprites.into_iter().rev() {
		let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
		lent.destruct(cx.es);
		cx.es.sprites[sprite] = lent;
	}
}

impl CitizenArt {
	/// The constructor at 0x004ac290: its vtable, its 0x208 sprites, and
	/// the two cached paths that the art loaders check emptied.
	pub fn construct(cx: &mut UiCx<'_>) {
		cx.ui.citizen_art.vtable = civ3_base::vtable!(citizen_art_vtable);
		for k in 0..CitizenArt::sprite_count {
			let sprite = cx.ui.citizen_art.sprites[k].0;
			cx.es.sprites[sprite] = Sprite::new();
		}
		let art = &mut cx.ui.citizen_art;
		art.heads_file.data_mut()[0] = 0;
		art.texts_file.data_mut()[0] = 0;
	}

	/// Its destructor, the sprites', from the last.
	pub fn destruct(cx: &mut UiCx<'_>) {
		cx.ui.citizen_art.vtable = civ3_base::vtable!(citizen_art_vtable);
		for k in (0..CitizenArt::sprite_count).rev() {
			let sprite = cx.ui.citizen_art.sprites[k].0;
			let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
			lent.destruct(cx.es);
			cx.es.sprites[sprite] = lent;
		}
	}

	/// Its scalar deleting destructor: the destructor. The art is the
	/// interface state's member, which nothing deletes, so the block's
	/// freeing of bit 0 has nothing to free.
	pub fn delete_with(cx: &mut UiCx<'_>, _flags: u32) {
		CitizenArt::destruct(cx);
	}
}

pub fn citizen_art_destroy(cx: &mut UiCx<'_>) -> u32 {
	CitizenArt::destruct(cx);
	0
}
pub fn citizen_art_initialize(cx: &mut UiCx<'_>) -> u32 {
	CitizenArt::construct(cx);
	at_exit(cx, ExitDestroyer::citizen_art_destroy)
}

pub fn victory_status_initialize(cx: &mut UiCx<'_>) -> u32 {
	let screen = cx.ui.victory_status.id;
	VictoryStatus::construct(cx, screen);
	at_exit(cx, ExitDestroyer::victory_status_destroy)
}
pub fn victory_status_destroy(cx: &mut UiCx<'_>) {
	let screen = cx.ui.victory_status.id;
	VictoryStatus::destruct(cx, screen);
}

pub fn preferences_initialize(cx: &mut UiCx<'_>) -> u32 {
	let screen = cx.ui.preferences_screen.id;
	AudioPreferences::construct(cx, screen);
	at_exit(cx, ExitDestroyer::preferences_destroy)
}
pub fn preferences_destroy(cx: &mut UiCx<'_>) -> u32 {
	let screen = cx.ui.preferences_screen.id;
	AudioPreferences::destruct(cx, screen);
	0
}

/// A network game's join: no name, nothing to connect to (the empty string
/// appended to what the loader left, zeros), not direct and not pending.
pub fn mp_join_initialize(cx: &mut UiCx<'_>) {
	let net = &mut cx.ui.net;
	net.mp_join_name.data_mut()[0] = 0;
	net.mp_join_connect.append(str_none.get());
	net.mp_join_direct = 0;
	net.mp_join_pending = 0;
}

impl CampaignScreen {
	/// `void delete_instance(uint32_t)`, slot 0x0: the campaign screen's
	/// deleting destructor.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		CampaignScreen::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}
	/// `void delete_owned(uint32_t)`: its form part's (0x274 into it).
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		CampaignScreen::delete_instance(cx, id, flags);
	}
}
