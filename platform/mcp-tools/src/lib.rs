#![forbid(unsafe_code)]
//! The tools: their arguments as JSON Schema (from the types below and their
//! comments, which agents read), checked here, and their requests to the
//! game's thread, whose answers become the tools' results.

use std::sync::mpsc;

use base64::Engine as _;
use base64::engine::general_purpose::STANDARD;
use rmcp::handler::server::router::tool::ToolRouter;
use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::{CallToolResult, ContentBlock, Implementation, ServerCapabilities, ServerConfig};
use rmcp::service::RequestContext;
use rmcp::{ErrorData, RoleServer, ServerHandler, schemars, tool, tool_handler, tool_router};
use serde::Deserialize;
use tokio::sync::oneshot;

/// A part of a tool's answer.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Part {
	Text(String),
	Png(Vec<u8>),
}

/// A tool's answer: its parts, or why it failed.
pub type Reply = Result<Vec<Part>, String>;

/// A tool call for the game's thread to run.
pub struct Call {
	pub request: Request,
	reply: oneshot::Sender<Reply>,
}

impl Call {
	/// Whether the client has gone (it closed its connection or cancelled),
	/// so that nobody would read the answer.
	pub fn abandoned(&self) -> bool {
		self.reply.is_closed()
	}

	pub fn answer(self, reply: Reply) {
		// A client that has gone takes no answer.
		let _ = self.reply.send(reply);
	}
}

/// A mouse button.
#[derive(Clone, Copy, Debug, Default, Deserialize, PartialEq, Eq, schemars::JsonSchema)]
#[serde(rename_all = "snake_case")]
pub enum Button {
	#[default]
	Left,
	Right,
	Middle,
}

/// One input action. Points are the game screen's pixels, as screenshots show
/// them.
#[derive(Clone, Debug, Deserialize, PartialEq, Eq, schemars::JsonSchema)]
#[serde(tag = "type", rename_all = "snake_case", deny_unknown_fields)]
pub enum Action {
	/// A click of a mouse button at a point (the pointer moves there first).
	Click {
		x: u16,
		y: u16,
		#[serde(default)]
		button: Button,
	},
	/// Two left clicks at a point, close enough together to be a double
	/// click.
	DoubleClick { x: u16, y: u16 },
	/// A mouse button pressed at a point and held: with move and mouse_up, a
	/// drag.
	MouseDown {
		x: u16,
		y: u16,
		#[serde(default)]
		button: Button,
	},
	/// A held mouse button released at a point.
	MouseUp {
		x: u16,
		y: u16,
		#[serde(default)]
		button: Button,
	},
	/// The pointer moved to a point.
	Move { x: u16, y: u16 },
	/// A key pressed and released: an SDL key name such as "Return",
	/// "Escape", "Space", "Up", "Keypad 8", "F1", "a" or "1", after any of
	/// "ctrl+", "shift+" and "alt+" (as in "ctrl+s").
	Key { key: String },
	/// Text typed: letters, digits and spaces.
	Type { text: String },
	/// The mouse wheel turned at the pointer: positive notches roll it away
	/// from the player (up), negative towards (down), at most 273 either way.
	Scroll { notches: i32 },
	/// A pause of the game's time before the next action, in milliseconds
	/// (at most 600000).
	Pause { ms: u64 },
	/// The window's close button. The game may ask to confirm; on the main
	/// menu it exits at once, before it can answer.
	Close,
}

/// What a call waits for after its input.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Wait {
	/// Nothing: the answer comes once the input is queued.
	None,
	/// The game waiting for input again (half a second of it), within the
	/// time limit in milliseconds.
	Idle(u64),
	/// The screen to differ from how it was as the wait began.
	Change(u64),
	/// The screen to stay the same for half a second.
	Stable(u64),
}

/// What a tool asks of the game's thread.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Request {
	/// The screen, as a PNG image.
	Screenshot,
	/// Input as a player gives it, in order, then a wait, then (where
	/// `screenshot`) the screen.
	Input {
		actions: Vec<Action>,
		wait: Wait,
		screenshot: bool,
	},
	/// The game, players, and windows shown.
	GameState,
	Units {
		player: Option<i32>,
		area: Option<Area>,
	},
	Cities {
		player: Option<i32>,
	},
	Tiles(Area),
}

/// What to wait for after the input.
#[derive(Clone, Copy, Debug, Default, Deserialize, schemars::JsonSchema)]
#[serde(rename_all = "snake_case")]
enum AfterInput {
	/// Until the game waits for input again: its animations, the AI's turns
	/// and its processing done.
	#[default]
	Idle,
	/// Until the screen differs from how it was before the input.
	Change,
	/// Until the screen has stayed the same for half a second.
	Stable,
	/// No wait: answer once the input is queued.
	None,
}

/// What to wait for.
#[derive(Clone, Copy, Debug, Default, Deserialize, schemars::JsonSchema)]
#[serde(rename_all = "snake_case")]
enum Until {
	/// The game waiting for input again: its animations, the AI's turns and
	/// its processing done.
	#[default]
	Idle,
	/// The screen to differ from how it was as the wait began.
	Change,
	/// The screen to stay the same for half a second.
	Stable,
}

const DEFAULT_TIMEOUT_MS: u64 = 30_000;
const MOST_MS: u64 = 600_000;
const MOST_TILES: i64 = 400;
const MOST_NOTCHES: i32 = 273;

#[derive(Debug, Deserialize, schemars::JsonSchema)]
#[serde(deny_unknown_fields)]
struct InputArguments {
	/// The input, given in order.
	actions: Vec<Action>,
	/// What to wait for after the input (idle unless given).
	#[serde(default)]
	wait: AfterInput,
	/// The wait's time limit in milliseconds (30000 unless given, at most
	/// 600000); a wait that runs out is an error that reports the game's
	/// state.
	timeout_ms: Option<u64>,
	/// Whether the answer ends with a screenshot taken after the wait.
	#[serde(default)]
	screenshot: bool,
}

#[derive(Debug, Deserialize, schemars::JsonSchema)]
#[serde(deny_unknown_fields)]
struct WaitArguments {
	/// What to wait for (idle unless given).
	#[serde(default)]
	until: Until,
	/// The time limit in milliseconds (30000 unless given, at most 600000).
	timeout_ms: Option<u64>,
	/// Whether the answer ends with a screenshot taken after the wait.
	#[serde(default)]
	screenshot: bool,
}

/// A rectangle of map tiles.
#[derive(Clone, Copy, Debug, Deserialize, PartialEq, Eq, schemars::JsonSchema)]
#[serde(deny_unknown_fields)]
pub struct Area {
	/// The least x.
	pub x: i32,
	/// The least y.
	pub y: i32,
	/// How many x values from the least (at least 1).
	pub width: i32,
	/// How many y values from the least (at least 1).
	pub height: i32,
}

#[derive(Debug, Deserialize, schemars::JsonSchema)]
#[serde(deny_unknown_fields)]
struct UnitsArguments {
	/// Only this player's units (0 is the barbarians; game_state lists the
	/// players).
	#[schemars(range(max = 31))]
	player: Option<u8>,
	/// Only the units in this rectangle of the map.
	area: Option<Area>,
}

#[derive(Debug, Deserialize, schemars::JsonSchema)]
#[serde(deny_unknown_fields)]
struct CitiesArguments {
	/// Only this player's cities (game_state lists the players).
	#[schemars(range(max = 31))]
	player: Option<u8>,
}

fn timeout(ms: Option<u64>) -> Result<u64, String> {
	match ms {
		None => Ok(DEFAULT_TIMEOUT_MS),
		Some(ms) if (1..=MOST_MS).contains(&ms) => Ok(ms),
		Some(_) => Err(format!("timeout_ms must be from 1 to {MOST_MS}")),
	}
}

fn player(player: Option<u8>) -> Result<Option<i32>, String> {
	match player {
		Some(p) if p >= 32 => Err(String::from("player must be from 0 to 31")),
		_ => Ok(player.map(i32::from)),
	}
}

fn area(area: Area) -> Result<Area, String> {
	if area.width < 1 || area.height < 1 {
		return Err(String::from("width and height must be at least 1"));
	}
	Ok(area)
}

/// The checks of the input that its JSON Schema cannot state.
fn check(actions: &[Action]) -> Result<(), String> {
	for action in actions {
		match action {
			Action::Scroll { notches } if notches.unsigned_abs() > MOST_NOTCHES as u32 => {
				return Err(format!(
					"scroll: notches must be from -{MOST_NOTCHES} to {MOST_NOTCHES}"
				));
			}
			Action::Pause { ms } if *ms > MOST_MS => {
				return Err(format!("pause: ms must be at most {MOST_MS}"));
			}
			_ => {}
		}
	}
	Ok(())
}

fn input(arguments: InputArguments) -> Result<Request, String> {
	check(&arguments.actions)?;
	let limit = timeout(arguments.timeout_ms)?;
	Ok(Request::Input {
		actions: arguments.actions,
		wait: match arguments.wait {
			AfterInput::Idle => Wait::Idle(limit),
			AfterInput::Change => Wait::Change(limit),
			AfterInput::Stable => Wait::Stable(limit),
			AfterInput::None => Wait::None,
		},
		screenshot: arguments.screenshot,
	})
}

fn wait(arguments: WaitArguments) -> Result<Request, String> {
	let limit = timeout(arguments.timeout_ms)?;
	Ok(Request::Input {
		actions: Vec::new(),
		wait: match arguments.until {
			Until::Idle => Wait::Idle(limit),
			Until::Change => Wait::Change(limit),
			Until::Stable => Wait::Stable(limit),
		},
		screenshot: arguments.screenshot,
	})
}

fn units(arguments: UnitsArguments) -> Result<Request, String> {
	Ok(Request::Units {
		player: player(arguments.player)?,
		area: arguments.area.map(area).transpose()?,
	})
}

fn tiles(arguments: Area) -> Result<Request, String> {
	let tiles = area(arguments)?;
	if i64::from(tiles.width) * i64::from(tiles.height) > MOST_TILES {
		return Err(format!(
			"at most {MOST_TILES} tiles (width times height) at a time"
		));
	}
	Ok(Request::Tiles(tiles))
}

fn content(parts: Vec<Part>) -> Vec<ContentBlock> {
	let mut blocks: Vec<_> = parts
		.into_iter()
		.map(|part| match part {
			Part::Text(text) => ContentBlock::text(text),
			Part::Png(png) => ContentBlock::image(STANDARD.encode(png), "image/png"),
		})
		.collect();
	if blocks.is_empty() {
		blocks.push(ContentBlock::text("done"));
	}
	blocks
}

const INSTRUCTIONS: &str = "Eighty Shields is an unofficial remaster of Civilization III Complete (Conquests). \
The input tool clicks and presses keys \
at the game screen's pixels, the coordinates that screenshots show, and waits until the \
game waits for input again. Start with the wait tool, since the game may still be \
starting. The other tools read the game's state without changing it: game_state first \
(the turn, the players, and what the screen shows as text: its windows, popups, menus, \
lists and labelled buttons with the points to click), then units, cities and tiles; \
take a screenshot for what those leave out, such as the map's pictures. The map's \
tiles are a diamond grid: a tile's x and y are both even or both odd, and the tiles tool \
gives the screen point to click for each tile in view. The keys are the game's own (as \
its Civilopedia and menus list them): Return ends a turn when no unit needs orders. A \
game started with CIV3R_DETERMINISTIC=1 stands still between calls, and \
CIV3R_CONTROL_LOG records the input as a script that replays the session.";

#[derive(Clone)]
pub struct Tools {
	calls: mpsc::Sender<Call>,
	tool_router: ToolRouter<Self>,
}

impl Tools {
	pub fn new(calls: mpsc::Sender<Call>) -> Self {
		Self {
			calls,
			tool_router: Self::tool_router(),
		}
	}

	/// The request run by the game's thread, or the reason it is not. A
	/// client that goes away cancels the request's `context`, and the call's
	/// answer, dropped with it, tells the game's thread to drop the call.
	async fn ask(
		&self,
		context: RequestContext<RoleServer>,
		request: Result<Request, String>,
	) -> Result<CallToolResult, ErrorData> {
		let failed = |text: &str| Ok(CallToolResult::error(vec![ContentBlock::text(text)]));
		let request = match request {
			Ok(request) => request,
			Err(error) => return failed(&error),
		};
		let (reply, answer) = oneshot::channel();
		if self.calls.send(Call { request, reply }).is_err() {
			return failed("the game no longer takes calls");
		}
		tokio::select! {
			answer = answer => match answer {
				Ok(Ok(parts)) => Ok(CallToolResult::success(content(parts))),
				Ok(Err(error)) => failed(&error),
				Err(_) => failed("the game dropped the call"),
			},
			() = context.ct.cancelled() => failed("cancelled by the client"),
		}
	}
}

#[tool_router(vis = "pub")]
impl Tools {
	#[tool(
		description = "The game's screen as a PNG image. Its pixels are the coordinates that \
		input takes (the game's own resolution, 1024x768 unless the window is larger).",
		annotations(read_only_hint = true, idempotent_hint = true, open_world_hint = false)
	)]
	async fn screenshot(
		&self,
		context: RequestContext<RoleServer>,
	) -> Result<CallToolResult, ErrorData> {
		self.ask(context, Ok(Request::Screenshot)).await
	}

	#[tool(
		description = "Mouse and keyboard input given to the game as a player gives it, in \
		order, then a wait: by default until the game waits for input again, which follows \
		its animations and the AI players' turns. The answer reports how the wait ended \
		(t is the game's clock in ms; idle names the loop the game waits in, and the cursor \
		shows wait while it is busy), with a screenshot when asked for.",
		annotations(
			destructive_hint = true,
			idempotent_hint = false,
			open_world_hint = false
		)
	)]
	async fn input(
		&self,
		context: RequestContext<RoleServer>,
		Parameters(arguments): Parameters<InputArguments>,
	) -> Result<CallToolResult, ErrorData> {
		self.ask(context, input(arguments)).await
	}

	#[tool(
		description = "Waits without input: until the game waits for input again (as after \
		an end of turn, while the AI players move), until the screen changes, or until it \
		stops changing.",
		annotations(read_only_hint = true, idempotent_hint = true, open_world_hint = false)
	)]
	async fn wait(
		&self,
		context: RequestContext<RoleServer>,
		Parameters(arguments): Parameters<WaitArguments>,
	) -> Result<CallToolResult, ErrorData> {
		self.ask(context, wait(arguments)).await
	}

	#[tool(
		description = "The game's state as text: whether a game is running, its turn and \
		date, its map, the players (gold, tax rates, government, research, cities and \
		units), the player whose screen it is with their selected unit, the map's \
		messages, the main menu's items, and the windows shown, front first, with their \
		screen rectangles: a popup's text and numbered choices, a menu's items, each \
		window's lists (rows, the selected one, the points to click), text fields' text, \
		and its buttons that have a label, a tip (with its key) or a name, with the \
		points to click.",
		annotations(read_only_hint = true, idempotent_hint = true, open_world_hint = false)
	)]
	async fn game_state(
		&self,
		context: RequestContext<RoleServer>,
	) -> Result<CallToolResult, ErrorData> {
		self.ask(context, Ok(Request::GameState)).await
	}

	#[tool(
		description = "The units, one per line: id, type, owner, map position, hit points, \
		moves left, experience and orders, and the transport a unit is loaded in.",
		annotations(read_only_hint = true, idempotent_hint = true, open_world_hint = false)
	)]
	async fn units(
		&self,
		context: RequestContext<RoleServer>,
		Parameters(arguments): Parameters<UnitsArguments>,
	) -> Result<CallToolResult, ErrorData> {
		self.ask(context, units(arguments)).await
	}

	#[tool(
		description = "The cities, one per line: id, name, owner, map position, size, \
		food and shields stored, what each builds, and its buildings.",
		annotations(read_only_hint = true, idempotent_hint = true, open_world_hint = false)
	)]
	async fn cities(
		&self,
		context: RequestContext<RoleServer>,
		Parameters(arguments): Parameters<CitiesArguments>,
	) -> Result<CallToolResult, ErrorData> {
		let request = player(arguments.player).map(|player| Request::Cities { player });
		self.ask(context, request).await
	}

	#[tool(
		description = "The map's tiles in a rectangle (at most 400 x,y pairs), one per line: \
		terrain, river, roads and improvements, resource, owner, city and units, whether \
		the screen's player has seen it, and the screen point to click for a tile in view. \
		Only pairs whose x and y are both even or both odd are tiles.",
		annotations(read_only_hint = true, idempotent_hint = true, open_world_hint = false)
	)]
	async fn tiles(
		&self,
		context: RequestContext<RoleServer>,
		Parameters(arguments): Parameters<Area>,
	) -> Result<CallToolResult, ErrorData> {
		self.ask(context, tiles(arguments)).await
	}
}

#[tool_handler(router = self.tool_router)]
impl ServerHandler for Tools {
	fn get_info(&self) -> ServerConfig {
		server_info()
	}
}

pub const SERVER_NAME: &str = "eighty-shields";

pub fn server_info() -> ServerConfig {
	ServerConfig::new(ServerCapabilities::builder().enable_tools().build())
		.with_server_info(Implementation::new(SERVER_NAME, env!("CARGO_PKG_VERSION")))
		.with_instructions(INSTRUCTIONS)
}
