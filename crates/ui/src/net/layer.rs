//! The network layer (0x00499810 to 0x0049ca70, and the game's wrappers
//! of it from 0x0047b300), the game's side of a network session. The
//! original drives DirectPlay 8's peer through its COM objects; this one
//! calls the platform's session (`civ3_net`) directly, and its handler
//! takes the platform's events where the original's took DirectPlay's
//! messages. `layer` holds what talks to the session, `layer_state` the
//! layer's own state that the game reads (the queue of received messages,
//! the hosts found, the setup's slots of players gone) and `departures`
//! what the game does when a player has gone.
//!
//! What the layer keeps of the original's is what the game reads: the state
//! of the session (`GameState::multiplayer_state`), this machine's and the
//! host's ids, the queue that the poll takes messages from, the hosts that
//! the lobby lists, and what a host answers searches with. DirectPlay's
//! objects, its buffers and its statistics are gone: only the original's
//! network code named their globals.
//!
//! DirectPlay Voice is not implemented. The original's voice start-up fails
//! under it, as DirectPlay Voice's COM classes are not registered, and
//! every caller ignores the failure: voice_ready stays clear, and the voice
//! functions return DVERR_NOTINITIALIZED.
//!
//! Where the original calls one of DirectPlay's methods, this calls the
//! platform's call that stands for it, in the same order. Dropped with
//! DirectPlay's objects: its service providers, its addresses and their
//! URLs, its capabilities and connection statistics, the enumeration of the
//! session's players (0x009afd3c, which only the statistics read), and the
//! remarks that print only those (DPN_CAPS, DPN_SP_CAPS, HostAddr,
//! SelfAddr, the local host's addresses, NetQ and the connection's
//! figures), as no platform call stands for them. The remarks never print
//! in the remaster in any case: none of their groups is on, which only a /R
//! switch of the command line turns on (remark_parse_command_line,
//! 0x0058a981), and the remaster's command line is empty.
//!
//! The session's listener is the interface's context (`UiCx`), which the
//! platform's calls that deliver events take and which the window's pump
//! hands the platform's dispatch (`civ3_window::Game::network`): the
//! layer's handler of the session's events is `Listener` on `UiCx`.

use std::collections::{BTreeMap, BTreeSet, VecDeque};

use civ3_base::Fields;
use civ3_base::FixedString;
use civ3_base::crt::format::Arg;
use civ3_base::literals::source as literals;
use civ3_game::net::message::{HEAD_SIZE, MessageHead, MessageKind};
use civ3_game::net::multiplayer::LayerState;
use civ3_net::{Address, Answer, Description, Event, Listener, Player, PlayerInfo, Reason, Status};

use crate::mp_setup_screen::NetSetupWindow;
use crate::net::layer_state::{
	host_at, hosts_clear, received_drop_front, remark, remark_on, slot_add,
};
use crate::net::message::{head_bytes, read_head};
use crate::net::messages::Message;
use crate::net::setup_messages::SetupPlayerMessage;
use crate::state::UiCx;

/// The HRESULTs the layer returns, as the original's code and DirectPlay
/// make them.
pub mod hr {
	pub const OK: u32 = 0;
	/// DPNSUCCESS_PENDING
	pub const PENDING: u32 = 0x0015_800e;
	/// E_NOINTERFACE
	pub const NO_INTERFACE: u32 = 0x8000_4002;
	/// E_POINTER
	pub const POINTER: u32 = 0x8000_4003;
	/// E_INVALIDARG
	pub const INVALID_ARG: u32 = 0x8007_0057;
	/// REGDB_E_CLASSNOTREG
	pub const CLASS_NOT_REGISTERED: u32 = 0x8004_0154;
	pub const ALREADY_CONNECTED: u32 = 0x8015_8060;
	pub const ALREADY_INITIALIZED: u32 = 0x8015_8080;
	pub const BUFFER_TOO_SMALL: u32 = 0x8015_8100;
	pub const HOST_REJECTED: u32 = 0x8015_8260;
	pub const INVALID_ADDRESS: u32 = 0x8015_8370;
	pub const INVALID_HANDLE: u32 = 0x8015_8360;
	pub const INVALID_PLAYER: u32 = 0x8015_83b0;
	pub const NO_CONNECTION: u32 = 0x8015_8400;
	pub const NO_RESPONSE: u32 = 0x8015_8430;
	pub const NOT_ALLOWED: u32 = 0x8015_8440;
	pub const NOT_HOST: u32 = 0x8015_8450;
	pub const SESSION_FULL: u32 = 0x8015_84d0;
	pub const UNINITIALIZED: u32 = 0x8015_8500;
	pub const USER_CANCEL: u32 = 0x8015_8520;
	/// What the handler answers a search or a join with while the network
	/// object finds no machine's player (0x0049b9eb, 0x0049ba58).
	pub const REFUSED: u32 = 0x8015_8610;
	/// mp_close's of a layer never started (0x0049994f).
	pub const NOT_STARTED: u32 = 0x8015_8640;
	/// DirectPlay Voice's: not initialised (0x0049bcf9), and a target that
	/// is none of its players (0x0049bd76).
	pub const VOICE_NOT_INITIALIZED: u32 = 0x8015_0169;
	pub const VOICE_INVALID_TARGET: u32 = 0x8015_0087;
}

/// The DirectPlay ids the game knows a player by: the platform's, which
/// never makes 0 (`civ3_net::EVERYONE`).
pub type PlayerId = u32;

// ---------------------------------------------------------------- the queue of received messages

/// The layer's queue of the messages that came (`globals::mp_received`), a
/// std::deque<MessageHead*> that the handler appends each received message
/// to and the poll takes them from (0x0049b100). A message is its bytes,
/// head first, at least a head's. The deque's blocks of 0x400 pointers,
/// its map of them and its iterators are MSVC 6's storage of the elements,
/// which only the deque's own code reads and nothing walks or saves; the
/// elements are kept in their order here.
#[derive(Clone, Debug, Default)]
pub struct MessageDeque {
	/// 0x00, an empty class's byte, which nothing reads (0x0049b030)
	pub allocator: u8,
	/// The elements, first to last (the original's from `begin` to `end`).
	pub messages: VecDeque<Vec<u8>>,
	pub bytes: usize,
	/// 0x2c, `globals::mp_received_count`
	pub size: u32,
}

impl MessageDeque {
	/// A block of the deque: 0x400 pointers.
	pub const BLOCK_SIZE: i32 = 0x400;
}

// ---------------------------------------------------------------- the hosts found

/// DPN_APPLICATION_DESC as a host found describes its session: the found
/// host's entry keeps a copy, whose pointers are of no session of this
/// machine's (the original's point into DirectPlay's message, freed as its
/// handler returns), so nothing reads them.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Fields)]
#[save(none)]
pub struct SessionDescription {
	/// 0x00, 0x48
	pub size: u32,
	/// 0x04
	pub flags: u32,
	/// 0x08, the session's GUID
	pub instance: [u8; 16],
	/// 0x18
	pub application: [u8; 16],
	/// 0x28
	pub max_players: u32,
	/// 0x2c
	pub players: u32,
	/// 0x30
	pub name: u32,
	/// 0x34
	pub password: u32,
	/// 0x38
	pub reserved: u32,
	/// 0x3c
	pub reserved_size: u32,
	/// 0x40
	pub application_reserved: u32,
	/// 0x44
	pub application_reserved_size: u32,
}

/// A host that a search found (0x0049b680), with the host's answer after it.
#[derive(Clone, Debug, Default)]
pub struct HostEntry {
	/// 0x00, GetTickCount's when its last answer came; 0 for one whose
	/// answer changed size, which the next expiry drops.
	pub found_at: u32,
	/// 0x04, ms
	pub round_trip: u32,
	/// 0x08, the session's
	pub name: FixedString<0x40>,
	/// 0x48, the bytes after the entry
	pub reply: Vec<u8>,
	/// 0x4c
	pub reply_size: u32,
	/// 0x50, the host's address, an IDirectPlay8Address in the original; 0
	/// in the rewrite, which keeps the platform's (`host`).
	pub address: u32,
	/// 0x54
	pub description: SessionDescription,
	/// Host-only: the platform address of the host used when joining this entry.
	pub host: Address,
}

/// The hosts found (`globals::mp_hosts`), a std::list<HostEntry*>: the
/// entries in the list's order. Its sentinel node, which its static
/// initialiser makes and its exit's destructor frees, holds no entry.
#[derive(Clone, Debug, Default)]
pub struct HostList {
	/// 0x00, an empty class's byte (0x0049b441)
	pub allocator: u8,
	/// The nodes' entries, from the sentinel's next on.
	pub entries: Vec<HostEntry>,
	/// 0x08
	pub size: u32,
}

/// A found host's entry is kept for three of DirectPlay's enumeration
/// intervals since its last answer (0x0049b4e0, 0x0049ae60).
pub const HOST_KEPT_INTERVALS: u32 = 3;
/// TCP/IP's enumeration interval, DPN_SP_CAPS' dwDefaultEnumRetryInterval,
/// which the original takes from GetSPCaps (0x0049a54e) into
/// `mp_enum_interval`: DirectPlay's default.
pub const ENUM_INTERVAL_MS: u32 = 1500;

// ---------------------------------------------------------------- the session

/// An ASCII text as DirectPlay's wide characters.
const fn widen<const N: usize>(text: &[u8; N]) -> [u16; N] {
	let mut wide = [0u16; N];
	let mut k = 0;
	while k < N {
		wide[k] = text[k] as u16;
		k += 1;
	}
	wide
}

const STR_MP_DEFAULT_SESSION: [u16; 19] = widen(b"Mission Impossible\0");
const STR_MP_DESCRIPTION: &[u8] = b"%S - %d/%d flags:%X";
const STR_MP_JOIN_DATA: &[u8] = b"Firaxis";
const STR_MP_JOIN_REFUSAL: &[u8] = b"You are so uncool, get outa here";
const STR_MP_JOIN_WELCOME: &[u8] = b"You are a hipster, come on in";
const STR_MP_PORT: &[u8] = b"Port = %d";
const STR_MP_RECEIVE_BYTES: &[u8] = b"RecvBytes = %u";
const STR_MP_RECEIVE_CALLS: &[u8] = b"RecvCalls = %u";
const STR_MP_SEND_BYTES: &[u8] = b"SendBytes = %u";
const STR_MP_SEND_CALLS: &[u8] = b"SendCalls = %u";
const STR_MP_SENT: &[u8] = b"[%4d] %4d.%03d NetMsg[%d] to %d, size %d";
const STR_MP_TIME_ALIVE: &[u8] = b"TimeAlive = %u";

/// Host-only network session state (not an original global; ignored by state
/// walks and saves).
#[derive(Clone, Debug)]
pub struct Session {
	pub started: bool,
	/// The local player's information, SetPeerInfo's, which hosting and
	/// joining take.
	pub local: PlayerInfo,
	/// The layer's description (the original's at 0x009afccc), which
	/// hosting gives the session and which the description's read
	/// refreshes.
	pub description: Description,
	/// Where a join goes (the original's second address object,
	/// 0x009afd6c): none, a host found or the address given, or the
	/// device's copy, which hosting makes (0x0049a9c1).
	pub host_address: Option<Address>,
	/// The players' contexts, which the handler sets as each is created to
	/// the first four bytes of its name (0x0049b9b0) and which each received
	/// message's head takes (0x0049bc5f).
	pub contexts: BTreeMap<Player, u32>,
	/// The handles of the received messages' blocks that the layer has not
	/// been given back.
	pub buffers: BTreeSet<u32>,
	/// The count of the received messages' handles, which a saved game's
	/// held messages keep: the process's, which no close resets.
	pub next_buffer: u32,
	/// The tests' record of the bytes each send makes, sent or not.
	#[cfg(test)]
	pub sent: Vec<Vec<u8>>,
}

impl Default for Session {
	fn default() -> Self {
		Self {
			started: false,
			local: PlayerInfo::default(),
			description: Description::default(),
			host_address: None,
			contexts: BTreeMap::new(),
			buffers: BTreeSet::new(),
			next_buffer: 1,
			#[cfg(test)]
			sent: Vec::new(),
		}
	}
}

fn state(cx: &UiCx<'_>) -> LayerState {
	cx.gs.multiplayer_state
}

fn set_state(cx: &mut UiCx<'_>, s: LayerState) {
	cx.gs.multiplayer_state = s;
}

/// The HRESULT that DirectPlay's Connect gives for what the platform's join
/// gives: the game keeps it (`mp_join_result` and the joining screen's
/// result) and tells by its sign whether the join failed.
fn join_hresult(r: Status) -> u32 {
	match r {
		Status::Ok => hr::OK,
		Status::Pending => hr::PENDING,
		Status::NotStarted => hr::UNINITIALIZED,
		Status::AlreadyStarted => hr::ALREADY_INITIALIZED,
		Status::InSession => hr::ALREADY_CONNECTED,
		Status::NoSession => hr::NO_CONNECTION,
		Status::NotHost => hr::NOT_HOST,
		Status::NoPlayer => hr::INVALID_PLAYER,
		Status::NoResponse => hr::NO_RESPONSE,
		Status::NotAllowed => hr::NOT_ALLOWED,
		Status::SessionFull => hr::SESSION_FULL,
		Status::OtherBuild => hr::HOST_REJECTED,
		Status::UncomparedBuild => hr::HOST_REJECTED,
		Status::Cancelled => hr::USER_CANCEL,
	}
}

/// The DirectPlay values that the game keeps: DPNSESSION_MIGRATE_HOST, of a
/// found host's copy of its description, and DPNDESTROYPLAYERREASON_NORMAL,
/// _CONNECTIONLOST and _SESSIONTERMINATED, of a departed player's slot.
const SESSION_MIGRATE_HOST: u32 = 4;

fn destroy_reason(r: Reason) -> u32 {
	match r {
		Reason::Left => 1,
		Reason::ConnectionLost => 2,
		Reason::SessionEnded => 3,
	}
}

/// The game's strings as the session carries them: their bytes, to the NUL
/// or 0x104 of them, the most that the original widens for DirectPlay
/// (0x0049a93d) and narrows back (0x0049b939). Another machine's string may
/// hold anything; it is cut the same way.
const MAX_TEXT: usize = 0x104;

pub(crate) fn text(at: &[u8]) -> Vec<u8> {
	let end = at.iter().position(|&c| c == 0).unwrap_or(at.len());
	at[..end.min(MAX_TEXT)].to_vec()
}

/// The game's connect data: "Firaxis" with its NUL, eight bytes.
fn join_data() -> Vec<u8> {
	let mut data = STR_MP_JOIN_DATA.to_vec();
	data.push(0);
	data
}

/// A text with its NUL, as the original's answers carry them.
fn copy_text(text: &[u8]) -> Vec<u8> {
	let mut v = text.to_vec();
	v.push(0);
	v
}

/// The description read anew from the session (0x0049a000): DirectPlay's
/// GetApplicationDesc, which fails outside a session; its remark, which
/// prints DirectPlay's wide name, each byte widened with its sign.
fn get_game_description(cx: &mut UiCx<'_>) {
	let Some(d) = civ3_net::description() else {
		return;
	};
	cx.ui.net.session.description = d.clone();
	if remark_on(cx, 1) {
		let mut name: Vec<u16> = d.name.iter().map(|&c| i16::from(c as i8) as u16).collect();
		name.push(0);
		let flags = if d.migrate_host {
			SESSION_MIGRATE_HOST
		} else {
			0
		};
		remark(
			cx,
			1,
			STR_MP_DESCRIPTION,
			&[
				Arg::Wide(Some(&name)),
				Arg::Int(d.players),
				Arg::Int(d.max_players),
				Arg::Int(flags),
			],
		);
	}
}

/// The voice's start (0x0049c130) as it goes without DirectPlay Voice: its
/// players and their count cleared, voice not ready, and the preference
/// "Voice Quality" read and written back; where it asks for voice, the
/// voice test (0x0049bf80) fails at its CoCreateInstance as the class is
/// not registered. Every caller ignores the result.
fn voice_start(cx: &mut UiCx<'_>) -> u32 {
	cx.ui.net.voice_players = [0; 8];
	cx.ui.net.voice_ready = 0;
	cx.ui.net.voice_player_count = 0;
	let quality =
		civ3_game::prefs::read_and_write_int(&mut cx.rules(), literals::STR_VOICE_QUALITY, 0);
	if quality == 0 || quality as u32 > 7 {
		return hr::VOICE_NOT_INITIALIZED;
	}
	hr::CLASS_NOT_REGISTERED
}

/// What a join that has its result does next (0x0049acb2, 0x0049ad8e), and
/// hosting (0x0049aa49): the voice's start, the description read, and the
/// search for hosts ended (CancelAsyncOperation, DPNCANCEL_ENUM).
fn session_begun(cx: &mut UiCx<'_>) {
	voice_start(cx);
	get_game_description(cx);
	civ3_net::stop_finding();
}

/// The join of the session at the host's address as `name` (0x0049ab90):
/// this machine's player named, then the session's join with the game's
/// connect data, "Firaxis"; with `wait` the join's result is handled
/// first.
fn join(cx: &mut UiCx<'_>, name: &[u8], wait: u8) -> u32 {
	let Some(host) = cx.ui.net.session.host_address.clone() else {
		return hr::INVALID_ADDRESS;
	};
	cx.ui.net.session.local.name = text(name);
	let r = civ3_net::set_local_info(cx.ui.net.session.local.clone());
	if r != Status::Ok {
		return join_hresult(r);
	}
	set_state(cx, LayerState::LayerJoining);
	let data = join_data();
	let local = cx.ui.net.session.local.clone();
	let r = civ3_net::join(cx, host, local, &data, wait != 0);
	let joined = r == Status::Ok || r == Status::Pending;
	let result = join_hresult(r);
	cx.ui.net.mp_join_result = result;
	set_state(
		cx,
		if joined {
			LayerState::LayerJoined
		} else {
			LayerState::LayerStarted
		},
	);
	if joined && wait != 0 {
		session_begun(cx);
	}
	result
}

/// The join's address made from the host's name or address `host` and
/// `port` (0x0049a5d0).
fn set_host_address(cx: &mut UiCx<'_>, host: &[u8], port: u32) {
	cx.ui.net.session.host_address = Some(Address {
		host: String::from_utf8_lossy(civ3_base::text::until_nul(host)).into_owned(),
		port: port as u16,
	});
	remark(cx, 2, STR_MP_PORT, &[Arg::Int(port)]);
}

fn port_of(attempt: i32) -> u32 {
	0x8fe + u32::from(attempt % 2 != 0)
}

// ---------------------------------------------------------------- the handler

impl Listener for UiCx<'_> {
	fn event(&mut self, event: Event) {
		match event {
			Event::PlayerCreated(p) => on_create_player(self, p),
			Event::PlayerDestroyed(p, reason) => on_destroy_player(self, p, reason),
			Event::Received(p, data) => on_receive(self, p, data),
			Event::HostFound {
				description,
				host,
				round_trip_ms,
				reply,
			} => on_enum_hosts_response(self, &description, host, round_trip_ms, &reply),
			Event::JoinResult { result, .. } => {
				// DPNMSG_CONNECT_COMPLETE's result: a host's refusal is
				// DPNERR_HOSTREJECTEDCONNECTION.
				let result = if result == Status::NotAllowed {
					hr::HOST_REJECTED
				} else {
					join_hresult(result)
				};
				self.ui.net.mp_join_result = result;
			}
			Event::HostMigrated(p) => {
				self.ui.net.mp_host_id = p;
				if p == self.ui.net.mp_local_id {
					set_state(self, LayerState::LayerHost);
				}
			}
			// DPNMSG_TERMINATE_SESSION, which the original's handler
			// ignores: the players' departures say it.
			Event::SessionEnded(_) => {}
		}
	}

	/// DPNMSG_INDICATE_CONNECT (0x0049ba4e): a machine may join where the
	/// network object finds machines' players and its connect data is the
	/// game's, "Firaxis" (eight bytes, its NUL included), and is told so, or
	/// that it is not welcome. Connect data shorter than 8 bytes is refused
	/// rather than read past.
	fn join_query(&mut self, data: &[u8]) -> Answer {
		if self.gs.mp_peer.use_network_player_id == 0 {
			return Answer::default();
		}
		let ours = join_data();
		let game = data.len() >= ours.len() && data[..ours.len()] == ours[..];
		Answer {
			accept: game,
			reply: copy_text(if game {
				STR_MP_JOIN_WELCOME
			} else {
				STR_MP_JOIN_REFUSAL
			}),
		}
	}

	/// DPNMSG_ENUM_HOSTS_QUERY (0x0049b9e1): a search answered with the
	/// session's description (mp_set_search_reply's), where the network
	/// object finds machines' players.
	fn find_query(&mut self, _data: &[u8]) -> Answer {
		if self.gs.mp_peer.use_network_player_id == 0 {
			return Answer::default();
		}
		let net = &self.ui.net;
		let reply = match &net.mp_search_reply {
			Some(reply) => {
				let n = (net.mp_search_reply_size as usize).min(reply.len());
				let mut bytes = reply[..n].to_vec();
				bytes.resize(net.mp_search_reply_size as usize, 0);
				bytes
			}
			None => Vec::new(),
		};
		Answer {
			accept: true,
			reply,
		}
	}
}

/// DPNMSG_CREATE_PLAYER (0x0049b8b0): the host's and this machine's ids
/// noted, and the player added to the staging screen's records.
fn on_create_player(cx: &mut UiCx<'_>, player: Player) {
	let Some(info) = civ3_net::player_info(player) else {
		cx.ui.net.session.contexts.insert(player, 0);
		return;
	};
	if info.host {
		cx.ui.net.mp_host_id = player;
	}
	if info.local {
		cx.ui.net.mp_local_id = player;
	}
	let name = text(&info.name);
	let session = cx.ui.net_setup_window.id;
	NetSetupWindow::add_player(cx, session, &name, player);
	// The name's first four bytes, zeros after its end: the original copies
	// the name with its NUL into its frame (0x0049b934..0x0049b948), so
	// only a name of fewer than three characters leaves trailing stack
	// bytes in the original; zero-pad instead.
	let mut context = 0u32;
	for (k, &c) in name.iter().take(4).enumerate() {
		context |= u32::from(c) << (8 * k);
	}
	cx.ui.net.session.contexts.insert(player, context);
}

/// DPNMSG_DESTROY_PLAYER (0x0049bb40): the player's name, id and
/// DirectPlay's reason in the first free of the setup's slots, whose name
/// and id the poll's departures take; nothing reads the reason (stored at
/// 0x0047b34f).
fn on_destroy_player(cx: &mut UiCx<'_>, player: Player, reason: Reason) {
	if let Some(info) = civ3_net::player_info(player) {
		let name = text(&info.name);
		slot_add(cx, &name, player, destroy_reason(reason));
	}
	cx.ui.net.session.contexts.remove(&player);
}

// Only the transport identifies the sender. Check before queueing because
// the host can change while a command waits for its turn slice.
fn accepts_message(cx: &UiCx<'_>, sender: Player, data: &[u8]) -> bool {
	use MessageKind::*;
	use civ3_game::net::mp_player;
	use civ3_game::object_lifetimes::save_load;

	let net = &cx.ui.net;
	let head = read_head(data);
	if sender == 0 || data.len() < HEAD_SIZE as usize || head.size as usize != data.len() {
		return false;
	}
	let Some(kind) = crate::net::poll::message_kind(head.kind) else {
		return false;
	};
	if sender == net.mp_host_id {
		return true;
	}
	// A client sends its setup slot before launch and its screen player
	// afterwards. The setup puts the records in player order at launch.
	let from = head.from;
	if !(1..mp_player::ALL as i32).contains(&from) || net.id_of(from) != sender {
		return false;
	}
	// Several messages repeat the acting player in their first body word.
	let player: i32 = save_load(data, HEAD_SIZE);
	match kind {
		SetupGame | SetupCountdown | SetupSave | SetupFull | RulesFile | ScenarioFile
		| SetupRecords | SaveQuery | SaveGame | Resynch | TurnBegin | Metering | WhoseTurn
		| FactionUpkeep | CityUpkeep | TurnSlices | UpdateFlags => false,
		SetupPlayer => {
			let record = SetupPlayerMessage::from_bytes(data).record;
			record.slot == from && record.id == sender && record.kind == mp_player::REMOTE
		}
		Go | EndTurn | SaveReply => net.mp_local_id == net.mp_host_id && player == from,
		// A local wait dialog can time out another player before the
		// transport reports the disconnect, including the previous host.
		DropPlayer | EliminatePlayer => sender == net.mp_local_id || player == from,
		SetupLeave | SetupReady | TurnDone | Dialog | Pause | ContactCiv | CastDiploVote
		| MoveAutomatedUnits | TaxChange | SetResearching | TechQueueChange | UnitUpkeep
		| AiAction | BuildCity | MoveUnit | MoveIgnoreBlitz | UnitAction | GoTo
		| EspionageMission | UpgradeAll | MobilizationLevel | BuildLastUnit | CancelPeace
		| Revolution | NewGovernment | CityQueueChange => player == from,
		DiplomacyResponse => save_load::<i32>(data, HEAD_SIZE + 4) == from,
		_ => true,
	}
}

/// DPNMSG_RECEIVE (0x0049bc35): the message's head given its sender, its
/// buffer's handle and its sender's context, and the message queued.
fn on_receive(cx: &mut UiCx<'_>, player: Player, mut block: Vec<u8>) {
	let q = &cx.ui.net.mp_received;
	if q.messages.len() >= civ3_net::MAX_QUEUED_MESSAGES
		|| q.bytes + block.len() > civ3_net::MAX_QUEUED_BYTES
		|| !accepts_message(cx, player, &block)
	{
		return;
	}
	let session = &mut cx.ui.net.session;
	let handle = session.next_buffer;
	session.next_buffer = handle.wrapping_add(1);
	session.buffers.insert(handle);
	let context = *session.contexts.entry(player).or_insert(0);
	civ3_base::raw::store(&mut block, 0x1c, player);
	civ3_base::raw::store(&mut block, 0x20, handle);
	civ3_base::raw::store(&mut block, 0x24, context);
	crate::net::layer_state::push_received(cx, block);
}

/// DPNMSG_ENUM_HOSTS_RESPONSE (0x0049b680): the host's entry, by its
/// session's instance, given the answer where it is of the same size, else
/// marked to expire and a new entry made after the others.
fn on_enum_hosts_response(
	cx: &mut UiCx<'_>,
	d: &Description,
	host: Address,
	round_trip: u32,
	data: &[u8],
) {
	let name = text(&d.name);
	let at = civ3_core::timer::milliseconds();
	let size = data.len() as u32;
	let describe = |entry: &mut HostEntry| {
		entry.found_at = at;
		entry.round_trip = round_trip;
		let copy = &mut entry.description;
		copy.size = 0x48;
		copy.flags = if d.migrate_host {
			SESSION_MIGRATE_HOST
		} else {
			0
		};
		copy.instance = d.instance;
		copy.application = d.application;
		copy.max_players = d.max_players;
		copy.players = d.players;
		copy.name = 0;
		copy.password = 0;
		copy.reserved = 0;
		copy.reserved_size = d.reserved.len() as u32;
		copy.application_reserved = 0;
		copy.application_reserved_size = d.application_reserved.len() as u32;
		// lstrcpynA's of 0x40.
		entry.name.assign_capped(&name, 0x40);
		if size != 0 {
			entry.reply[..data.len()].copy_from_slice(data);
		}
	};
	let hosts = &mut cx.ui.net.mp_hosts;
	for entry in hosts.entries.iter_mut() {
		if entry.description.instance != d.instance {
			continue;
		}
		if entry.reply_size == size {
			describe(entry);
			return;
		}
		entry.found_at = 0;
		break;
	}
	let mut entry = HostEntry {
		address: 0,
		reply: vec![0; data.len()],
		reply_size: size,
		host,
		..HostEntry::default()
	};
	describe(&mut entry);
	hosts.entries.push(entry);
	hosts.size += 1;
}

// ---------------------------------------------------------------- the start and the close

/// (0x0047b560, mp_host_begin) The layer started for the application
/// `guid`: the session's network started with the layer's handler, the
/// session's description made, and a search for hosts on the local
/// network begun. `unused` is not read. The original's HRESULT, which no
/// caller reads, is not kept, nor are those of the next two.
pub fn host_begin(cx: &mut UiCx<'_>, guid: Option<&[u8; 16]>) {
	// The start-up (0x00499d00): the network started for the handler (the
	// original initializes its three critical sections first, which
	// nothing here needs), the description of a session that keeps going
	// when its host leaves, of eight players at most.
	if civ3_net::start() != Status::Ok {
		return;
	}
	let session = &mut cx.ui.net.session;
	session.started = true;
	session.description = Description {
		migrate_host: true,
		..Description::default()
	};
	if let Some(guid) = guid {
		session.description.application = *guid;
	}
	session.description.max_players = 8;
	// The default name is DirectPlay's wide string of ASCII.
	let default_name = &STR_MP_DEFAULT_SESSION;
	session.description.name = default_name[..default_name.len() - 1]
		.iter()
		.map(|&c| c as u8)
		.collect();
	set_state(cx, LayerState::LayerStarted);
	// The voice's test where the preferences ask for voice, which fails as
	// voice_start's does.
	civ3_game::prefs::read_and_write_int(&mut cx.rules(), literals::STR_VOICE_QUALITY, 0);
	// The device's address and its service provider's capabilities
	// (0x0049a460): of TCP/IP's, the enumeration interval that keeps hosts
	// found.
	cx.ui.net.mp_enum_interval = ENUM_INTERVAL_MS;
	// The search for the application's sessions on the local network,
	// without end (0x0049a6e0).
	hosts_clear(cx);
	cx.ui.net.session.host_address = None;
	let application = cx.ui.net.session.description.application;
	civ3_net::find_hosts(&application, None, &[]);
}

/// (0x00499940, mp_close) The session left, the network stopped and the
/// layer's state emptied. 0, or where the layer was not started its
/// HRESULT.
pub fn close(cx: &mut UiCx<'_>) -> u32 {
	if state(cx) == LayerState::LayerNone {
		return hr::NOT_STARTED;
	}
	if !cx.ui.net.session.started {
		return hr::NO_INTERFACE;
	}
	let net = &cx.ui.net;
	let alive = civ3_core::timer::milliseconds().wrapping_sub(net.mp_layer_started);
	let (received, received_bytes) = (net.mp_messages_received, net.mp_bytes_received);
	let (sent, sent_bytes) = (net.mp_messages_sent, net.mp_bytes_sent);
	remark(cx, 1, STR_MP_TIME_ALIVE, &[Arg::Int(alive)]);
	remark(cx, 1, STR_MP_RECEIVE_CALLS, &[Arg::Int(received)]);
	remark(cx, 1, STR_MP_RECEIVE_BYTES, &[Arg::Int(received_bytes)]);
	remark(cx, 1, STR_MP_SEND_CALLS, &[Arg::Int(sent)]);
	remark(cx, 1, STR_MP_SEND_BYTES, &[Arg::Int(sent_bytes)]);
	set_state(cx, LayerState::LayerClosing);
	// The voice's stop (0x0049c580), which has nothing to stop. The peer's
	// Close: the session left, every player's departure handled before it
	// returns, and the network stopped.
	civ3_net::leave(cx);
	civ3_net::stop();
	cx.ui.net.session.started = false;
	cx.ui.net.session.contexts.clear();
	civ3_core::timer::sleep(100);
	hosts_clear(cx);
	while cx.ui.net.mp_received.size != 0 {
		received_drop_front(cx);
	}
	// The peer's release, with the buffers of the messages that came.
	let session = &mut cx.ui.net.session;
	session.host_address = None;
	session.buffers.clear();
	set_state(cx, LayerState::LayerNone);
	let net = &mut cx.ui.net;
	net.mp_host_id = 0;
	net.mp_local_id = 0;
	net.session.description = Description::default();
	net.mp_messages_received = 0;
	net.mp_bytes_received = 0;
	net.mp_messages_sent = 0;
	net.mp_bytes_sent = 0;
	net.mp_layer_started = civ3_core::timer::milliseconds();
	net.mp_search_reply = None;
	net.mp_search_reply_size = 0;
	0
}

/// (0x0047b520, mp_host_end) mp_close.
pub fn host_end(cx: &mut UiCx<'_>) -> u32 {
	close(cx)
}

// ---------------------------------------------------------------- hosting and joining

/// (0x0049a920, mp_host_session) This machine's player named `player` and
/// a session named `name` hosted, the search ended.
pub fn host_game(cx: &mut UiCx<'_>, player: &[u8], name: &[u8]) {
	cx.ui.net.session.local.name = text(player);
	if civ3_net::set_local_info(cx.ui.net.session.local.clone()) != Status::Ok {
		return;
	}
	cx.ui.net.session.host_address = Some(Address::default());
	cx.ui.net.session.description.name = text(name);
	set_state(cx, LayerState::LayerHosting);
	let description = cx.ui.net.session.description.clone();
	let local = cx.ui.net.session.local.clone();
	let r = civ3_net::host(cx, description, local);
	let hosted = r == Status::Ok || r == Status::Pending;
	set_state(
		cx,
		if hosted {
			LayerState::LayerHost
		} else {
			LayerState::LayerStarted
		},
	);
	if hosted {
		session_begun(cx);
	}
}

/// (0x0049a850, mp_set_player_name) This machine's player named `name`.
pub fn set_peer_info(cx: &mut UiCx<'_>, name: &[u8]) {
	cx.ui.net.session.local.name = text(name);
	civ3_net::set_local_info(cx.ui.net.session.local.clone());
}

/// (0x0049ae60, mp_join_found_host) The session of the `index`th host
/// found joined as `name`, while its entry is fresh; with `wait` the
/// join's result is waited for.
pub fn join_game_by_index(cx: &mut UiCx<'_>, name: &[u8], index: i32, wait: u8) -> u32 {
	let Some(at) = host_at(cx, index) else {
		return hr::INVALID_ADDRESS;
	};
	let kept = (HOST_KEPT_INTERVALS.wrapping_mul(cx.ui.net.mp_enum_interval)) as i32;
	let entry = &cx.ui.net.mp_hosts.entries[at];
	if civ3_core::timer::milliseconds().wrapping_sub(entry.found_at) as i32 > kept {
		return hr::INVALID_ADDRESS;
	}
	cx.ui.net.session.host_address = Some(entry.host.clone());
	join(cx, name, wait)
}

/// (0x0049af20, mp_connect) The session at `address`, a host name or
/// address, on port 0x8fe or, for an odd `attempt`, 0x8ff, joined as
/// `name`.
pub fn join_game_by_address(
	cx: &mut UiCx<'_>,
	name: &[u8],
	address: &[u8],
	wait: u8,
	attempt: i32,
) -> u32 {
	set_host_address(cx, address, port_of(attempt));
	join(cx, name, wait)
}

/// (0x0049af60, mp_connect_ip) The same at the IPv4 address `ip`, its first
/// byte the first number.
pub fn join_game_by_ip(cx: &mut UiCx<'_>, name: &[u8], ip: u32, wait: u8, attempt: i32) -> u32 {
	// "%d.%d.%d.%d" of its bytes, from the first (0x0049af9d).
	let host = format!(
		"{}.{}.{}.{}",
		ip & 0xff,
		ip >> 8 & 0xff,
		ip >> 16 & 0xff,
		ip >> 24
	);
	let port = port_of(attempt);
	cx.ui.net.session.host_address = Some(Address {
		host,
		port: port as u16,
	});
	remark(cx, 2, STR_MP_PORT, &[Arg::Int(port)]);
	join(cx, name, wait)
}

/// (0x0049ad80, mp_join_complete) Where the join's result has come and is
/// 0, what a join that waited does after it (the search ended); the
/// result.
pub fn join_complete(cx: &mut UiCx<'_>) -> u32 {
	if cx.ui.net.mp_join_result == 0 {
		session_begun(cx);
	}
	cx.ui.net.mp_join_result
}

/// (0x0049c600, mp_cancel_connect) The join under way ended; its result
/// comes as cancelled. 0, as CancelAsyncOperation's.
pub fn cancel_connect(cx: &mut UiCx<'_>) -> u32 {
	if !cx.ui.net.session.started {
		return hr::UNINITIALIZED;
	}
	civ3_net::stop_joining();
	hr::OK
}

// ---------------------------------------------------------------- the messages

/// (0x0049b290, MessageHead::send) The message, its head and its body (the
/// bytes past the head that its size counts), sent as its head addresses
/// it: the layer's count of messages sent and the ms since it started in
/// its head, then the session's send of its size of bytes.
pub fn send(cx: &mut UiCx<'_>, head: &mut MessageHead, body: &[u8]) {
	let net = &mut cx.ui.net;
	let size = head.size;
	let sent = net.mp_messages_sent.wrapping_add(1);
	net.mp_messages_sent = sent;
	net.mp_bytes_sent = net.mp_bytes_sent.wrapping_add(head.size);
	head.sequence = sent;
	head.sent_at = civ3_core::timer::milliseconds().wrapping_sub(net.mp_layer_started);
	// DPNSEND_NOLOOPBACK of the head's flags. Its DPNSEND_SYNC (0x80000000)
	// changed only the HRESULT, which no caller reads.
	const NO_LOOPBACK: u32 = 0x20;
	let loopback = head.send_flags & NO_LOOPBACK == 0;
	let mut bytes = head_bytes(head).to_vec();
	bytes.extend_from_slice(body);
	bytes.resize(size as usize, 0);
	#[cfg(test)]
	net.session.sent.push(bytes.clone());
	let r = if net.session.started {
		civ3_net::send(head.peer_id, &bytes, loopback)
	} else {
		Status::NotStarted
	};
	if r == Status::Ok || r == Status::Pending {
		// The original's statistics of the session's players every ten
		// seconds, where the remarks of level 3 print, were DirectPlay's
		// (GetSendQueueInfo, GetConnectionInfo).
		remark_on(cx, 3);
		let at = head.sent_at;
		remark(
			cx,
			3,
			STR_MP_SENT,
			&[
				Arg::Int(head.sequence),
				Arg::Int(at / 1000),
				Arg::Int(at % 1000),
				Arg::Int(head.kind),
				Arg::Int(head.to as u32),
				Arg::Int(head.size),
			],
		);
	}
}

/// (0x0049b260, free_message) The received message's buffer given
/// back to the layer (DirectPlay's ReturnBuffer of the handle at its 0x20).
pub fn free_message(cx: &mut UiCx<'_>, message: &[u8]) -> u32 {
	let session = &mut cx.ui.net.session;
	if !session.started {
		return hr::UNINITIALIZED;
	}
	let handle: u32 = civ3_game::object_lifetimes::save_load(message, 0x20);
	if !session.buffers.remove(&handle) {
		return hr::INVALID_HANDLE;
	}
	0
}

/// The found host's entry at `at` forgotten (`HostEntry::forget`): its
/// address, as the original releases the entry's IDirectPlay8Address,
/// goes with the entry.
pub fn forget(entry: &mut HostEntry) {
	entry.host = Address::default();
}

#[cfg(test)]
mod tests;
