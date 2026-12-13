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
	assert_eq!(size::<HurryProductionMessage>(), 0x3c);
	assert_eq!(size::<RenameUnitMessage>(), 0x70);
	assert_eq!(size::<UnitActivateMessage>(), 0x40);
	assert_eq!(size::<GoToMessage>(), 0x48);
	assert_eq!(size::<TaxChangeMessage>(), 0x3c);
	assert_eq!(size::<CityQueueChangeMessage>(), 0x4c);
	assert_eq!(size::<CityRenameMessage>(), 0x134);
	assert_eq!(size::<ChangeOrderMessage>(), 0x3c);
	assert_eq!(size::<CitizenClickMessage>(), 0x3c);
	assert_eq!(size::<EspionageMissionMessage>(), 0x4c);
	assert_eq!(size::<ConstructToMessage>(), 0x48);
	assert_eq!(size::<RevolutionMessage>(), 0x34);
	assert_eq!(size::<RightClickCitizenMessage>(), 0x44);
	assert_eq!(size::<UpgradeAllMessage>(), 0x38);
	assert_eq!(size::<MobilizationLevelMessage>(), 0x38);
	assert_eq!(size::<StackRemoveMessage>(), 0x3c);
	assert_eq!(size::<ChangeGovernorMessage>(), 0xe8);
	assert_eq!(size::<SetMemoryMessage>(), 0x40);
	assert_eq!(size::<CancelPeaceMessage>(), 0x38);
	assert_eq!(size::<DeclareWarMessage>(), 0x38);
	assert_eq!(size::<CreateUnitMessage>(), 0x44);
	assert_eq!(size::<AnimationMessage>(), 0x54);
	assert_eq!(size::<WhoseTurnMessage>(), 0x34);
	assert_eq!(size::<FortifyAllMessage>(), 0x3c);
	assert_eq!(size::<WakeAllMessage>(), 0x3c);
	assert_eq!(size::<SetRallyPointMessage>(), 0x3c);
	assert_eq!(size::<BombardDefendMessage>(), 0x38);
	assert_eq!(size::<NukeDetonateMessage>(), 0x64);
	assert_eq!(size::<CruiseCleanupMessage>(), 0x3c);
	assert_eq!(size::<CruiseDetonateMessage>(), 0x38);
	assert_eq!(size::<InterceptionMessage>(), 0x40);
	assert_eq!(size::<BombingRunMessage>(), 0x40);
	assert_eq!(size::<DiploAdjustMoodMessage>(), 0x3c);
	assert_eq!(size::<BuildLastUnitMessage>(), 0x38);
	assert_eq!(size::<WakeTransportedMessage>(), 0x34);
	assert_eq!(size::<SetResearchingMessage>(), 0x38);
	assert_eq!(size::<EliminatePlayerMessage>(), 0x34);
	assert_eq!(size::<SetHistoryMessage>(), 0x40);
	assert_eq!(size::<CompleteBombardMessage>(), 0x44);
	assert_eq!(size::<PromoteMessage>(), 0x40);
	assert_eq!(size::<SetFlagsMessage>(), 0x38);
	assert_eq!(size::<AddUnitBattleMessage>(), 0x40);
	assert_eq!(size::<StopDealMessage>(), 0x44);
	assert_eq!(size::<SetContinentRallyPointMessage>(), 0x3c);
	assert_eq!(size::<LoadTransportMessage>(), 0x38);
	assert_eq!(size::<TeleportMessage>(), 0x44);
	assert_eq!(size::<BombardTileMessage>(), 0x48);
	assert_eq!(size::<NewGovernmentMessage>(), 0x38);
	assert_eq!(size::<MoveUnitMessage>(), 0x44);
	assert_eq!(size::<TechAchievedMessage>(), 0x3c);
	assert_eq!(size::<AbandonCityMessage>(), 0x38);
	assert_eq!(size::<CallDiploVoteMessage>(), 0x50);
	assert_eq!(size::<SaveGameMessage>(), 0x140);
	assert_eq!(size::<BuildCityMessage>(), 0x14c);
	assert_eq!(size::<GovernorSettingsMessage>(), 0x44);
	assert_eq!(size::<CityProductionMessage>(), 0x40);
	assert_eq!(size::<UnitUpkeepMessage>(), 0x40);
	assert_eq!(size::<AiActionMessage>(), 0x40);
	assert_eq!(size::<CityUpkeepMessage>(), 0x34);
	assert_eq!(size::<FactionUpkeepMessage>(), 0x30);
	assert_eq!(size::<UnitActionMessage>(), 0x44);
	assert_eq!(size::<StackMovementMessage>(), 0x48);
	assert_eq!(size::<CursorActionMessage>(), 0x48);
	assert_eq!(size::<MoveAutomatedUnitsMessage>(), 0x34);
	assert_eq!(size::<NewDealMessage>(), 0x3998);

	assert_eq!(size::<TurnDoneMessage>(), 0x3c);
	assert_eq!(size::<EndTurnMessage>(), 0x34);
	assert_eq!(size::<TurnBeginMessage>(), 0x34);
	assert_eq!(size::<MeteringMessage>(), 0x38);
	assert_eq!(size::<DialogMessage>(), 0x134);
	assert_eq!(size::<DropPlayerMessage>(), 0x34);
	assert_eq!(size::<ContactCivMessage>(), 0x38);
	assert_eq!(size::<DiplomacyResponseMessage>(), 0x3c);
	assert_eq!(size::<DiploExitMessage>(), 0x34);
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

	assert_eq!(size::<PalaceUpgradeMessage>(), 0xc4);
	assert_eq!(size::<UpdateFlagsMessage>(), 0x1030);
	assert_eq!(size::<AppendQueueMessage>(), 0x40);
	assert_eq!(size::<FoundCityMessage>(), 0x14c);
	assert_eq!(size::<AirdropMessage>(), 0x40);
	assert_eq!(size::<AirAttackMessage>(), 0x44);
	assert_eq!(size::<DeleteQueueAllMessage>(), 0x34);
	assert_eq!(size::<SpaceshipPopupMessage>(), 0x48);
	assert_eq!(size::<AcquireCityMessage>(), 0x38);
	assert_eq!(size::<TechQueueChangeMessage>(), 0x444);
	assert_eq!(size::<LockedAlliancePeaceMessage>(), 0x38);
	assert_eq!(size::<AcceptTradeMessage>(), 0x34);
	assert_eq!(size::<TradeUpdateMessage>(), 0x48);
	assert_eq!(size::<TurnSlicesMessage>(), 0x34);
	assert_eq!(size::<CastDiploVoteMessage>(), 0x38);
	assert_eq!(size::<CityMinimapClickedMessage>(), 0x3c);
	assert_eq!(size::<ReturnUnitsMessage>(), 0x38);
	assert_eq!(size::<FixDisorderMessage>(), 0x34);
	assert_eq!(size::<ScrapImprovementMessage>(), 0x3c);
}

#[test]
fn offsets() {
	assert_eq!(original_offset!(TaxChangeMessage, "science"), 0x38);
	assert_eq!(original_offset!(CityQueueChangeMessage, "selected"), 0x48);
	assert_eq!(original_offset!(RenameUnitMessage, "name"), 0x34);
	assert_eq!(
		original_offset!(RightClickCitizenMessage, "change_specialist"),
		0x40
	);
	assert_eq!(original_offset!(ChangeGovernorMessage, "production"), 0x70);
	assert_eq!(original_offset!(AnimationMessage, "auto_bombard"), 0x4c);
	assert_eq!(original_offset!(AnimationMessage, "bomber"), 0x50);
	assert_eq!(original_offset!(SetHistoryMessage, "clear"), 0x3c);
	assert_eq!(original_offset!(CompleteBombardMessage, "unit"), 0x40);
	assert_eq!(original_offset!(ChangeOrderMessage, "orders"), 0x34);
	assert_eq!(original_offset!(ConstructToMessage, "orders"), 0x3c);
	assert_eq!(original_offset!(TechAchievedMessage, "from_research"), 0x38);
	assert_eq!(original_offset!(TechAchievedMessage, "quiet"), 0x39);
	assert_eq!(
		original_offset!(TechAchievedMessage, "check_advancement"),
		0x3a
	);
	assert_eq!(original_offset!(SaveGameMessage, "guid"), 0x130);
	assert_eq!(original_offset!(BuildCityMessage, "governor"), 0x140);
	assert_eq!(original_offset!(StackMovementMessage, "air"), 0x3d);
	assert_eq!(original_offset!(StackMovementMessage, "x"), 0x40);
	assert_eq!(original_offset!(NewDealMessage, "theirs"), 0x1ce8);
	assert_eq!(original_offset!(DialogMessage, "text"), 0x34);
	assert_eq!(original_offset!(SetupChatMessage, "colour"), 0x134);
	assert_eq!(original_offset!(SaveQueryMessage, "guid"), 0x134);
	assert_eq!(original_offset!(SaveReplyMessage, "missing"), 0x34);
	assert_eq!(original_offset!(ScenarioFileMessage, "size"), 0x134);
	assert_eq!(original_offset!(PalaceUpgradeMessage, "built"), 0xc0);
	assert_eq!(original_offset!(TechQueueChangeMessage, "ring_type"), 0x34);
	assert_eq!(original_offset!(TechQueueChangeMessage, "items"), 0x44);
	assert_eq!(original_offset!(CityMinimapClickedMessage, "tile"), 0x34);
	assert_eq!(original_offset!(AirAttackMessage, "interceptor_won"), 0x40);
}

/// A message's bytes: its fields at their offsets, its padding zero; and a
/// message read back from fewer bytes than its layout reads zeros past them.
#[test]
fn bytes() {
	let mut m = AnimationMessage {
		unit: 7,
		animation_kind: 3,
		despawn_player: -1,
		action: 4,
		interceptor_won: 0xab,
		x: -1,
		y: 0x1234,
		auto_bombard: 1,
		bomber: -1,
		..Default::default()
	};
	m.head.kind = AnimationMessage::KIND as u32;
	m.head.size = AnimationMessage::size();
	let bytes = m.to_bytes();
	assert_eq!(bytes.len(), 0x54);
	assert_eq!(&bytes[0..8], &[0x54, 0, 0, 0, 0x3b, 0, 0, 0]);
	assert_eq!(&bytes[0x40..0x44], &[0xab, 0, 0, 0]);
	assert_eq!(&bytes[0x48..0x4c], &[0x34, 0x12, 0, 0]);
	assert_eq!(&bytes[0x4c..0x50], &[1, 0, 0, 0]);
	assert_eq!(m.body(), bytes[0x30..].to_vec());
	let back = AnimationMessage::from_bytes(&bytes);
	assert_eq!(back.to_bytes(), bytes);
	let short = AnimationMessage::from_bytes(&bytes[..0x46]);
	assert_eq!(short.interceptor_won, 0xab);
	assert_eq!(short.x, 0xffff);
	assert_eq!(short.y, 0);
	assert_eq!(short.bomber, 0);
}
