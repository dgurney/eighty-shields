//! The rule tests' harness and runner, which the rule tests of this crate
//! (`tests/rules`, against the headless interface) and of the application
//! (`crates/app/tests/rules`, against the real interface) share: the
//! tests' registry, a case's record, the harness a test is given (loads,
//! new games, the random states, queued input, checks against the
//! committed expected outputs, `crates/game/tests/rules/expected/<group>.txt`),
//! the shards, each in a child process of the test binary, and the check of
//! each binary's groups and shards (`check_groups`).
//!
//! What differs between the two binaries is their `Front`: the interface they
//! start the game with and what the runner does with it (the map
//! view laid out after a load, the main menu's new game, the input queued for
//! a modal loop), and which committed cases are theirs: the application's are
//! its groups' (`APP_GROUPS`) and the cases of this crate's groups that drive
//! a screen (`APP_CASES`).
//!
//! A group's test runs its rule tests in child processes of the test
//! binary, a shard each: the tests sorted by group, function and address,
//! each shard an unbroken run of them in one process from the start-up on,
//! so that what one test leaves (the scenario's rules that a load keeps)
//! reaches the next as it did when the expected outputs were recorded. The
//! shards together must
//! check every committed case of the group that is the binary's once, and
//! none that is the other's. Without CIV3_DIR the tests do nothing.
//!
//! CIV3R_RULE_FILTER runs only the tests whose `group/function/address`
//! contains its text, only the shards it leaves some to, and checks no
//! coverage; CIV3R_RULE_FIRST_FAILURE=1 stops each shard at its first
//! failure; CIV3R_RULE_SEED repeats the world of a test that draws one.

use std::collections::{BTreeMap, BTreeSet};
use std::panic::{AssertUnwindSafe, catch_unwind};
use std::path::{Path, PathBuf};
use std::process::Command;
use std::sync::{Condvar, Mutex};

use civ3_engine::state::EngineState;

use crate::game::NewGame;
use crate::interface::Interface;
use crate::map::{Civ3World, WorldCharacteristics};
use crate::save::load;
use crate::save::save::load_game;
use crate::scenario::Scenario;
use crate::score::Histograph;
use crate::state::{Cx, GameState};

/// The child's environment variable: its group, shard and shard count.
const CHILD_VAR: &str = "CIV3R_RULE_CHILD";

/// The groups that the application's rule tests run: they
/// start the game with its interface (as `civ3_app::game_start` starts
/// it) and drive the screens.
pub const APP_GROUPS: &[&str] = &[
	"engine",
	"files",
	"jgl",
	"network",
	"remaining",
	"ui_lists",
	"ui_misc",
	"ui_screens",
];

/// The cases of this crate's groups that the application's rule tests
/// check, as `group function address case`: those of the screens they drive
/// (the city screen's toggle of a worked tile, city_tile_in_radius_clicked; the main
/// screen's trade routes, Console::auto_build_trade_network, and targets,
/// Console::set_road_or_colony_to; the file dialog; the Civilopedia's terrain
/// entry; the victory status's scroll bar) and the AI's meetings with the
/// single player that open the diplomacy screen (DiplomacyWindow::start_diplomacy),
/// whose recorded draws are the screen's own (the advisor's remark,
/// AdvisorAi::next_diplo_message; the leader's animation, CivHead::inc_time, as the
/// clock runs) and whose threat's answer is a click on it.
pub const APP_CASES: &[&str] = &[
	"ai city_ai_tile_value 0x0042b670 keep_manual",
	"ai city_ai_tile_value 0x0042b670 manage_food",
	"ai city_ai_tile_value 0x0042b670 manage_shields",
	"ai city_ai_tile_value 0x0042b670 reassign_from_city_centre",
	"ai city_assign_citizens 0x00435520 keep_manual",
	"ai city_assign_citizens 0x00435520 manage_food",
	"ai city_assign_citizens 0x00435520 manage_shields",
	"ai city_assign_citizens 0x00435520 reassign_from_city_centre",
	"ai unit_ai_do_build_trade_network 0x00462670 falls_back_to_assigned_route",
	"ai_players player_hold_meeting 0x0043dfd0 persia_cultures_industrial_2_greeting",
	"ai_players player_hold_meeting 0x0043dfd0 persia_cultures_industrial_2_proposal_or_warning",
	"ai_players leader_ai_border_warning 0x004380f0 persia_cultures_industrial_2",
	"ai_players leader_ai_border_war 0x00438370 persia_cultures_industrial_2",
	"ai_players player_hold_meeting 0x0043dfd0 benchmark_civ3complete_3_greeting",
	"ai_players player_hold_meeting 0x0043dfd0 benchmark_civ3complete_3_proposal_or_warning",
	"ai_players leader_ai_border_war 0x00438370 benchmark_civ3complete_3",
	"ai_players player_hold_meeting 0x0043dfd0 iroquois_growth_limit_6_greeting",
	"ai_players player_hold_meeting 0x0043dfd0 iroquois_growth_limit_6_proposal_or_warning",
	"ai_players leader_ai_border_war 0x00438370 iroquois_growth_limit_6",
	"city city_grow 0x004b2030 loses_citizen",
	"city city_grow 0x004b2030 uses_last_stored_food",
	"city unit_ai_do_colony_to 0x004620d0 route_to_open_site",
	"city unit_ai_do_colony_to 0x004620d0 target_colonized_first",
	"scenario victory_status_scroll_dragged 0x005432b0 drag_sets_first_visible_row",
	"scenario victory_status_wheel 0x005432d0 hidden_bar_ignores_wheel",
	"scenario victory_status_wheel 0x005432d0 wheel_down_one_row",
	"scenario victory_status_wheel 0x005432d0 wheel_stops_at_bottom",
	"scenario victory_status_wheel 0x005432d0 wheel_stops_at_top",
	"scenario victory_status_wheel 0x005432d0 wheel_up_one_row",
	"scenario victory_status_wheel 0x005432d0 zero_delta_keeps_position",
	"scenario file_dialog_open 0x0062e360 cancelled",
	"scenario file_dialog_save 0x0062e250 cancelled",
	"scenario civilopedia_terrain_construct 0x004d2800 above_one_thousand",
	"scenario civilopedia_terrain_construct 0x004d2800 below_minus_one_hundred",
	"scenario civilopedia_terrain_construct 0x004d2800 negative_defence",
	"scenario civilopedia_terrain_construct 0x004d2800 ordinary_defence",
];

/// Whether a committed case is the application's rule tests' to check.
pub fn is_app_case(key: &CaseKey) -> bool {
	APP_GROUPS.contains(&key.group.as_str()) || APP_CASES.contains(&key.line().as_str())
}

/// What a test binary gives the harness: its tests, its shards, its
/// interface and what the runner does with that interface.
pub trait Front: Sized + 'static {
	/// The interface that the rules are lent.
	type Ui: Interface + 'static;
	/// Whether this is the application's binary, which checks the cases
	/// that `is_app_case` names, where the game's checks the others.
	const APP: bool;

	/// Every registered test in registration order (the order of the
	/// groups' sources, each in its file's order).
	fn registry() -> Vec<&'static TestEntry<Self>>;

	/// A group's count of shards, which decides where a fresh process starts
	/// its run, as the expected outputs were recorded.
	fn shards(group: &str) -> usize;

	/// The start-up, the platform's files already the install's with
	/// `overlay` over them: the game's three states as it leaves them.
	fn start(overlay: &Path) -> (Box<EngineState>, Box<GameState>, Box<Self::Ui>);

	/// What the harness does with the interface after a load or a new game,
	/// once the main screen's loading flag is clear.
	fn loaded(h: &mut Harness<Self>);

	/// The main menu's new game (ui::main_menu_new_game, mode 2), the
	/// world's settings the new game's: whether it was cancelled.
	fn main_menu_new_game(h: &mut Harness<Self>) -> bool;

	/// Queues the input steps a person would give the next modal loop.
	fn queue_input(h: &mut Harness<Self>, steps: &str);

	/// Drops input that no modal loop took: whether there was any.
	fn discard_input(h: &mut Harness<Self>) -> bool;

	/// What the interface knows of a failed load, for its message.
	fn load_failure(_ui: &Self::Ui) -> String {
		String::new()
	}
}

/// A registered test (`rule_test!(group, fn_name, orig_addr, func)`).
pub struct TestEntry<F: Front> {
	pub group: &'static str,
	pub fn_name: &'static str,
	pub orig_addr: &'static str,
	pub run: fn(&mut Harness<F>),
}

/// A case's outputs as `key=value` pairs.
#[derive(Clone, Default)]
pub struct Record {
	text: String,
}

/// What a record's `add` takes, written as the expected outputs write it
/// (decimal integers, `true`/`false`, the text, `<null>` for null text).
pub trait Value {
	fn text(self) -> String;
}

macro_rules! number_values {
	($($t:ty),*) => {
		$(impl Value for $t {
			fn text(self) -> String {
				self.to_string()
			}
		})*
	};
}
number_values!(i8, u8, i16, u16, i32, u32, i64, u64, usize);

impl Value for bool {
	fn text(self) -> String {
		self.to_string()
	}
}
impl Value for &str {
	fn text(self) -> String {
		self.to_owned()
	}
}
impl Value for String {
	fn text(self) -> String {
		self
	}
}
impl Value for &String {
	fn text(self) -> String {
		self.clone()
	}
}
impl Value for Option<&str> {
	fn text(self) -> String {
		self.unwrap_or("<null>").to_owned()
	}
}

impl Record {
	pub fn new() -> Self {
		Record::default()
	}

	pub fn add(mut self, key: &str, value: impl Value) -> Self {
		self.append(key, &value.text());
		self
	}

	pub fn hex(mut self, key: &str, value: u32) -> Self {
		self.append(key, &format!("0x{value:08x}"));
		self
	}

	pub fn text(&self) -> &str {
		&self.text
	}

	fn append(&mut self, key: &str, value: &str) {
		if !self.text.is_empty() {
			self.text.push(' ');
		}
		self.text.push_str(key);
		self.text.push('=');
		self.text.push_str(value);
	}
}

/// A committed case's name: its group, function, address and case.
#[derive(Clone, PartialEq, Eq, PartialOrd, Ord)]
pub struct CaseKey {
	pub group: String,
	pub fn_name: String,
	pub orig_addr: String,
	pub case_name: String,
}

impl CaseKey {
	pub fn line(&self) -> String {
		format!(
			"{} {} {} {}",
			self.group, self.fn_name, self.orig_addr, self.case_name
		)
	}

	fn parse(line: &str) -> Option<CaseKey> {
		let mut f = line.split_whitespace();
		Some(CaseKey {
			group: f.next()?.to_owned(),
			fn_name: f.next()?.to_owned(),
			orig_addr: f.next()?.to_owned(),
			case_name: f.next()?.to_owned(),
		})
	}
}

/// The repository's root.
pub fn repo() -> PathBuf {
	std::fs::canonicalize(Path::new(env!("CARGO_MANIFEST_DIR")).join("../..")).unwrap()
}

/// The folder of the committed expected outputs, a file per group.
fn expected_dir() -> PathBuf {
	Path::new(env!("CARGO_MANIFEST_DIR")).join("tests/rules/expected")
}

/// A group's committed expected outputs.
fn load_expected(group: &str) -> BTreeMap<CaseKey, String> {
	let file = expected_dir().join(format!("{group}.txt"));
	let text = std::fs::read_to_string(&file)
		.unwrap_or_else(|e| panic!("cannot open expected file {}: {e}", file.display()));
	let mut entries = BTreeMap::new();
	for (n, line) in text.lines().enumerate() {
		let line = line.strip_suffix('\r').unwrap_or(line);
		if line.is_empty() || line.starts_with('#') {
			continue;
		}
		let (head, value) = line
			.split_once(" | ")
			.unwrap_or_else(|| panic!("{}:{}: missing ' | ' separator", file.display(), n + 1));
		let key = CaseKey::parse(head)
			.unwrap_or_else(|| panic!("{}:{}: malformed header", file.display(), n + 1));
		assert!(
			entries.insert(key, value.to_owned()).is_none(),
			"{}:{}: duplicate case entry",
			file.display(),
			n + 1
		);
	}
	entries
}

/// A test's fields of the game set for the test's run and given back their
/// values in reverse order at its end: scenario loads can reuse the
/// previous default rules (0x0059ab50), so temporary BIQ changes are
/// restored before the next fixture loads. `restore` gives them back;
/// whatever a test leaves (a failed one's) the runner restores after it.
pub struct RuleEdits {
	from: usize,
}

impl RuleEdits {
	pub fn new<F: Front>(h: &Harness<F>) -> Self {
		RuleEdits {
			from: h.edits.len(),
		}
	}

	pub fn set<F: Front, T: Copy + 'static>(
		&self,
		h: &mut Harness<F>,
		field: impl Fn(&mut GameState) -> &mut T + 'static,
		value: T,
	) {
		let slot = field(&mut h.gs);
		let old = *slot;
		*slot = value;
		h.edits.push(Box::new(move |gs| *field(gs) = old));
	}

	pub fn restore<F: Front>(self, h: &mut Harness<F>) {
		h.restore_edits(self.from);
	}
}

/// The harness a test is given: the game's three states as the start-up
/// left them and as the tests before it in the shard left them.
pub struct Harness<F: Front> {
	pub es: Box<EngineState>,
	pub gs: Box<GameState>,
	pub ui: Box<F::Ui>,
	overlay: PathBuf,
	current: &'static TestEntry<F>,
	expected: BTreeMap<CaseKey, String>,
	seen: BTreeSet<CaseKey>,
	checked: usize,
	failures: usize,
	edits: Vec<Box<dyn FnOnce(&mut GameState)>>,
}

impl<F: Front> Harness<F> {
	pub fn cx(&mut self) -> Cx<'_> {
		Cx {
			gs: &mut self.gs,
			es: &mut self.es,
			ui: &mut *self.ui,
		}
	}

	/// The scratch folder over the install, which the game's writes go to.
	pub fn overlay(&self) -> &Path {
		&self.overlay
	}

	/// Loads a committed save (its path from the repository's root, e.g.
	/// "saves/huns_fall_of_rome_battles.SAV") as the game's load does.
	pub fn load_save(&mut self, repo_relative_path: &str) {
		let src = repo().join(repo_relative_path);
		assert!(src.exists(), "save not found: {}", src.display());
		let dst = self.overlay.join("Conquests/Saves/RuleTest/test.SAV");
		std::fs::copy(&src, &dst).unwrap();
		let r = load_game(&mut self.cx(), b"Saves\\RuleTest\\test.SAV");
		assert!(
			r == load::LOADED,
			"load_game failed for {repo_relative_path} (code {r}){}",
			F::load_failure(&self.ui)
		);
		self.ui.set_loading(false);
		F::loaded(self);
	}

	/// Starts a Quick Start game on the default rules, as the main menu's
	/// Quick Start does (mode 2, without the setup screens), up to the first
	/// turn: a generated world of `seed` (not 0) whose size, settings and
	/// civilizations are all the random choice, drawn from `seed`.
	pub fn new_game(&mut self, seed: u32) {
		assert!(seed != 0, "new_game: seed 0 would take the clock's time");
		assert!(
			Scenario::load_default(&mut self.cx(), false) == 0,
			"load_default failed"
		);
		let civilizations = self.gs.scenario.civilization_count;
		let settings: &mut NewGame = &mut self.gs.new_game;
		settings.seed = seed as i32;
		settings.world_size = 5;
		let random = WorldCharacteristics::RANDOM_CHOICE;
		settings.aridity = random;
		settings.landmass = random;
		settings.ocean_coverage = random;
		settings.temperature = random;
		settings.age = random;
		settings.factions = [-1; 31];
		settings.factions[0] = civilizations;
		// The random world size and civilizations are drawn on rand.
		self.es.rand.srand(seed);
		assert!(!F::main_menu_new_game(self), "new_game: setup cancelled");
		self.ui.set_loading(false);
		F::loaded(self);
		// What the game loop does before the first turn's people's turns.
		Histograph::update(&mut self.gs);
		let visible = self.gs.scenario.game_setup.map_visible != 0;
		Civ3World::set_map_explored(&mut self.cx(), visible);
	}

	/// The game's random state (Game::random) and the C runtime's rand()
	/// state, which every test fixes to check draws.
	pub fn set_game_rng(&mut self, seed: u32) {
		self.gs.game.random.state = seed;
	}
	pub fn game_rng(&self) -> u32 {
		self.gs.game.random.state
	}
	pub fn set_crt_rng(&mut self, seed: u32) {
		self.es.rand.srand(seed);
	}
	pub fn crt_rng(&self) -> u32 {
		self.es.rand.state()
	}

	/// Queues the input steps a person would give the next modal loop the
	/// case's call runs (e.g. "key ESCAPE" or "click 512 400; wait idle; key
	/// ESCAPE"), which return once the input ends them, as in play.
	pub fn queue_input(&mut self, steps: &str) {
		F::queue_input(self, steps);
	}

	/// Fails the current test at once if `condition` is false.
	#[track_caller]
	pub fn require(&self, condition: bool, detail: &str) {
		assert!(
			condition,
			"{}/{}: precondition failed: {detail}",
			self.current.group, self.current.fn_name
		);
	}

	/// Checks one case's outputs for the test's registered function and
	/// address.
	pub fn check(&mut self, case_name: impl AsRef<str>, rec: Record) {
		let (fn_name, addr) = (self.current.fn_name, self.current.orig_addr);
		self.check_in(fn_name, addr, case_name, rec);
	}

	/// Checks one case's outputs for another function and address.
	pub fn check_in(
		&mut self,
		fn_name: &str,
		orig_addr: &str,
		case_name: impl AsRef<str>,
		rec: Record,
	) {
		let key = CaseKey {
			group: self.current.group.to_owned(),
			fn_name: fn_name.to_owned(),
			orig_addr: orig_addr.to_owned(),
			case_name: case_name.as_ref().to_owned(),
		};
		if !self.seen.insert(key.clone()) {
			self.failures += 1;
			eprintln!("FAIL duplicate case: {}", key.line());
			return;
		}
		self.checked += 1;
		match self.expected.get(&key) {
			None => {
				self.failures += 1;
				eprintln!(
					"FAIL missing expected entry: {}\n  actual:   {}",
					key.line(),
					rec.text()
				);
			}
			Some(expected) if expected != rec.text() => {
				self.failures += 1;
				eprintln!(
					"FAIL mismatch: {}\n  expected: {expected}\n  actual:   {}",
					key.line(),
					rec.text()
				);
				let (e, a) = (expected.as_bytes(), rec.text().as_bytes());
				let at = e.iter().zip(a).take_while(|(x, y)| x == y).count();
				let field = |s: &str| {
					let start = s[..at.min(s.len())].rfind(' ').map_or(0, |k| k + 1);
					s[start..].split(' ').next().unwrap_or("").to_owned()
				};
				eprintln!(
					"  first difference: {} vs {}",
					field(expected),
					field(rec.text())
				);
			}
			Some(_) => {}
		}
	}

	fn restore_edits(&mut self, from: usize) {
		while self.edits.len() > from {
			let restore = self.edits.pop().unwrap();
			restore(&mut self.gs);
		}
	}
}

/// The tests a shard runs: sorted by
/// group, function and address (stable), filtered, then the shard's run of
/// them.
fn selected<F: Front>(
	group: &str,
	filter: &str,
	index: usize,
	count: usize,
) -> Vec<&'static TestEntry<F>> {
	let mut tests = F::registry();
	tests.sort_by(|a, b| (a.group, a.fn_name, a.orig_addr).cmp(&(b.group, b.fn_name, b.orig_addr)));
	let tests: Vec<_> = tests
		.into_iter()
		.filter(|t| t.group == group)
		.filter(|t| {
			filter.is_empty()
				|| format!("{}/{}/{}", t.group, t.fn_name, t.orig_addr).contains(filter)
		})
		.collect();
	let matched = tests.len();
	tests[matched * index / count..matched * (index + 1) / count].to_vec()
}

/// A scratch overlay for the game's writes, with the preferences that keep
/// the start-up minimal and deterministic: no sound, no force feedback and
/// no AI patrol.
pub struct TempOverlay(PathBuf);

impl TempOverlay {
	pub fn new(tag: &str) -> Self {
		let dir =
			std::env::temp_dir().join(format!("civ3-rule-tests-{tag}-{}", std::process::id()));
		let _ = std::fs::remove_dir_all(&dir);
		std::fs::create_dir_all(dir.join("Conquests/Saves/RuleTest")).unwrap();
		std::fs::write(
			dir.join("Conquests/conquests.ini"),
			b"[Conquests]\r\nNoSound=1\r\nNoForceFeedback=1\r\nNoAIPatrol=1\r\n",
		)
		.unwrap();
		std::fs::write(dir.join("eightyshields.ini"), b"").unwrap();
		TempOverlay(dir)
	}

	pub fn path(&self) -> &Path {
		&self.0
	}
}

impl Drop for TempOverlay {
	fn drop(&mut self) {
		let _ = std::fs::remove_dir_all(&self.0);
	}
}

fn filter() -> String {
	std::env::var("CIV3R_RULE_FILTER").unwrap_or_default()
}

/// Runs a group's tests: in a child, its shard; else each shard in a child
/// and their cases together against the group's committed ones that are
/// this binary's.
pub fn run_group<F: Front>(group: &str) {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	if let Ok(child) = std::env::var(CHILD_VAR) {
		let f: Vec<&str> = child.split(' ').collect();
		assert_eq!(f[0], group, "the child runs its own group");
		let code = run_shard::<F>(
			Path::new(&install),
			group,
			f[1].parse().unwrap(),
			f[2].parse().unwrap(),
		);
		std::process::exit(code);
	}
	let count = F::shards(group);
	let filter = filter();
	assert!(
		!selected::<F>(group, &filter, 0, 1).is_empty(),
		"no rule tests of {group} matched"
	);
	// A filter may leave shards with nothing to run; only the others start.
	let outputs: Vec<_> = std::thread::scope(|scope| {
		let handles: Vec<_> = (0..count)
			.filter(|&i| !selected::<F>(group, &filter, i, count).is_empty())
			.map(|i| scope.spawn(move || run_child(group, i, count)))
			.collect();
		handles.into_iter().map(|h| h.join().unwrap()).collect()
	});
	let mut problems = Vec::new();
	let mut seen = BTreeSet::new();
	for (i, (ok, stdout, stderr)) in outputs.iter().enumerate() {
		if !ok {
			problems.push(format!("shard {i}/{count} failed:\n{}", stderr.trim_end()));
		}
		for line in stdout.lines() {
			let Some(key) = line
				.find("SEEN ")
				.and_then(|at| CaseKey::parse(&line[at + 5..]))
			else {
				continue;
			};
			if !seen.insert(key.clone()) {
				problems.push(format!("FAIL duplicate case across shards: {}", key.line()));
			}
		}
	}
	if filter.is_empty() && problems.is_empty() {
		problems.extend(coverage_problems(&load_expected(group), &seen, F::APP));
	}
	assert!(
		problems.is_empty(),
		"rule tests of {group}:\n{}",
		problems.join("\n")
	);
}

/// What the shards together left unchecked of a group's committed cases
/// that are the binary's (the application's where `app`), and what they
/// checked of the other binary's.
fn coverage_problems(
	expected: &BTreeMap<CaseKey, String>,
	seen: &BTreeSet<CaseKey>,
	app: bool,
) -> Vec<String> {
	let mut problems = Vec::new();
	for key in expected.keys() {
		if is_app_case(key) != app {
			if seen.contains(key) {
				problems.push(format!(
					"FAIL case of the other binary's rule tests checked: {}",
					key.line()
				));
			}
			continue;
		}
		if !seen.contains(key) {
			problems.push(format!("FAIL unexecuted expected entry: {}", key.line()));
		}
	}
	problems
}

/// Checks a binary's groups and shards: each group the binary registers
/// has a test of its name in the binary, which runs it, and each of the
/// binary's other tests is one of `others`; each group of the committed
/// expected outputs is this binary's or the other's; and each group's
/// shards run each of its tests once, none of them empty. It needs no
/// install.
pub fn check_groups<F: Front>(others: &[&str]) {
	let listing = Command::new(std::env::current_exe().unwrap())
		.arg("--list")
		.output()
		.unwrap();
	assert!(listing.status.success(), "the test binary's --list failed");
	let tests: BTreeSet<String> = String::from_utf8_lossy(&listing.stdout)
		.lines()
		.filter_map(|line| line.strip_suffix(": test"))
		.filter(|name| !others.contains(name))
		.map(str::to_owned)
		.collect();
	let expected: BTreeSet<String> = std::fs::read_dir(expected_dir())
		.unwrap()
		.filter_map(|entry| {
			let name = entry.unwrap().file_name().into_string().ok()?;
			name.strip_suffix(".txt").map(str::to_owned)
		})
		.collect();
	let problems = group_problems::<F>(&tests, &expected);
	assert!(
		problems.is_empty(),
		"the rule tests' groups:\n{}",
		problems.join("\n")
	);
}

/// What is wrong with the groups of a binary whose group tests are named
/// `tests`, with the committed expected outputs of the groups `expected`.
fn group_problems<F: Front>(tests: &BTreeSet<String>, expected: &BTreeSet<String>) -> Vec<String> {
	let mut problems = Vec::new();
	let registered: BTreeSet<&str> = F::registry().iter().map(|t| t.group).collect();
	for group in &registered {
		if !tests.contains(*group) {
			problems.push(format!(
				"the rule tests register the group {group}, which no test of the binary runs"
			));
		}
		if !expected.contains(*group) {
			problems.push(format!(
				"the group {group} has no committed expected outputs"
			));
		}
	}
	for test in tests {
		if !registered.contains(test.as_str()) {
			problems.push(format!(
				"the test {test} runs a group the rule tests don't register"
			));
		}
	}
	for group in expected {
		let runs = registered.contains(group.as_str());
		let other_runs = APP_GROUPS.contains(&group.as_str()) != F::APP;
		if !runs && !other_runs {
			problems.push(format!(
				"the committed outputs of {group} are no binary's to check"
			));
		}
	}
	if F::APP {
		for group in APP_GROUPS {
			if !registered.contains(group) {
				problems.push(format!("the application's group {group} is not registered"));
			}
		}
	}
	for group in &registered {
		let count = F::shards(group);
		let whole: Vec<_> = selected::<F>(group, "", 0, 1)
			.iter()
			.map(|t| (t.fn_name, t.orig_addr))
			.collect();
		let mut sharded = Vec::new();
		for index in 0..count {
			let shard = selected::<F>(group, "", index, count);
			if shard.is_empty() {
				problems.push(format!("shard {index}/{count} of {group} has no tests"));
			}
			sharded.extend(shard.iter().map(|t| (t.fn_name, t.orig_addr)));
		}
		sharded.sort();
		let mut sorted = whole.clone();
		sorted.sort();
		if sharded != sorted {
			problems.push(format!(
				"the {count} shards of {group} run {sharded:?}, the group has {sorted:?}"
			));
		}
	}
	problems
}

/// The children that may run at once, shared by the groups' tests.
static RUNNING: Mutex<usize> = Mutex::new(0);
static FINISHED: Condvar = Condvar::new();

/// The test `test` of this binary run in a child process: headless,
/// deterministic, off the desktop and its buses,
/// its log at warnings unless CIV3R_LOG says otherwise.
pub fn child_command(test: &str) -> Command {
	let mut command = Command::new(std::env::current_exe().unwrap());
	command
		.args(["--exact", test, "--nocapture", "--test-threads=1"])
		.env("CIV3R_HEADLESS", "1")
		.env("CIV3R_DETERMINISTIC", "1")
		.env("DBUS_SESSION_BUS_ADDRESS", "disabled:")
		.env("DBUS_SYSTEM_BUS_ADDRESS", "disabled:")
		.env_remove("DISPLAY")
		.env_remove("WAYLAND_DISPLAY");
	if std::env::var_os("CIV3R_LOG").is_none() {
		command.env("CIV3R_LOG", "warn");
	}
	command
}

/// Runs a shard in a child process of this binary: whether it passed, and
/// its stdout and stderr.
fn run_child(group: &str, index: usize, count: usize) -> (bool, String, String) {
	let limit = std::thread::available_parallelism().map_or(4, |n| n.get());
	{
		let mut n = RUNNING.lock().unwrap();
		while *n >= limit {
			n = FINISHED.wait(n).unwrap();
		}
		*n += 1;
	}
	let output = child_command(group)
		.env(CHILD_VAR, format!("{group} {index} {count}"))
		.output();
	*RUNNING.lock().unwrap() -= 1;
	FINISHED.notify_one();
	let output = output.unwrap();
	(
		output.status.success(),
		String::from_utf8_lossy(&output.stdout).into_owned(),
		String::from_utf8_lossy(&output.stderr).into_owned(),
	)
}

/// A shard's tests run in this process, which is the child: its exit code.
fn run_shard<F: Front>(install: &Path, group: &str, index: usize, count: usize) -> i32 {
	assert!(
		civ3_core::clock::deterministic(),
		"the rule tests run in deterministic mode"
	);
	let tests = selected::<F>(group, &filter(), index, count);
	if tests.is_empty() {
		eprintln!("error: no rule tests matched");
		return 2;
	}
	let first_failure = std::env::var("CIV3R_RULE_FIRST_FAILURE").as_deref() == Ok("1");
	let install = std::fs::canonicalize(install).unwrap();
	let overlay = TempOverlay::new(&format!("{group}-{index}"));
	let _files = crate::testing::files(&install, Some(&overlay.0));
	crate::testing::hide_optional_scenarios();
	civ3_core::log::set_level(civ3_core::log::Level::Warn);

	let (es, gs, ui) = F::start(&overlay.0);
	let mut h = Harness {
		es,
		gs,
		ui,
		overlay: overlay.0.clone(),
		current: tests[0],
		expected: load_expected(group),
		seen: BTreeSet::new(),
		checked: 0,
		failures: 0,
		edits: Vec::new(),
	};
	for &t in &tests {
		h.current = t;
		let started = std::time::Instant::now();
		if let Err(e) = catch_unwind(AssertUnwindSafe(|| (t.run)(&mut h))) {
			h.failures += 1;
			let why = e
				.downcast_ref::<String>()
				.map(String::as_str)
				.or_else(|| e.downcast_ref::<&str>().copied())
				.unwrap_or("a panic");
			eprintln!("FAIL exception in {}/{}: {why}", t.group, t.fn_name);
		}
		h.restore_edits(0);
		// Input a case queued that no modal loop took would reach a later
		// case's screens.
		if F::discard_input(&mut h) {
			h.failures += 1;
			eprintln!("FAIL {}/{}: queued input left untaken", t.group, t.fn_name);
		}
		println!(
			"TIME {} {} {} {:.2}s",
			t.group,
			t.fn_name,
			t.orig_addr,
			started.elapsed().as_secs_f64()
		);
		if first_failure && h.failures > 0 {
			break;
		}
	}
	for key in &h.seen {
		println!("SEEN {}", key.line());
	}
	if h.failures > 0 {
		eprintln!("rule_tests: {} of {} cases failed", h.failures, h.checked);
		return 1;
	}
	println!(
		"rule_tests: {} cases passed in shard {index}/{count} of {group}",
		h.checked
	);
	0
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::testing::Headless;

	/// A binary of the game's tests whose registry and shards are made for
	/// the checks: two tests of ai in `AI_SHARDS` shards, one of city.
	enum Made<const AI_SHARDS: usize> {}

	impl<const AI_SHARDS: usize> Front for Made<AI_SHARDS> {
		type Ui = Headless;
		const APP: bool = false;

		fn registry() -> Vec<&'static TestEntry<Self>> {
			[("city", "c"), ("ai", "b"), ("ai", "a")]
				.into_iter()
				.map(|(group, fn_name)| {
					&*Box::leak(Box::new(TestEntry {
						group,
						fn_name,
						orig_addr: "0x00400000",
						run: |_| {},
					}))
				})
				.collect()
		}
		fn shards(group: &str) -> usize {
			if group == "ai" { AI_SHARDS } else { 1 }
		}
		fn start(_: &Path) -> (Box<EngineState>, Box<GameState>, Box<Headless>) {
			unreachable!("the checks start no game")
		}
		fn loaded(_: &mut Harness<Self>) {}
		fn main_menu_new_game(_: &mut Harness<Self>) -> bool {
			false
		}
		fn queue_input(_: &mut Harness<Self>, _: &str) {}
		fn discard_input(_: &mut Harness<Self>) -> bool {
			false
		}
	}

	type Two = Made<2>;

	fn names(list: &[&str]) -> BTreeSet<String> {
		list.iter().map(|s| s.to_string()).collect()
	}

	#[test]
	fn groups_with_their_tests_and_outputs_pass() {
		// The application's groups' outputs are the other binary's.
		let expected = names(&["ai", "city", "engine"]);
		let problems = group_problems::<Two>(&names(&["ai", "city"]), &expected);
		assert_eq!(problems, Vec::<String>::new());
	}

	#[test]
	fn a_group_no_test_runs_fails() {
		let expected = names(&["ai", "city"]);
		let problems = group_problems::<Two>(&names(&["ai"]), &expected);
		assert_eq!(problems.len(), 1, "{problems:?}");
		assert!(problems[0].contains("group city"), "{problems:?}");
		// And a test of a group nothing registers.
		let tests = names(&["ai", "city", "trade"]);
		let problems = group_problems::<Two>(&tests, &expected);
		assert_eq!(problems.len(), 1, "{problems:?}");
		assert!(problems[0].contains("test trade"), "{problems:?}");
	}

	#[test]
	fn outputs_no_binary_checks_fail() {
		let expected = names(&["ai", "city", "trade"]);
		let problems = group_problems::<Two>(&names(&["ai", "city"]), &expected);
		assert_eq!(problems.len(), 1, "{problems:?}");
		assert!(problems[0].contains("of trade"), "{problems:?}");
		let problems = group_problems::<Two>(&names(&["ai", "city"]), &names(&["ai"]));
		assert_eq!(problems.len(), 1, "{problems:?}");
		assert!(
			problems[0].contains("city has no committed"),
			"{problems:?}"
		);
	}

	#[test]
	fn the_shards_split_each_group_once() {
		let shard = |index| {
			selected::<Two>("ai", "", index, 2)
				.iter()
				.map(|t| t.fn_name)
				.collect::<Vec<_>>()
		};
		assert_eq!((shard(0), shard(1)), (vec!["a"], vec!["b"]));
		// More shards than tests leaves one empty.
		let expected = names(&["ai", "city"]);
		let problems = group_problems::<Made<3>>(&names(&["ai", "city"]), &expected);
		assert_eq!(problems, ["shard 0/3 of ai has no tests"]);
	}

	fn key(group: &str, case_name: &str) -> CaseKey {
		CaseKey {
			group: group.to_owned(),
			fn_name: "f".to_owned(),
			orig_addr: "0x00400000".to_owned(),
			case_name: case_name.to_owned(),
		}
	}

	#[test]
	fn the_cases_the_shards_missed_are_reported() {
		let expected: BTreeMap<_, _> = [key("ai", "one"), key("ai", "two")]
			.into_iter()
			.map(|k| (k, String::new()))
			.collect();
		let all: BTreeSet<_> = expected.keys().cloned().collect();
		assert_eq!(
			coverage_problems(&expected, &all, false),
			Vec::<String>::new()
		);
		// Without the last shard's cases.
		let seen = BTreeSet::from([key("ai", "one")]);
		assert_eq!(
			coverage_problems(&expected, &seen, false),
			["FAIL unexecuted expected entry: ai f 0x00400000 two"]
		);
		// The application's binary checks none of them, and must not.
		assert_eq!(
			coverage_problems(&expected, &seen, true),
			["FAIL case of the other binary's rule tests checked: ai f 0x00400000 one"]
		);
	}
}
