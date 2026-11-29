// The game's global object's life (civ3/include/civ3/game/scenario_life.h).
//
// The object is the scenario (globals::scenario): the BIQ data, a base class
// with its own vtable (scenario_base_vtable), then the screen's size, the
// map's zoom and the explosions' palette, the battle and the map, whose class
// has a base of its own too. Its static constructor runs from the C
// runtime's table of initialisers before WinMain, and the destructor it gives
// atexit runs from exit, which only the game's own exit reaches (the Exit of
// the main menu, Escape's quit: the `exit` and `savedialog` sessions).
//
// The original's constructors register an exception frame for the members
// built so far; guest exceptions are never dispatched, so the frames and
// their funclets are omitted. The
// destructor inlines the RULE object's and the landmasses' list's
// destructors: RULE's is called by its name (biq_rules_destruct), whose
// writes are the same (the inlined copy's clamp_int(0, 0, 100) for the
// array's size gives 0, so that it allocates nothing, as the call's does),
// and GAME's (biq_game_setup_destruct), which is the inlined call of
// biq_game_setup_set_playable_civ_count(0). Its test of the map's DataIO for
// null before its destructor (0x004c95c8) is MSVC's cast of a member, which
// is never null, and is left out.

#include "platform/lifetime.h"
#include "civ3/game/interface.h"
#include "civ3/engine/state.h"
#include "civ3/text.h"
#include "civ3/crt/host.h"
#include "civ3/image_strings.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/clamp.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
#include "civ3/game/scenario_life.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/scenario_file.h"
#include "civ3/game/game.h"
#include "civ3/game/map_life.h"
#include "civ3/game/scenario_load.h"
#include "civ3/game/prefs.h"
#include "civ3/game/start_up.h"
#include "civ3/game/state.h"
#include "civ3/net/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_wrld, "wrld");

} // namespace source_literals
} // namespace

namespace {

using civ3::gaddr;

} // namespace

civ3::Fighter civ3::fighter::construct(Fighter f) {
	f.attacker() = nullptr;
	f.defender() = nullptr;
	f.play_animations() = 0;
	f.attack_direction() = 0;
	f.defence_direction() = 0;
	f.attacker_x() = -1;
	f.attacker_y() = -1;
	f.defender_x() = -1;
	f.defender_y() = -1;
	return f;
}

void civ3::map::construct_job(MapJob job, int32_t index) {
	job.changes_terrain() = -1;
	job.adds() = 0;
	job.removes() = 0;
	job.needs() = 0;
	job.worker_job() = index;
	// By biq::WorkerJob::Job: what each job builds, what it removes, and
	// what it needs of the tile (Tile::Overlay).
	switch (index) {
	case 0: // a mine: no irrigation
		job.adds() = Tile::mine;
		job.removes() = Tile::irrigation;
		break;
	case 1: // irrigation: no mine
		job.adds() = Tile::irrigation;
		job.removes() = Tile::mine;
		break;
	case 2: // a fortress: no airfield, radar tower or outpost
		job.adds() = Tile::fortress;
		job.removes() = Tile::airfield | Tile::radar | Tile::outpost;
		break;
	case 3: // a road
		job.adds() = Tile::road;
		break;
	case 4: // a railroad, on a road
		job.adds() = Tile::railroad;
		job.needs() = Tile::road;
		break;
	case 5: // a forest planted: no mine or irrigation
		job.removes() = Tile::mine | Tile::irrigation;
		job.changes_terrain() = Tile::forest;
		break;
	case 6: // a forest or a jungle cleared
	case 7:
		job.changes_terrain() = Tile::any;
		break;
	case 8: // pollution cleaned
		job.removes() = Tile::pollution;
		break;
	case 9: // an airfield: none of the others, nor a fortress, mine or irrigation
		job.adds() = Tile::airfield;
		job.removes() = Tile::radar | Tile::outpost | Tile::fortress | Tile::mine | Tile::irrigation;
		break;
	case 10: // a radar tower: no airfield, outpost or fortress
		job.adds() = Tile::radar;
		job.removes() = Tile::airfield | Tile::outpost | Tile::fortress;
		break;
	case 11: // an outpost: no airfield, radar tower or fortress
		job.adds() = Tile::outpost;
		job.removes() = Tile::airfield | Tile::radar | Tile::fortress;
		break;
	case 12: // a barricade, on a fortress: no airfield, radar tower or outpost
		job.adds() = Tile::barricade;
		job.removes() = Tile::airfield | Tile::radar | Tile::outpost;
		job.needs() = Tile::fortress;
		break;
	default:
		break;
	}
}

civ3::Map civ3::map::set_tile_map(Map map) {
	tile_map() = map;
	return map;
}

civ3::Map civ3::map::construct_base(Map map) {
	const WorldCharacteristics w = map.world();
	w.aridity() = 1;
	w.final_aridity() = 1;
	w.chosen_barbarian_activity() = 1;
	w.barbarian_activity() = 1;
	w.landmass() = 1;
	w.final_landmass() = 1;
	w.ocean_coverage() = 1;
	w.final_ocean_coverage() = 1;
	w.temperature() = 1;
	w.final_temperature() = 1;
	w.age() = 1;
	w.final_age() = 1;
	w.world_size() = 2;
	// The jobs' records built for no job, then again for theirs below, as
	// the original's array constructor and loop do.
	for (uint32_t i = 0; i < 13; ++i) construct_job(map.jobs()[i], -1);
	map.vtable() = CIV3_VTABLE(map_base_vtable);
	map.landmass_regions() = nullptr;
	map.tile_regions() = nullptr;
	map.resource_counts() = nullptr;
	map.tiles() = nullptr;
	map.tile_count() = 0;
	// The setup's bounds of the map's size (16 to 362, even), of the
	// distance between civilizations and of their count.
	const uint32_t side = static_cast<uint32_t>(civ3::clamp_int(100, 16, 362));
	map.width() = static_cast<int32_t>(side & ~1u);
	map.height() = static_cast<int32_t>(side & ~1u);
	map.civ_distance() = civ3::clamp_int(1, 1, 362);
	map.civ_count() = civ3::clamp_int(8, 1, 31);
	map.wrap_flags() = 5;
	map.unknown_164() = 0;
	map.seed() = 0;
	for (uint32_t i = 0; i < 32; ++i) map.start_locations()[i] = -1;
	for (int32_t i = 0; i < 13; ++i) construct_job(map.jobs()[static_cast<uint32_t>(i)], i);
	set_tile_map(map);
	return map;
}

civ3::Map civ3::map::construct(Map map) {
	construct_base(map);
	civ3::engine::dataio_construct(map.world_record());
	const IdList landmasses = map.landmasses();
	landmasses.vtable() = CIV3_VTABLE(landmass_list_vtable);
	landmasses.slots() = nullptr;
	landmasses.free_head() = -1;
	landmasses.free_count() = 0;
	landmasses.last() = -1;
	landmasses.capacity() = 0;
	civ3::game::the_interface().construct_map_renderer(map);
	map.vtable() = CIV3_VTABLE(map_vtable);
	map.world_record().vtable() = CIV3_VTABLE(map_io_vtable);
	map.unknown_210() = 0;
	map.continents() = nullptr;
	map.world_record().fourcc() =
		civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_wrld.get()), true);
	return map;
}

void civ3::scenario::set_title(BiqVersion version, gaddr<const char> title) {
	version.title().assign_padded(civ3::cstr::view(civ3::chars(title)));
}

civ3::Scenario civ3::scenario::construct_base(Scenario s) {
	civ3::engine::dataio_construct(s.io());
	for (uint32_t i = 0; i < 5; ++i) s.sections_loaded()[i] = 0xffffffff;
	const BiqVersion version = s.version();
	version.unread() = 0;
	version.unknown_8() = 0;
	version.major() = 12;
	version.minor() = 8;
	version.description().assign_padded(std::string_view{});
	set_title(version, ::civ3::image_strings::ansi_empty.ptr().as<const char>());
	civ3::game::biq_game_setup_construct(s.game_setup());
	const biq::Rules rules = s.rules();
	rules.vtable() = CIV3_VTABLE(rules_vtable);
	rules.spaceship_parts() = nullptr;
	rules.culture_level_names() = nullptr;
	civ3::game::biq_rules_reset(rules);
	s.io().vtable() = CIV3_VTABLE(scenario_base_vtable);
	biq::remove_temp_files();
	s.io().fourcc() = fourcc("BIC ");
	s.path_changed() = 0;
	s.unknown_331() = 0;
	s.from_saved_game() = 0;
	s.loaded() = 0;
	s.buildings() = nullptr;
	s.cities() = nullptr;
	s.citizens() = nullptr;
	s.colonies() = nullptr;
	s.cultures() = nullptr;
	s.difficulties() = nullptr;
	s.eras() = nullptr;
	s.espionage() = nullptr;
	s.experience() = nullptr;
	s.resources() = nullptr;
	s.governments() = nullptr;
	s.leaders() = nullptr;
	s.unit_types() = nullptr;
	s.civilizations() = nullptr;
	s.start_locations() = nullptr;
	s.techs() = nullptr;
	s.worker_jobs() = nullptr;
	s.terrains() = nullptr;
	s.units() = nullptr;
	s.world_sizes() = nullptr;
	s.flavors() = nullptr;
	s.path()[0] = 0;
	s.file()[0] = 0;
	s.load_path()[0] = 0;
	s.rules_file()[0] = 0;
	set_up(s);
	return s;
}

civ3::Scenario civ3::scenario::construct(Scenario s) {
	construct_base(s);
	fighter::construct(s.fighter());
	map::construct(s.map());
	s.io().vtable() = CIV3_VTABLE(scenario_vtable);
	s.explosion_palette() = nullptr;
	return s;
}

void civ3::scenario::destruct(Scenario s) {
	const Map map = s.map();
	civ3::game::the_interface().destruct_map_renderer(map);
	// The landmasses' list's destructor: each landmass deleted through its
	// scalar deleting destructor, and the slots freed.
	const IdList landmasses = map.landmasses();
	landmasses.vtable() = CIV3_VTABLE(landmass_list_vtable);
	if (landmasses.slots().get()) {
		landmasses.free_head() = -1;
		landmasses.last() = -1;
		landmasses.free_count() = 0;
		for (int32_t i = 0; i < landmasses.capacity(); ++i) {
			const IdSlot slot = landmasses.slots()[i];
			slot.next_free() = -1;
			if (const Continent item = slot.item()->as<Continent>(); item) (void)item.delete_vector(1);
			landmasses.slots()[i].item() = 0;
		}
		crt::operator_delete(gaddr<void>(landmasses.slots().get()));
		landmasses.slots() = nullptr;
	}
	civ3::engine::dataio_destruct(map.world_record());
	civ3::map::base_destruct(map);
	// The base's destructor, which the original inlines.
	base_destruct(s);
}

void civ3::scenario::base_destruct(Scenario s) {
	s.io().vtable() = CIV3_VTABLE(scenario_base_vtable);
	set_up(s);
	biq::remove_temp_files();
	civ3::game::biq_rules_destruct(s.rules());
	civ3::biq::game_setup::destruct(s.game_setup());
	civ3::engine::dataio_destruct(s.io());
}

civ3::Scenario civ3::scenario::base_delete(Scenario s, uint32_t flags) {
	civ3::scenario::base_destruct(s);
	if (flags & 1) crt::operator_delete(s.ptr());
	return s;
}

civ3::Scenario civ3::scenario::scalar_deleting_destructor(Scenario s, uint32_t flags) {
	civ3::scenario::destruct(s);
	if (flags & 1) crt::operator_delete(s.ptr());
	return s;
}

void civ3::scenario::run(Scenario s, int32_t width, int32_t height, int32_t quick_start) {
	s.screen_height() = height;
	s.screen_width() = width;
	if (!game::scenario_start_up(s)) world::game_loop(quick_start);
	civ3::game::the_interface().free_scenario_art();
	civ3::map::free_all(s.map());
	if (const gaddr<uint8_t> palette = s.explosion_palette().get())
		crt::operator_delete(gaddr<void>(palette));
}

int32_t civ3::scenario::static_init() {
	construct(the_scenario());
	return platform::lifetime::on_exit(&static_destroy);
}
void civ3::scenario::static_destroy() {
	destruct(the_scenario());
}
