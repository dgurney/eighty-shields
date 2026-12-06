//! The declarations of the diplomacy screen's clicks and of the small
//! functions only its handler calls, which `diplomacy::diplomacy_click`
//! defines; the network game's messages it sends are
//! `net::diplomacy_senders`'.

pub use crate::diplomacy::diplomacy_click::{game_is_offline_mp, sprite_height, sprite_width};
pub use crate::net::diplomacy_senders::{
	mp_send_accept_deal, mp_send_bounce_trespassers, mp_send_offer,
};
