//! The network game's messages that the diplomacy screen's clicks send,
//! which `net::diplomacy_senders` defines; the clicks themselves are
//! `diplomacy::diplomacy_click`'s.

pub use crate::net::diplomacy_senders::{
	mp_send_accept_deal, mp_send_bounce_trespassers, mp_send_offer,
};
