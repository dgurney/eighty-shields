//! The GameSpy SDK's peer calls of the multiplayer lobby. GameSpy's
//! servers are gone and LAN games use the platform's session, so a connect
//! always reports its failure on the next think, which lets the lobby fall
//! through to LAN discovery.

use crate::state::UiCx;

/// The callback a connect is given: the original's function pointers, by
/// their addresses.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ConnectCallback {
	/// `ui::gamespy_connecting_answer` (0x0053a4f0)
	gamespy_connecting_answer,
}

impl ConnectCallback {
	pub fn address(self) -> u32 {
		match self {
			ConnectCallback::gamespy_connecting_answer => {
				civ3_base::symbols::functions::gamespy_connecting_answer
			}
		}
	}

	/// The callback called with the peer, whether it connected, and the
	/// connect's parameter.
	pub fn call(self, cx: &mut UiCx<'_>, peer: u32, success: i32, param: u32) {
		match self {
			ConnectCallback::gamespy_connecting_answer => {
				crate::mp::gamespy_connecting::gamespy_connecting_answer(cx, peer, success, param)
			}
		}
	}
}

/// The pending connect that the next think answers: its peer, callback, and
/// callback parameter.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct PendingConnect {
	pub peer: u32,
	pub callback: Option<ConnectCallback>,
	pub param: u32,
}

/// The one peer's handle.
const peer_handle: u32 = 1;

/// (peerInitialize) The peer, no connect pending.
pub fn peer_initialize(cx: &mut UiCx<'_>, _callbacks: &[u32]) -> u32 {
	cx.ui.net.gamespy_pending = PendingConnect::default();
	peer_handle
}

/// (peerSetTitle) 1: the title taken.
pub fn peer_set_title(
	_cx: &mut UiCx<'_>,
	_peer: u32,
	_title: &[u8],
	_key: &[u8],
	_room_title: &[u8],
	_room_key: &[u8],
	_max_updates: u32,
	_b: &[u32],
	_a: &[u32],
) -> u32 {
	1
}

/// (peerConnect) The connect kept for the next think, which fails it; 0.
pub fn peer_connect(
	cx: &mut UiCx<'_>,
	peer: u32,
	_nick: &[u8],
	_profile_id: u32,
	_nick_error: u32,
	callback: Option<ConnectCallback>,
	param: u32,
	_blocking: u32,
) -> u32 {
	cx.ui.net.gamespy_pending = PendingConnect {
		peer,
		callback,
		param,
	};
	0
}

/// (peerThink) The pending connect of the peer answered as failed, taken
/// out first; 0.
pub fn peer_think(cx: &mut UiCx<'_>, peer: u32) -> u32 {
	let pending = cx.ui.net.gamespy_pending;
	if let Some(callback) = pending.callback
		&& pending.peer == peer
	{
		cx.ui.net.gamespy_pending = PendingConnect::default();
		callback.call(cx, pending.peer, 0, pending.param);
	}
	0
}

/// (peerIsConnected) Never.
pub fn peer_is_connected(_cx: &mut UiCx<'_>, _peer: u32) -> u32 {
	0
}

/// (peerShutdown) No connect pending; 0.
pub fn peer_shutdown(cx: &mut UiCx<'_>, _peer: u32) -> u32 {
	cx.ui.net.gamespy_pending = PendingConnect::default();
	0
}
