//! The setup screen's message of the game's start that the setup's messages
//! have not: one layout a kind (`civ3_game::net::message::MessageKind`).

use civ3_base::Fields;
use civ3_game::net::message::MessageHead;

/// go (0x09): the game starts, sent by a client as it waits and by the host
/// as every client has (mp_setup_screen, 0x0049519a and 0x00495271), with
/// the sender's player.
#[derive(Clone, Debug, Default, Fields)]
pub struct GoMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
}

impl GoMessage {
	pub const size: u32 = 0x34;
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layout() {
		assert_eq!(GoMessage::LAYOUT.size, GoMessage::size);
		assert_eq!(
			civ3_base::layout::offset_of(&GoMessage::LAYOUT, "player"),
			0x30
		);
	}
}
