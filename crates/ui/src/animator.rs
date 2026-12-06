//! The map's animation controller (the main screen's at its 0x2e1b8),
//! whose class is `animator_state`'s and whose functions are
//! `map::animator`'s and `map::animator_play`'s, with whether a player
//! sees a unit (`map::animator::unit_seen_by`) and the map's list to
//! redraw erased (`map::animator::map_list_erase`).

use crate::state::UiCx;

/// keep_cursor, the animator's flag that keeps the cursor as it is drawn
/// again (the animator's `keep_cursor`).
pub fn keep_cursor<'a>(cx: &'a mut UiCx<'_>) -> &'a mut u8 {
	&mut crate::map::animator::animator_mut(cx.ui).keep_cursor
}
