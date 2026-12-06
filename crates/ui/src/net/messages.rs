//! The network game's messages that the senders make (`net::senders`), one
//! layout per kind of `civ3_game::net::message`: the head and the fields
//! that its sender writes. A field that the sender leaves unset is padding
//! of the layout, which a message made here holds as zeros.
//!
//! A message is a struct whose derived layout is the original's
//! (`#[derive(Fields)]`): its head first, then its fields at their offsets.
//! It goes out as its bytes ([`Message::to_bytes`]) and comes in from them
//! ([`Message::from_bytes`]).

use civ3_base::layout::{SavedFields, load_range, save_range};
use civ3_base::{Fields, FixedString};
use civ3_game::net::message::{MessageHead, MessageKind, head_size};
use civ3_game::state::Array;

/// A message's layout: its head, then its fields at their original offsets,
/// of the kind its sender makes it with.
pub trait Message: SavedFields + Default {
	/// The kind its sender makes it with.
	const kind: MessageKind;

	fn head(&mut self) -> &mut MessageHead;

	/// The message's size, as its sender makes it (mp_message_make's size,
	/// the original's `sizeof`).
	fn size() -> u32 {
		Self::LAYOUT.size
	}

	/// The message read from a received message's bytes. Another machine's
	/// message shorter than its layout reads zeros past its bytes, where
	/// the original's handler reads on past its block.
	fn from_bytes(bytes: &[u8]) -> Self {
		let mut message = Self::default();
		let end = (bytes.len() as u64).min(u64::from(Self::size())) as u32;
		load_range(&mut message, 0, end, &bytes[..end as usize]);
		message
	}

	/// Its bytes, the head's first, padding zero.
	fn to_bytes(&self) -> Vec<u8> {
		let mut bytes = vec![0; Self::size() as usize];
		save_range(self, 0, Self::size(), &mut bytes);
		bytes
	}

	/// The bytes past its head, which `message_send` sends after it.
	fn body(&self) -> Vec<u8> {
		self.to_bytes().split_off(head_size as usize)
	}
}

/// `Message` for layouts whose head is their field `head`, each of its kind.
macro_rules! messages {
	($($t:ty => $kind:ident),* $(,)?) => {$(
		impl $crate::net::messages::Message for $t {
			const kind: ::civ3_game::net::message::MessageKind =
				::civ3_game::net::message::MessageKind::$kind;
			fn head(&mut self) -> &mut ::civ3_game::net::message::MessageHead {
				&mut self.head
			}
		}
	)*};
}
pub(crate) use messages;

/// A city's rush (mp_send_hurry's): the city, the player that rushes it (the
/// screen player) and why, as city_hurry takes it.
#[derive(Clone, Debug, Default, Fields)]
pub struct HurryMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30, its id
	pub city: i32,
	/// 0x34
	pub player: i32,
	/// 0x38
	pub reason: i32,
}

/// A unit's new name (mp_send_unit_name's): the unit's id and the name, a C
/// string that the sender copies up to its NUL and the receiver
/// (0x0046f8b0's case, 0x004701a8) copies so into the unit's.
#[derive(Clone, Debug, Default, Fields)]
pub struct UnitNameMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34
	pub name: FixedString<0x3c>,
}

/// A unit woken (mp_unit_wake, 0x00471a20): the unit and where it was.
#[derive(Clone, Debug, Default, Fields)]
pub struct UnitWakeMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30, the unit's owner, which the sender writes and its handler does
	/// not read
	pub owner: i32,
	/// 0x34
	pub unit: i32,
	/// 0x38
	pub x: i32,
	/// 0x3c
	pub y: i32,
}

/// A unit's go-to (mp_send_goto, 0x00471b10): the unit's id, its destination
/// and where it was as the sender ordered it.
#[derive(Clone, Debug, Default, Fields)]
pub struct GoToMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30, the screen player, which the sender writes and its handler does
	/// not read
	pub player: i32,
	/// 0x34
	pub unit: i32,
	/// 0x38
	pub goto_x: i32,
	/// 0x3c
	pub goto_y: i32,
	/// 0x40
	pub x: i32,
	/// 0x44
	pub y: i32,
}

/// A player's rate moved by the slider (mp_send_rate_change, 0x00471de0): the
/// player, the change in tenths and which rate, science's where set, else
/// luxury's; tax takes up or gives what the others leave of the ten.
#[derive(Clone, Debug, Default, Fields)]
pub struct RateChangeMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub change: i32,
	/// 0x38
	pub science: u8,
}

/// A city's build queue changed (mp_send_queue_set's, from the city screen,
/// `crate::city::city_form_methods`): the city's owner and id, and the
/// item's type, its record, its row in the queue, whether it is added and
/// the selected row.
#[derive(Clone, Debug, Default, Fields)]
pub struct QueueSetMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30, the city's owner byte
	pub owner: i32,
	/// 0x34, its id
	pub city: i32,
	/// 0x38
	pub r#type: i32,
	/// 0x3c
	pub id: i32,
	/// 0x40
	pub row: i32,
	/// 0x44
	pub add: i32,
	/// 0x48
	pub selected: i32,
}

/// A city's new name (mp_send_city_name's): the city's id and the name, a
/// C string that the sender copies up to its NUL and the receiver
/// (0x0046f8b0's case, 0x0046faa7) copies with strncpy into the city's.
#[derive(Clone, Debug, Default, Fields)]
pub struct CityNameMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub city: i32,
	/// 0x34
	pub name: FixedString<0x100>,
}

/// A unit's orders set (mp_unit_set_state, 0x00472190): the unit's id, the
/// state, and the sender's screen player, which the handler leaves.
#[derive(Clone, Debug, Default, Fields)]
pub struct UnitSetStateMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34, Unit::State
	pub state: i32,
	/// 0x38
	pub player: i32,
}

/// A citizen's worker type changed (mp_send_specialist_type, 0x00472340): the
/// citizen's index in its city's citizens, the city and the CTZN record.
#[derive(Clone, Debug, Default, Fields)]
pub struct SpecialistTypeMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub citizen: i32,
	/// 0x34
	pub city: i32,
	/// 0x38
	pub worker_type: i32,
}

/// A spy's mission (mp_send_espionage's,
/// `civ3_game::diplomacy::espionage_missions`): the player (the screen
/// player), the mission's chance, the city's id, a dword that the missions
/// pass as -1, the cost, the mission and the spy's kind.
#[derive(Clone, Debug, Default, Fields)]
pub struct EspionageMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub chance: i32,
	/// 0x38
	pub city: i32,
	/// 0x3c
	pub unknown_3c: i32,
	/// 0x40
	pub cost: i32,
	/// 0x44
	pub mission: i32,
	/// 0x48
	pub spy_kind: i32,
}

/// A unit's command at a tile (mp_send_unit_target, 0x00472d80): the unit, the
/// tile and the main screen's mode of the command (MainScreen::unit_target),
/// and where the unit was.
#[derive(Clone, Debug, Default, Fields)]
pub struct UnitTargetMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34
	pub target_x: i32,
	/// 0x38
	pub target_y: i32,
	/// 0x3c
	pub mode: i32,
	/// 0x40
	pub x: i32,
	/// 0x44
	pub y: i32,
}

/// A player's revolution (mp_start_revolution's): the player.
#[derive(Clone, Debug, Default, Fields)]
pub struct StartRevolutionMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
}

/// A city's citizens changed (mp_send_city_citizens's,
/// `crate::city::city_citizens` and the city screen's draft): the city's
/// id, the specialist kind, the citizen's index and the worker's (each -1
/// for none) and a flag, a byte that the handler (0x00478350) never reads.
#[derive(Clone, Debug, Default, Fields)]
pub struct CityCitizensMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub city: i32,
	/// 0x34
	pub specialist: i32,
	/// 0x38
	pub citizen: i32,
	/// 0x3c
	pub worker: i32,
	/// 0x40
	pub flag: u8,
}

/// Every unit of a type upgraded (0x00473380's, from the military
/// advisor's upgrade of all, 0x0056aae0): the player and the unit type,
/// whose handler (0x0056af00) upgrades each of the player's units of that
/// type that can be.
#[derive(Clone, Debug, Default, Fields)]
pub struct UpgradeAllMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub unit_type: i32,
}

/// A player's mobilization (mp_send_mobilization's, the main screen's
/// cycle keys): the player and whether it mobilizes.
#[derive(Clone, Debug, Default, Fields)]
pub struct MobilizationMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub mobilized: i32,
}

/// A unit left its group (mp_send_leave_group's,
/// `civ3_game::unit::unit_move`): its id and tile.
#[derive(Clone, Debug, Default, Fields)]
pub struct LeaveGroupMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34
	pub x: i32,
	/// 0x38
	pub y: i32,
}

/// A city's governor (mp_send_governor's, `crate::city::governor`): the
/// city's id, the player, and the governor's settings, 14 dwords of the
/// general ones and 30 of production's.
#[derive(Clone, Debug, Default, Fields)]
pub struct GovernorMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub city: i32,
	/// 0x34
	pub player: i32,
	/// 0x38
	pub general: [i32; 14],
	/// 0x70
	pub production: [i32; 30],
}

/// A count of a relation between two players (mp_send_relation's,
/// `crate::diplomacy::diplomacy_deal` and
/// `crate::diplomacy::diplomacy_click`): from, to, which count and its
/// value.
#[derive(Clone, Debug, Default, Fields)]
pub struct RelationMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub from: i32,
	/// 0x34
	pub to: i32,
	/// 0x38
	pub which: i32,
	/// 0x3c
	pub value: i32,
}

/// Every deal between two players ended (mp_send_end_deals's): the
/// players.
#[derive(Clone, Debug, Default, Fields)]
pub struct EndDealsMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub other: i32,
}

/// A declaration of war (mp_send_war's): the player that declares it and
/// the one it is declared on.
#[derive(Clone, Debug, Default, Fields)]
pub struct WarMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub other: i32,
}

/// A unit made by the debug mode's command (mp_send_create_unit, 0x00473ea0):
/// where, and the main screen's debug_player, debug_type and
/// debug_experience at the sender.
#[derive(Clone, Debug, Default, Fields)]
pub struct CreateUnitMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub x: i32,
	/// 0x34
	pub y: i32,
	/// 0x38
	pub player: i32,
	/// 0x3c
	pub r#type: i32,
	/// 0x40
	pub experience: i32,
}

/// A unit's action shown to the others (mp_send_unit_action's,
/// `civ3_game::combat::air_combat` and `civ3_game::unit::unit_air`, and
/// mp_send_bombard's), which the handler queues with mp_queue_animation
/// (0x0046f8b0's case, which reads the two flags' bytes alone, 0x0046ffb9
/// and 0x0046ffcc): the unit's id, a second dword, the other unit's id or
/// -1, the kind of action, a flag, the tile, a second flag and the target's
/// id or -1 [guess: the dwords' meaning].
#[derive(Clone, Debug, Default, Fields)]
pub struct UnitActionMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34
	pub unknown_34: i32,
	/// 0x38
	pub other: i32,
	/// 0x3c
	pub action: i32,
	/// 0x40
	pub flag: u8,
	/// 0x44
	pub x: i32,
	/// 0x48
	pub y: i32,
	/// 0x4c
	pub flag_b: u8,
	/// 0x50
	pub target: i32,
}

/// A player whose turn the steps wait on (0x00474080's): the player, which its
/// caller also looks the machine of up (mp_slot_of_player, 0x00467e3b), and
/// which the handler makes the turn's player in a game of type 1 or marks done
/// in one of type 0 (0x0046f8b0's case).
#[derive(Clone, Debug, Default, Fields)]
pub struct StepDelayMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
}

/// The units of a unit's tile fortified (mp_send_fortify_all's): the
/// unit's id and tile.
#[derive(Clone, Debug, Default, Fields)]
pub struct FortifyAllMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34
	pub x: i32,
	/// 0x38
	pub y: i32,
}

/// The units of a unit's tile woken (mp_send_wake_all's): the unit's id
/// and tile.
#[derive(Clone, Debug, Default, Fields)]
pub struct WakeAllMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34
	pub x: i32,
	/// 0x38
	pub y: i32,
}

/// A city's rally point (mp_send_city_rally's): the city's id and the
/// tile, -1 for none.
#[derive(Clone, Debug, Default, Fields)]
pub struct CityRallyMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub city: i32,
	/// 0x34
	pub x: i32,
	/// 0x38
	pub y: i32,
}

/// A defensive bombard (mp_send_defensive_bombard's,
/// `civ3_game::combat::fight`): the bombarder's id and the attacker's.
#[derive(Clone, Debug, Default, Fields)]
pub struct DefensiveBombardMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub bombarder: i32,
	/// 0x34
	pub attacker: i32,
}

/// A nuclear attack (mp_send_nuke, 0x00474990): the unit, the tile, the unit
/// that shot it down (-1 for none) and whether it did, and the victims'
/// bytes that unit_nuke_blast takes, copied whole.
#[derive(Clone, Debug, Default, Fields)]
pub struct NukeMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34
	pub x: i32,
	/// 0x38
	pub y: i32,
	/// 0x3c
	pub sdi: i32,
	/// 0x40
	pub intercepted: i32,
	/// 0x44
	pub victims: [u8; 0x20],
}

/// A cruise missile at a tile (mp_send_missile_tile's,
/// `civ3_game::unit::unit_strikes`): the unit's id and the tile.
#[derive(Clone, Debug, Default, Fields)]
pub struct MissileTileMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34
	pub x: i32,
	/// 0x38
	pub y: i32,
}

/// A cruise missile's bombard (mp_send_missile_bombard's,
/// `civ3_game::unit::unit_strikes`): the unit's id and the direction.
#[derive(Clone, Debug, Default, Fields)]
pub struct MissileBombardMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34
	pub direction: i32,
}

/// An interception (mp_send_interception's, `civ3_game::unit::unit_air`):
/// the interceptor's id, the intercepted unit's and the tile.
#[derive(Clone, Debug, Default, Fields)]
pub struct InterceptionMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub interceptor: i32,
	/// 0x34
	pub unit: i32,
	/// 0x38
	pub x: i32,
	/// 0x3c
	pub y: i32,
}

/// An air unit's bombardment of a tile (mp_send_air_bombard, 0x00474d10): the
/// unit, the tile and the direction that fighter_bombard_tile takes.
#[derive(Clone, Debug, Default, Fields)]
pub struct AirBombardMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34
	pub x: i32,
	/// 0x38
	pub y: i32,
	/// 0x3c
	pub direction: i32,
}

/// The expression that a player chose on the diplomacy screen
/// (mp_send_expression, 0x00474df0, from the screen's keys and its radio
/// buttons, `crate::diplomacy::diplomacy_window` and
/// `crate::diplomacy::diplomacy_click`): the player, the other party and
/// the expression, 0 to 2, which DiplomacyForm::set_expression shows.
#[derive(Clone, Debug, Default, Fields)]
pub struct ExpressionMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub other: i32,
	/// 0x38
	pub expression: i32,
}

/// A change to "Always Build Previously Built Unit" sent when preferences
/// close (0x00588397). The player's city production reads the received flag
/// at 0x00436fe0.
#[derive(Clone, Debug, Default, Fields)]
pub struct PreferencesMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub set: u8,
}

/// The units that a transport carries woken (mp_send_wake_transported,
/// 0x00475180): the transport's id.
#[derive(Clone, Debug, Default, Fields)]
pub struct WakeTransportedMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub transport: i32,
}

/// A player's bulbs toward its research (mp_send_research, 0x00475390).
#[derive(Clone, Debug, Default, Fields)]
pub struct ResearchMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub bulbs: i32,
}

/// A player's elimination checked (0x00475590's): the player.
#[derive(Clone, Debug, Default, Fields)]
pub struct CheckEliminationMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
}

/// Bits of a player's contact with another set or cleared (mp_send_diplomacy,
/// 0x00475670).
#[derive(Clone, Debug, Default, Fields)]
pub struct DiplomacyMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub other: i32,
	/// 0x38, of Player::contact
	pub bits: u32,
	/// 0x3c, clear them, or set them where 0
	pub clear: u8,
}

/// A tile's improvements destroyed (mp_send_pillage, 0x00475750): whether by
/// a bombardment, the tile, the player that destroys them and the unit.
#[derive(Clone, Debug, Default, Fields)]
pub struct PillageMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub bombard: u8,
	/// 0x34
	pub x: i32,
	/// 0x38
	pub y: i32,
	/// 0x3c
	pub player: i32,
	/// 0x40
	pub unit: i32,
}

/// A unit's experience (mp_send_unit_experience's,
/// `civ3_game::combat::combat_credit`): its id, the new level and its tile.
#[derive(Clone, Debug, Default, Fields)]
pub struct UnitExperienceMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34
	pub experience: i32,
	/// 0x38
	pub x: i32,
	/// 0x3c
	pub y: i32,
}

/// Status bits of a unit set (mp_send_unit_status, 0x00475a60, the host's
/// credit of a combat, `civ3_game::combat::combat_credit`).
#[derive(Clone, Debug, Default, Fields)]
pub struct UnitStatusMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30, its id
	pub unit: i32,
	/// 0x34, of Unit::status
	pub bits: u32,
}

/// A unit's attack of a person's (mp_send_attack, 0x00475c20, from the move's
/// attack, `civ3_game::unit::unit_move`): the unit, its tile and the
/// direction of its attack.
#[derive(Clone, Debug, Default, Fields)]
pub struct AttackMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34
	pub x: i32,
	/// 0x38
	pub y: i32,
	/// 0x3c
	pub attack_direction: i32,
}

/// A deal's item ended (mp_send_end_deal_item's,
/// `crate::diplomacy::diplomacy_click`): the player, the other, the item's
/// kind, its id and its amount.
#[derive(Clone, Debug, Default, Fields)]
pub struct EndDealItemMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub other: i32,
	/// 0x38
	pub item_kind: i32,
	/// 0x3c
	pub id: i32,
	/// 0x40
	pub amount: i32,
}

/// The rally point of a city's landmass (mp_send_landmass_rally, 0x00475f70):
/// the city's id and the tile, dwords as the sender writes them, whose low
/// words the handler passes on (`crate::net::received::received_players`).
#[derive(Clone, Debug, Default, Fields)]
pub struct LandmassRallyMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub city: i32,
	/// 0x34
	pub x: i32,
	/// 0x38
	pub y: i32,
}

/// A unit loaded into a carrier (mp_send_rebase, 0x00476110): their ids.
#[derive(Clone, Debug, Default, Fields)]
pub struct RebaseMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34
	pub carrier: i32,
}

/// A unit teleported (mp_send_teleport's, the main screen's): the player
/// (the screen player), the unit's id, the tile, and the id of the unit it
/// goes by or -1; the handler does nothing with it (0x0046f8b0's case,
/// engine_noop_argument).
#[derive(Clone, Debug, Default, Fields)]
pub struct TeleportMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub unit: i32,
	/// 0x38
	pub x: i32,
	/// 0x3c
	pub y: i32,
	/// 0x40
	pub by: i32,
}

/// A unit's bombardment of a tile, as an order or as the main screen's
/// command (0x0047a990's, for the network's queue of animations,
/// 0x0046bf10): the unit, the tile, whether by the main screen's command
/// (MainScreen::unit_action's mode 0x1f), and where the unit was.
#[derive(Clone, Debug, Default, Fields)]
pub struct BombardTileMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34
	pub target_x: i32,
	/// 0x38
	pub target_y: i32,
	/// 0x3c
	pub by_command: u8,
	/// 0x40
	pub x: i32,
	/// 0x44
	pub y: i32,
}

/// A player's government set (0x0047a9d0 fills it for 0x0046cf40): the
/// player and the government.
#[derive(Clone, Debug, Default, Fields)]
pub struct GovernmentMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub government: i32,
}

/// A unit's attack (mp_send_battle's): the player (the screen player), the
/// unit's id, the direction it attacks in and its tile.
#[derive(Clone, Debug, Default, Fields)]
pub struct BattleMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub unit: i32,
	/// 0x38
	pub direction: i32,
	/// 0x3c
	pub x: i32,
	/// 0x40
	pub y: i32,
}

/// A tech unlocked (mp_unlock_technology's): the player, the tech and
/// player_unlock_technology's three flags, bytes, which the handler passes
/// on (0x00479c8e to 0x00479c95).
#[derive(Clone, Debug, Default, Fields)]
pub struct UnlockTechnologyMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub tech: i32,
	/// 0x38
	pub flags: [u8; 3],
}

/// A city to be abandoned by its owner (mp_send_abandon_city, 0x004742b0):
/// the city's id and the player, which the handler queues (MpAbandons).
#[derive(Clone, Debug, Default, Fields)]
pub struct AbandonCityMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub city: i32,
	/// 0x34
	pub player: i32,
}

/// The United Nations' election called (mp_un_election's): a byte per
/// player, whether it is a candidate, which the handler (0x00478fe0) runs
/// the vote with.
#[derive(Clone, Debug, Default, Fields)]
pub struct UnElectionMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub candidates: [u8; 32],
}

/// The host's order to save the game now (mp_save_game's), with no file: the
/// save's file name as the folder's search gives it and the GUID made for it,
/// under which each machine that handles it saves its own game (0x0046f8b0's
/// case).
#[derive(Clone, Debug, Default, Fields)]
pub struct SaveGameMessage {
	/// 0x000
	pub head: MessageHead,
	/// 0x030
	pub name: FixedString<0x100>,
	/// 0x130
	pub guid: [u8; 0x10],
}

/// A city founded (mp_send_build_city's): the screen player, the unit's
/// id and place, the name asked and the governor's settings the city
/// starts with, the capital's or the setup's, which the handler gives the
/// city that unit_found_city makes (0x004761e0).
#[derive(Clone, Debug, Default, Fields)]
pub struct BuildCityMessage {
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

/// A city's governor's settings (mp_send_city_owner, 0x00475240): the city,
/// the owner that set them, and City::governor, build_never and build_often.
#[derive(Clone, Debug, Default, Fields)]
pub struct CityOwnerMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub city: i32,
	/// 0x34
	pub owner: u32,
	/// 0x38
	pub governor: u32,
	/// 0x3c
	pub build_never: u32,
	/// 0x40
	pub build_often: u32,
}

/// A city's production switched (mp_send_production's): the city's owner,
/// the order's record, the city's id and the order's type.
#[derive(Clone, Debug, Default, Fields)]
pub struct ProductionMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30, the city's owner byte
	pub owner: i32,
	/// 0x34
	pub id: i32,
	/// 0x38
	pub city: i32,
	/// 0x3c
	pub r#type: i32,
}

/// A unit's move (mp_send_unit_moved's, a block of the heap): the player
/// (the screen player), the unit's id and its tile.
#[derive(Clone, Debug, Default, Fields)]
pub struct UnitMovedMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub unit: i32,
	/// 0x38
	pub x: i32,
	/// 0x3c
	pub y: i32,
}

/// A unit's state as its owner's machine has it (mp_send_unit, 0x004708b0):
/// the sender's screen player, the unit's id and its tile, of which the
/// handler reads the id alone.
#[derive(Clone, Debug, Default, Fields)]
pub struct UnitMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub unit: i32,
	/// 0x38
	pub x: i32,
	/// 0x3c
	pub y: i32,
}

/// A city's state (mp_send_city's, a block of the heap): the city's id,
/// which mp_forget_city looks for among the held messages.
#[derive(Clone, Debug, Default, Fields)]
pub struct CityMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub city: i32,
}

/// The host's step (mp_send_step's, a block of the heap): a head alone, whose
/// time names the step [guess].
#[derive(Clone, Debug, Default, Fields)]
pub struct StepMessage {
	/// 0x00
	pub head: MessageHead,
}

/// A command of a unit's (mp_send_unit_command, 0x004714c0, and 0x0046bf10):
/// the unit, the command (MainScreen::issue_command's) and where the unit
/// was.
#[derive(Clone, Debug, Default, Fields)]
pub struct UnitCommandMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30, the screen player, which the sender writes and its handler does
	/// not read
	pub player: i32,
	/// 0x34
	pub unit: i32,
	/// 0x38
	pub command: u32,
	/// 0x3c
	pub x: i32,
	/// 0x40
	pub y: i32,
}

/// A unit's joining of the units at a tile, an army's or a carrier's
/// (mp_send_join, 0x00473520): the unit, the tile, MainScreen::join's flag,
/// whether by air (MainScreen::join_air), and where the unit was.
#[derive(Clone, Debug, Default, Fields)]
pub struct JoinMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34
	pub target_x: i32,
	/// 0x38
	pub target_y: i32,
	/// 0x3c
	pub like: u8,
	/// 0x3d
	pub air: u8,
	/// 0x40
	pub x: i32,
	/// 0x44
	pub y: i32,
}

/// An air unit's action (mp_send_air_action's, the main screen's): the
/// unit's id, the tile, the action (1 to 7, the main screen's modes'), and
/// the unit's own tile.
#[derive(Clone, Debug, Default, Fields)]
pub struct AirActionMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34
	pub x: i32,
	/// 0x38
	pub y: i32,
	/// 0x3c
	pub action: i32,
	/// 0x40
	pub from_x: i32,
	/// 0x44
	pub from_y: i32,
}

/// The run of a player's unit orders asked of the others (mp_run_game's):
/// the player (the screen player), whose head's time is the player's mark
/// ((player * 5 + 0x20d) * 2) rather than the step's.
#[derive(Clone, Debug, Default, Fields)]
pub struct RunGameMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
}

/// The items of one side of a deal: 0x264 of three dwords each.
pub const deal_items: usize = 1836;

/// A trade agreed (mp_send_deal's, `crate::diplomacy::diplomacy_deal`): the
/// player, the other and the two sides' items, 0x264 of three dwords each,
/// the player's own (`ours`) first, then the other's, which the handler
/// applies (0x00477e90, player_apply_trade).
#[derive(Clone, Default, Fields)]
pub struct DealMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub other: i32,
	/// 0x38
	pub ours: Array<i32, deal_items>,
	/// 0x1ce8
	pub theirs: Array<i32, deal_items>,
}

messages! {
	HurryMessage => hurry,
	UnitNameMessage => unit_name,
	UnitWakeMessage => unit_wake,
	GoToMessage => go_to,
	RateChangeMessage => rate_change,
	QueueSetMessage => queue_set,
	CityNameMessage => city_name,
	UnitSetStateMessage => unit_set_state,
	SpecialistTypeMessage => specialist_type,
	EspionageMessage => espionage,
	UnitTargetMessage => unit_target,
	StartRevolutionMessage => start_revolution,
	CityCitizensMessage => city_citizens,
	UpgradeAllMessage => upgrade_all,
	MobilizationMessage => mobilization,
	LeaveGroupMessage => leave_group,
	GovernorMessage => governor,
	RelationMessage => relation,
	EndDealsMessage => end_deals,
	WarMessage => war,
	CreateUnitMessage => create_unit,
	UnitActionMessage => unit_action,
	StepDelayMessage => step_delay,
	FortifyAllMessage => fortify_all,
	WakeAllMessage => wake_all,
	CityRallyMessage => city_rally,
	DefensiveBombardMessage => defensive_bombard,
	NukeMessage => nuke,
	MissileTileMessage => missile_tile,
	MissileBombardMessage => missile_bombard,
	InterceptionMessage => interception,
	AirBombardMessage => air_bombard,
	ExpressionMessage => expression,
	PreferencesMessage => preferences,
	WakeTransportedMessage => wake_transported,
	ResearchMessage => research,
	CheckEliminationMessage => check_elimination,
	DiplomacyMessage => diplomacy,
	PillageMessage => pillage,
	UnitExperienceMessage => unit_experience,
	UnitStatusMessage => unit_status,
	AttackMessage => attack,
	EndDealItemMessage => end_deal_item,
	LandmassRallyMessage => landmass_rally,
	RebaseMessage => rebase,
	TeleportMessage => teleport,
	BombardTileMessage => unit_order,
	GovernmentMessage => government,
	BattleMessage => battle,
	UnlockTechnologyMessage => unlock_technology,
	AbandonCityMessage => abandon_city,
	UnElectionMessage => un_election,
	SaveGameMessage => save_game,
	BuildCityMessage => build_city,
	CityOwnerMessage => city_owner,
	ProductionMessage => production,
	UnitMovedMessage => unit_moved,
	UnitMessage => unit,
	CityMessage => city,
	StepMessage => step,
	UnitCommandMessage => unit_command,
	JoinMessage => join,
	AirActionMessage => air_action,
	RunGameMessage => run_game,
	DealMessage => deal,
}

#[cfg(test)]
mod tests;
