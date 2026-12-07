//! Checks network message sizes and field offsets against original layouts.

use civ3_base::original_offset;

use super::*;
use crate::net::received::*;
use crate::net::session_messages::*;
use crate::net::setup_messages::*;

fn size<M: Message>() -> u32 {
	M::size()
}

#[test]
fn sizes() {
	assert_eq!(size::<HurryMessage>(), 0x3c);
	assert_eq!(size::<UnitNameMessage>(), 0x70);
	assert_eq!(size::<UnitWakeMessage>(), 0x40);
	assert_eq!(size::<GoToMessage>(), 0x48);
	assert_eq!(size::<RateChangeMessage>(), 0x3c);
	assert_eq!(size::<QueueSetMessage>(), 0x4c);
	assert_eq!(size::<CityNameMessage>(), 0x134);
	assert_eq!(size::<UnitSetStateMessage>(), 0x3c);
	assert_eq!(size::<SpecialistTypeMessage>(), 0x3c);
	assert_eq!(size::<EspionageMessage>(), 0x4c);
	assert_eq!(size::<UnitTargetMessage>(), 0x48);
	assert_eq!(size::<StartRevolutionMessage>(), 0x34);
	assert_eq!(size::<CityCitizensMessage>(), 0x44);
	assert_eq!(size::<UpgradeAllMessage>(), 0x38);
	assert_eq!(size::<MobilizationMessage>(), 0x38);
	assert_eq!(size::<LeaveGroupMessage>(), 0x3c);
	assert_eq!(size::<GovernorMessage>(), 0xe8);
	assert_eq!(size::<RelationMessage>(), 0x40);
	assert_eq!(size::<EndDealsMessage>(), 0x38);
	assert_eq!(size::<WarMessage>(), 0x38);
	assert_eq!(size::<CreateUnitMessage>(), 0x44);
	assert_eq!(size::<UnitActionMessage>(), 0x54);
	assert_eq!(size::<StepDelayMessage>(), 0x34);
	assert_eq!(size::<FortifyAllMessage>(), 0x3c);
	assert_eq!(size::<WakeAllMessage>(), 0x3c);
	assert_eq!(size::<CityRallyMessage>(), 0x3c);
	assert_eq!(size::<DefensiveBombardMessage>(), 0x38);
	assert_eq!(size::<NukeMessage>(), 0x64);
	assert_eq!(size::<MissileTileMessage>(), 0x3c);
	assert_eq!(size::<MissileBombardMessage>(), 0x38);
	assert_eq!(size::<InterceptionMessage>(), 0x40);
	assert_eq!(size::<AirBombardMessage>(), 0x40);
	assert_eq!(size::<ExpressionMessage>(), 0x3c);
	assert_eq!(size::<PreferencesMessage>(), 0x38);
	assert_eq!(size::<WakeTransportedMessage>(), 0x34);
	assert_eq!(size::<ResearchMessage>(), 0x38);
	assert_eq!(size::<CheckEliminationMessage>(), 0x34);
	assert_eq!(size::<DiplomacyMessage>(), 0x40);
	assert_eq!(size::<PillageMessage>(), 0x44);
	assert_eq!(size::<UnitExperienceMessage>(), 0x40);
	assert_eq!(size::<UnitStatusMessage>(), 0x38);
	assert_eq!(size::<AttackMessage>(), 0x40);
	assert_eq!(size::<EndDealItemMessage>(), 0x44);
	assert_eq!(size::<LandmassRallyMessage>(), 0x3c);
	assert_eq!(size::<RebaseMessage>(), 0x38);
	assert_eq!(size::<TeleportMessage>(), 0x44);
	assert_eq!(size::<BombardTileMessage>(), 0x48);
	assert_eq!(size::<GovernmentMessage>(), 0x38);
	assert_eq!(size::<BattleMessage>(), 0x44);
	assert_eq!(size::<UnlockTechnologyMessage>(), 0x3c);
	assert_eq!(size::<AbandonCityMessage>(), 0x38);
	assert_eq!(size::<UnElectionMessage>(), 0x50);
	assert_eq!(size::<SaveGameMessage>(), 0x140);
	assert_eq!(size::<BuildCityMessage>(), 0x14c);
	assert_eq!(size::<CityOwnerMessage>(), 0x44);
	assert_eq!(size::<ProductionMessage>(), 0x40);
	assert_eq!(size::<UnitMovedMessage>(), 0x40);
	assert_eq!(size::<UnitMessage>(), 0x40);
	assert_eq!(size::<CityMessage>(), 0x34);
	assert_eq!(size::<StepMessage>(), 0x30);
	assert_eq!(size::<UnitCommandMessage>(), 0x44);
	assert_eq!(size::<JoinMessage>(), 0x48);
	assert_eq!(size::<AirActionMessage>(), 0x48);
	assert_eq!(size::<RunGameMessage>(), 0x34);
	assert_eq!(size::<DealMessage>(), 0x3998);

	assert_eq!(size::<GoReplyMessage>(), 0x3c);
	assert_eq!(size::<EndTurnMessage>(), 0x34);
	assert_eq!(size::<TurnBeginMessage>(), 0x34);
	assert_eq!(size::<LatencyMessage>(), 0x38);
	assert_eq!(size::<ChatMessage>(), 0x134);
	assert_eq!(size::<SlotJoinedMessage>(), 0x34);
	assert_eq!(size::<AudienceMessage>(), 0x38);
	assert_eq!(size::<AudienceReplyMessage>(), 0x3c);
	assert_eq!(size::<EndAudienceMessage>(), 0x34);
	assert_eq!(size::<PauseMessage>(), 0x38);

	assert_eq!(size::<SetupPlayerMessage>(), 0x66c);
	assert_eq!(size::<SetupGameMessage>(), 0x3c0);
	assert_eq!(size::<SetupChatMessage>(), 0x138);
	assert_eq!(size::<SetupLeaveMessage>(), 0x34);
	assert_eq!(size::<SetupReadyMessage>(), 0x34);
	assert_eq!(size::<SetupRecordsMessage>(), 0x384c);
	assert_eq!(size::<SaveQueryMessage>(), 0x144);
	assert_eq!(size::<SaveReplyMessage>(), 0x38);
	assert_eq!(size::<RulesFileMessage>(), RulesFileMessage::DATA_AT);
	assert_eq!(size::<ScenarioFileMessage>(), ScenarioFileMessage::DATA_AT);
	assert_eq!(size::<SetupSaveMessage>(), SetupSaveMessage::DATA_AT);
	assert_eq!(size::<ResynchMessage>(), ResynchMessage::DATA_AT);

	assert_eq!(size::<PalaceMessage>(), 0xc4);
	assert_eq!(size::<ContactsMessage>(), 0x1030);
	assert_eq!(size::<QueueAddMessage>(), 0x40);
	assert_eq!(size::<FoundCityMessage>(), 0x14c);
	assert_eq!(size::<AirdropMessage>(), 0x40);
	assert_eq!(size::<InterceptedMessage>(), 0x44);
	assert_eq!(size::<ClearQueueMessage>(), 0x34);
	assert_eq!(size::<SpaceshipChoiceMessage>(), 0x48);
	assert_eq!(size::<CaptureCityMessage>(), 0x38);
	assert_eq!(size::<GoalsMessage>(), 0x444);
	assert_eq!(size::<AlliancePeaceMessage>(), 0x38);
	assert_eq!(size::<AcceptDealMessage>(), 0x34);
	assert_eq!(size::<OfferMessage>(), 0x48);
	assert_eq!(size::<IntervalMessage>(), 0x34);
	assert_eq!(size::<UnVoteMessage>(), 0x38);
	assert_eq!(size::<WorkTileMessage>(), 0x3c);
	assert_eq!(size::<BounceTrespassersMessage>(), 0x38);
	assert_eq!(size::<CityRestoreOrderMessage>(), 0x34);
	assert_eq!(size::<SellImprovementMessage>(), 0x3c);
}

#[test]
fn offsets() {
	assert_eq!(original_offset!(RateChangeMessage, "science"), 0x38);
	assert_eq!(original_offset!(QueueSetMessage, "selected"), 0x48);
	assert_eq!(original_offset!(UnitNameMessage, "name"), 0x34);
	assert_eq!(original_offset!(CityCitizensMessage, "flag"), 0x40);
	assert_eq!(original_offset!(GovernorMessage, "production"), 0x70);
	assert_eq!(original_offset!(UnitActionMessage, "flag_b"), 0x4c);
	assert_eq!(original_offset!(UnitActionMessage, "target"), 0x50);
	assert_eq!(original_offset!(DiplomacyMessage, "clear"), 0x3c);
	assert_eq!(original_offset!(PillageMessage, "unit"), 0x40);
	assert_eq!(original_offset!(UnlockTechnologyMessage, "flags"), 0x38);
	assert_eq!(original_offset!(SaveGameMessage, "guid"), 0x130);
	assert_eq!(original_offset!(BuildCityMessage, "governor"), 0x140);
	assert_eq!(original_offset!(JoinMessage, "air"), 0x3d);
	assert_eq!(original_offset!(JoinMessage, "x"), 0x40);
	assert_eq!(original_offset!(DealMessage, "theirs"), 0x1ce8);
	assert_eq!(original_offset!(ChatMessage, "text"), 0x34);
	assert_eq!(original_offset!(SetupChatMessage, "colour"), 0x134);
	assert_eq!(original_offset!(SaveQueryMessage, "guid"), 0x134);
	assert_eq!(original_offset!(SaveReplyMessage, "missing"), 0x34);
	assert_eq!(original_offset!(ScenarioFileMessage, "size"), 0x134);
	assert_eq!(original_offset!(PalaceMessage, "built"), 0xc0);
	assert_eq!(original_offset!(GoalsMessage, "ring_type"), 0x34);
	assert_eq!(original_offset!(GoalsMessage, "items"), 0x44);
	assert_eq!(original_offset!(WorkTileMessage, "tile"), 0x34);
	assert_eq!(
		original_offset!(InterceptedMessage, "interceptor_won"),
		0x40
	);
}

/// A message's bytes: its fields at their offsets, its padding zero; and a
/// message read back from fewer bytes than its layout reads zeros past them.
#[test]
fn bytes() {
	let mut m = UnitActionMessage {
		unit: 7,
		unknown_34: 3,
		other: -1,
		action: 4,
		flag: 0xab,
		x: -1,
		y: 0x1234,
		flag_b: 1,
		target: -1,
		..Default::default()
	};
	m.head.kind = UnitActionMessage::KIND as u32;
	m.head.size = UnitActionMessage::size();
	let bytes = m.to_bytes();
	assert_eq!(bytes.len(), 0x54);
	assert_eq!(&bytes[0..8], &[0x54, 0, 0, 0, 0x3b, 0, 0, 0]);
	assert_eq!(&bytes[0x40..0x44], &[0xab, 0, 0, 0]);
	assert_eq!(&bytes[0x48..0x4c], &[0x34, 0x12, 0, 0]);
	assert_eq!(&bytes[0x4c..0x50], &[1, 0, 0, 0]);
	assert_eq!(m.body(), bytes[0x30..].to_vec());
	let back = UnitActionMessage::from_bytes(&bytes);
	assert_eq!(back.to_bytes(), bytes);
	let short = UnitActionMessage::from_bytes(&bytes[..0x46]);
	assert_eq!(short.flag, 0xab);
	assert_eq!(short.x, 0xffff);
	assert_eq!(short.y, 0);
	assert_eq!(short.target, 0);
}
