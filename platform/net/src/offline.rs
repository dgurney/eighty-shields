//! Browsers have no UDP sockets. Keep the session stopped, including when
//! a save or a script requests multiplayer.
use crate::{Address, Description, Listener, Player, PlayerInfo, Status};

pub fn start() -> Status {
	Status::NotAllowed
}
pub fn stop() {}
pub fn host(_: &mut dyn Listener, _: Description, _: PlayerInfo) -> Status {
	Status::NotStarted
}
pub fn find_hosts(_: &[u8; 16], _: Option<Address>, _: &[u8]) -> Status {
	Status::NotStarted
}
pub fn stop_finding() {}
pub fn join(_: &mut dyn Listener, _: Address, _: PlayerInfo, _: &[u8], _: bool) -> Status {
	Status::NotStarted
}
pub fn stop_joining() {}
pub fn leave(_: &mut dyn Listener) -> Status {
	Status::NotStarted
}
pub fn send(_: Player, _: &[u8], _: bool) -> Status {
	Status::NotStarted
}
pub fn player_info(_: Player) -> Option<PlayerInfo> {
	None
}
pub fn set_local_info(_: PlayerInfo) -> Status {
	Status::NotStarted
}
pub fn description() -> Option<Description> {
	None
}
pub fn dispatch(_: &mut dyn Listener) {}
pub fn next_due_us() -> u64 {
	u64::MAX
}
pub fn take() {}
pub fn flush(_: u64) -> Result<(), String> {
	Ok(())
}
pub fn leave_silently() {}
pub fn wait_players(_: u32, _: u64) -> Result<(), String> {
	Err("multiplayer unavailable".into())
}
