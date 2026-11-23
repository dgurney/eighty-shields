//! What each kind's maker works with: the state's shared `Ctx` and the arguments
//! every `value()` takes.

use civ3_gen::harness::Snip;
use civ3_gen::layout::Layout;
use civ3_gen::random::Random;
use civ3_gen::state::State;
use std::any::{Any, TypeId};
use std::collections::{HashMap, HashSet};

/// The named globals' places.
pub type Places = HashMap<String, i64>;
/// The snippets of the guest functions the kinds name, by label (`C_...`'s
/// `name`, or `copy:<name>`), whose entries are known once assembled.
pub type Guests = HashMap<String, Snip>;

/// What one kind tells those after it within a state: `ctx`. A module's own
/// keys are its own types in `ext`, so that core needs no field for them.
#[derive(Default)]
pub struct Ctx {
    /// The hand-written function under test ("" for a test of none, as the
    /// dedicated tests' and the tester's own unit tests).
    pub function: String,
    /// "negative-kinds": the kinds of the inputs real games pass negative
    /// values to this function.
    pub negative_kinds: HashSet<&'static str>,
    /// "civ-world": a phase player that is the screen player.
    pub civ_world: bool,
    /// "allocations-hold": a kind that says the game would crash on a failed
    /// allocation.
    pub allocations_hold: bool,
    /// "allocation-limit".
    pub allocation_limit: Option<i64>,
    /// The byte the frame pump's stub clears (consts::PUMP_CLEARS), or 0: what a timer's callback that the
    /// pump's message loop runs clears.
    pub pump_clears: i64,
    /// The tile that main_screen_tile_from_point's stub writes where its pointers say (consts::POINT_TILE):
    /// x in the low half, y in the high, or 0 for none written.
    pub point_tile: i64,
    /// The site's counts that game_city_site_value's stub writes to its record (marks::tutorial::SITE_COUNTS):
    /// their address, or 0 for none written.
    pub site_counts: i64,
    /// The vtable that surface_init's stub gives the jgl surfaces it makes (marks::map_view::VIEW_JGL), or 0 for
    /// none made.
    pub view_jgl: i64,
    /// "first-results": a kind's own first results of the queue.
    pub first_results: Vec<i64>,
    /// "drawing": jgl's world is made.
    pub drawing: bool,
    /// "pcx-reads-hold".
    pub pcx_reads_hold: bool,
    /// "unit-kinds".
    pub unit_kinds: HashSet<&'static str>,
    /// The values of the test's worlds (overrides.toml's `world`), by kind, as
    /// their slots make them.
    pub world_args: Vec<(&'static str, civ3_gen::args::Val)>,
    /// "government-vtable".
    pub government_vtable: Option<i64>,
    /// "map-words": words of the map global that kinds set, in the order set.
    pub map_words: Vec<(i64, i64)>,
    /// "claim"'s "vtable".
    pub claim_vtable: Option<i64>,
    /// "trade-city".
    pub trade_city: Vec<i64>,
    /// "paths": the scenario's folders.
    pub paths: Option<crate::paths::Paths>,
    /// "folders": its search folders.
    pub folders: Option<&'static [u8]>,
    /// "printf": the state's format.
    pub printf: Option<crate::formats::Case>,
    /// "world-map".
    pub world_map: Option<crate::objects::WorldMap>,
    /// "screen-player": the player a trader-screen's world shows the screen to.
    pub screen_player: Option<i64>,
    /// "phase-id": the player of a phase's world.
    pub phase_id: Option<i64>,
    ext: Vec<(TypeId, Box<dyn Any + Send>)>,
}

impl Ctx {
    /// A module's key, if set.
    pub fn get<T: Any + Send>(&self) -> Option<&T> {
        let id = TypeId::of::<T>();
        self.ext.iter().find(|(k, _)| *k == id).map(|(_, v)| v.downcast_ref().unwrap())
    }

    pub fn get_mut<T: Any + Send>(&mut self) -> Option<&mut T> {
        let id = TypeId::of::<T>();
        self.ext.iter_mut().find(|(k, _)| *k == id).map(|(_, v)| v.downcast_mut().unwrap())
    }

    /// Sets a module's key; the value before it goes.
    pub fn set<T: Any + Send>(&mut self, v: T) {
        let id = TypeId::of::<T>();
        match self.ext.iter_mut().find(|(k, _)| *k == id) {
            Some((_, slot)) => *slot = Box::new(v),
            None => self.ext.push((id, Box::new(v))),
        }
    }

    /// A module's key, set to `f()` first if it isn't.
    pub fn get_or_insert_with<T: Any + Send>(&mut self, f: impl FnOnce() -> T) -> &mut T {
        if self.get::<T>().is_none() {
            self.set(f());
        }
        self.get_mut().unwrap()
    }
}

/// A state being made, as a module's `value` gets it. The fields are apart so
/// that `cx.st.write(cx.lay.place(cx.rng, 8, 0)?, ...)` borrows as it reads.
pub struct Cx<'a> {
    pub rng: &'a mut Random,
    pub lay: &'a mut Layout,
    pub st: &'a mut State,
    pub ctx: &'a mut Ctx,
    pub world: Option<&'a mut crate::files::World>,
    pub places: &'a Places,
    pub guests: &'a Guests,
}
