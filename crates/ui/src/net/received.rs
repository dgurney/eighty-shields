//! The network game's received messages (`net::received::*`): the handler
//! of each kind that 0x0046f8b0 hands a held message to, by its jump table
//! at 0x0047055c, once the step its head names has come
//! (`civ3_game::net::message`). Each handler is a function of the context
//! that takes the message it is handed.
//!
//! The messages' layouts here are those no sender of `net::messages` makes,
//! each the head and every field that its handler reads, at the size its
//! sender makes it (mp_message_make's size). A field of the sender's that
//! no handler reads is padding here.

use civ3_base::{Fields, FixedString};
use civ3_game::net::message::MessageHead;
use civ3_game::player::TechQueue;
use civ3_game::state::Array;

use crate::net::messages::messages;

pub mod received;
pub mod received_cities;
pub mod received_city_orders;
pub mod received_combat;
pub mod received_deals;
pub mod received_players;
pub mod received_step;
pub mod received_un;
pub mod received_units;
pub mod session_received;

/// A player's index that another machine's message gives, where it is one
/// of the 32: a handler of a message past them does nothing, where the
/// original reads and writes past the players.
pub(crate) fn player_at(player: i32) -> Option<usize> {
	usize::try_from(player)
		.ok()
		.filter(|&k| k < civ3_game::player::Leader::COUNT as usize)
}

/// A player's palace as it stands (mp_send_palace_upgrade, 0x00475830): the fields of
/// its record in globals::palaces (`civ3_game::palace`) that the handler
/// copies into it, all but its levels to build.
#[derive(Clone, Debug, Default, Fields)]
pub struct PalaceUpgradeMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub achievements: u32,
	/// 0x38
	pub parts: [i32; 32],
	/// 0xb8
	pub levels_offered: i32,
	/// 0xbc
	pub levels_built: i32,
	/// 0xc0
	pub built: u32,
}

/// The players' contacts (0x00476330 at the host's step, 0x00476716): each
/// player's 32 dwords of Leader::contact, of which the handler takes only the
/// first 8 of the first 8 players (0x0047a5a0..0x0047a5dd).
#[derive(Clone, Debug, Default, Fields)]
pub struct UpdateFlagsMessage {
	/// 0x000
	pub head: MessageHead,
	/// 0x030, by player and other
	pub contact: [[u32; 32]; 32],
}

impl UpdateFlagsMessage {
	/// The players and the others that the handler takes.
	pub const TAKEN: u32 = 8;
}

/// An order added to a city's queue (0x0046cf40, the host's turn of a city):
/// the city, then city_queue_add's index, id and type.
#[derive(Clone, Debug, Default, Fields)]
pub struct AppendQueueMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub city: i32,
	/// 0x34
	pub index: i32,
	/// 0x38
	pub id: i32,
	/// 0x3c
	pub r#type: i32,
}

/// A city founded by a unit (0x00470ee0, from the founding's command): the
/// sender's screen player, the unit, the tile, the city's name and the
/// governor's settings of the new city (the sender's capital's, or the
/// game's defaults: City::governor, build_never and build_often).
#[derive(Clone, Debug, Default, Fields)]
pub struct FoundCityMessage {
	/// 0x000
	pub head: MessageHead,
	/// 0x030
	pub player: i32,
	/// 0x034
	pub unit: i32,
	/// 0x038
	pub x: i32,
	/// 0x03c
	pub y: i32,
	/// 0x040
	pub name: FixedString<0x100>,
	/// 0x140
	pub governor: u32,
	/// 0x144
	pub build_never: u32,
	/// 0x148
	pub build_often: u32,
}

/// An airdrop's end (0x0046bf10): the unit, the tile and whether it drops
/// its passengers (unit_airdrop_passengers) or lands (unit_land_airdrop).
#[derive(Clone, Debug, Default, Fields)]
pub struct AirdropMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34
	pub x: i32,
	/// 0x38
	pub y: i32,
	/// 0x3c
	pub passengers: u8,
}

#[derive(Clone, Debug, Default, Fields)]
pub struct AirAttackMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub interceptor: i32,
	/// 0x34
	pub bomber: i32,
	/// 0x38
	pub x: i32,
	/// 0x3c
	pub y: i32,
	/// 0x40
	pub interceptor_won: u8,
}

/// A city's queue emptied (mp_send_delete_queue_all, 0x00474e60): the city.
#[derive(Clone, Debug, Default, Fields)]
pub struct DeleteQueueAllMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub city: i32,
}

/// A choice of the spaceship screen's (mp_send_spaceship_popup,
/// 0x00475b30): the city, another whose queue gives the part up and the
/// queue's entry and one (0 for its production), the part (an improvement),
/// the choice (`SpaceshipPopup`) and the player.
#[derive(Clone, Debug, Default, Fields)]
pub struct SpaceshipPopupMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub city: i32,
	/// 0x34
	pub other: i32,
	/// 0x38
	pub entry: i32,
	/// 0x3c
	pub part: i32,
	/// 0x40
	pub choice: i32,
	/// 0x44
	pub player: i32,
}

/// The choices of a `SpaceshipPopupMessage`, as the handler's jump table
/// (0x0047a418) takes them: the city shown, the part built now, next or
/// last.
pub mod spaceship_choice {
	pub const SHOW_CITY: i32 = 0;
	pub const BUILD_NOW: i32 = 1;
	pub const BUILD_NEXT: i32 = 2;
	pub const BUILD_LAST: i32 = 3;
}

/// A city that flips to another player by its culture (0x0046cf40, the
/// host's turn of a city): the player and the city.
#[derive(Clone, Debug, Default, Fields)]
pub struct AcquireCityMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub city: i32,
}

/// A player's research goals, as the science advisor queues them
/// (mp_send_tech_queue_change, 0x00471790): the player and a copy of its goals'
/// ring (Leader::research_goals), at 0x34.
#[derive(Clone, Default, Fields)]
pub struct TechQueueChangeMessage {
	/// 0x000
	pub head: MessageHead,
	/// 0x030
	pub player: i32,
	/// 0x034, the original ring's vtable word, which mp_send_tech_queue_change writes
	pub ring_type: u32,
	/// 0x038
	pub changed: u8,
	/// 0x03c
	pub start: i32,
	/// 0x040
	pub count: i32,
	/// 0x044
	pub items: Array<i32, 256>,
}

impl TechQueueChangeMessage {
	/// (0x0047a920, mp_goals_message_ring) The message's ring of goals,
	/// copied into a ring made empty (0x0047a960).
	pub fn tech_queue(&self) -> TechQueue {
		let mut out = TechQueue::new();
		out.changed = self.changed;
		out.start = self.start;
		out.count = self.count;
		for k in 0..256 {
			out.items[k] = self.items[k];
		}
		out
	}
}

/// Two players: an alliance's peace (mp_send_locked_alliance_peace, 0x00476040),
/// whose layout the end of their deals (mp_send_cancel_peace, 0x00473c30,
/// `CancelPeaceMessage`) shares.
#[derive(Clone, Debug, Default, Fields)]
pub struct LockedAlliancePeaceMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub other: i32,
}

/// A deal's acceptance on the diplomacy screen (mp_send_accept_trade,
/// 0x00472940): the player who accepts.
#[derive(Clone, Debug, Default, Fields)]
pub struct AcceptTradeMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
}

/// A change of the diplomacy screen's table (mp_send_trade_update, 0x004729c0): the
/// player who makes it, the offer's index in that side's list, its kind
/// (DiplomacyWindow::Category), sub and amount, and the change
/// (`offer_change`).
#[derive(Clone, Debug, Default, Fields)]
pub struct TradeUpdateMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub index: i32,
	/// 0x38
	pub category: i32,
	/// 0x3c
	pub sub: i32,
	/// 0x40
	pub amount: i32,
	/// 0x44
	pub change: i32,
}

/// The changes of an `TradeUpdateMessage`: an offer put on the table, one taken
/// off, or the table cleared.
pub mod offer_change {
	pub const PUT: i32 = 0;
	pub const WITHDRAW: i32 = 1;
	pub const CLEAR: i32 = 2;
}

/// The steps' interval, the host's at its step (0x00476330): the step's
/// interval (Civ3Peer::turn_slices_between_faction_upkeep), which the handler sets.
#[derive(Clone, Debug, Default, Fields)]
pub struct TurnSlicesMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub interval: i32,
}

/// A person's vote in it (0x00478fe0): the voter, the screen player of its
/// machine, and its choice, a candidate or 0 to abstain.
#[derive(Clone, Debug, Default, Fields)]
pub struct CastDiploVoteMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub voter: i32,
	/// 0x34
	pub choice: i32,
}

// The kinds that the held messages' switch (0x0046f8b0) handles itself,
// by their senders.

/// A city's tile worked or let go (mp_send_city_minimap_clicked, 0x00471940): the
/// city's area's tile and the city.
#[derive(Clone, Debug, Default, Fields)]
pub struct CityMinimapClickedMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x34
	#[layout(offset = 0x34)]
	pub tile: i32,
	/// 0x38
	pub city: i32,
}

/// The trespassers bounced (mp_send_return_units, 0x00473dd0): the
/// player and the other, whose units it bounces.
#[derive(Clone, Debug, Default, Fields)]
pub struct ReturnUnitsMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub other: i32,
}

/// A city's order restored (0x0046cf40, DISORDER_REPORT): the city.
#[derive(Clone, Debug, Default, Fields)]
pub struct FixDisorderMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub city: i32,
}

/// An improvement sold (mp_send_scrap_improvement, 0x004747f0): the city, the
/// improvement and city_sell_improvement's flag.
#[derive(Clone, Debug, Default, Fields)]
pub struct ScrapImprovementMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub city: i32,
	/// 0x34
	pub building: i32,
	/// 0x38
	pub set_status: u8,
}

messages! {
	PalaceUpgradeMessage => PalaceUpgrade,
	UpdateFlagsMessage => UpdateFlags,
	AppendQueueMessage => AppendQueue,
	FoundCityMessage => BuildCity,
	AirdropMessage => Airdrop,
	AirAttackMessage => AirAttack,
	DeleteQueueAllMessage => DeleteQueueAll,
	SpaceshipPopupMessage => SpaceshipPopup,
	AcquireCityMessage => AcquireCity,
	TechQueueChangeMessage => TechQueueChange,
	LockedAlliancePeaceMessage => LockedAlliancePeace,
	AcceptTradeMessage => AcceptTrade,
	TradeUpdateMessage => TradeUpdate,
	TurnSlicesMessage => TurnSlices,
	CastDiploVoteMessage => CastDiploVote,
	CityMinimapClickedMessage => CityMinimapClicked,
	ReturnUnitsMessage => ReturnUnits,
	FixDisorderMessage => FixDisorder,
	ScrapImprovementMessage => ScrapImprovement,
}

#[cfg(test)]
mod tests;
