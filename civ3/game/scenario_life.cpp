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
// built so far; guest exceptions are never dispatched (docs/ARCHITECTURE.md,
// "Exceptions"), so the frames and their funclets are left out. The
// destructor inlines the RULE object's and the landmasses' list's
// destructors: RULE's is called by its name (biq_rules_destruct), whose
// writes are the same (the inlined copy's clamp_int(0, 0, 100) for the
// array's size gives 0, so that it allocates nothing, as the call's does),
// and GAME's (biq_game_setup_destruct), which is the inlined call of
// biq_game_setup_set_playable_civ_count(0). Its test of the map's DataIO for
// null before its destructor (0x004c95c8) is MSVC's cast of a member, which
// is never null, and is left out.

#include "platform/lifetime.h"
#include "civ3/crt/host.h"
#include "civ3/guest/bytes.h"
#include "civ3/net/screen_views.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/interface_art.h"
#include "civ3/image_strings.h"
#include "civ3/engine/native/audio_helpers.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/window_lifecycle.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/native/game_rules.h"
#include "civ3/game/clamp.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/native/picker.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/civilopedia.h"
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
#include "civ3/ui/aerial_view.h"

namespace {
namespace source_literals {

CIV3_STRING(str_wrld, "wrld");

} // namespace source_literals
} // namespace

namespace {

using civ3::gaddr;
uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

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
	tile_rules_map() = map;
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
	civ3::ui::map_renderer_construct(civ3::cast<civ3::MapRenderer>(map.renderer()));
	map.vtable() = CIV3_VTABLE(map_vtable);
	map.world_record().vtable() = CIV3_VTABLE(map_io_vtable);
	map.unknown_210() = 0;
	map.continents() = nullptr;
	map.world_record().fourcc() =
		civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_wrld.get()), true);
	return map;
}

void civ3::scenario::set_title(BiqVersion version, gaddr<const char> title) {
	version.title() = Bytes(title).str();
}

civ3::Scenario civ3::scenario::construct_base(Scenario s) {
	civ3::engine::dataio_construct(s.io());
	for (uint32_t i = 0; i < 5; ++i) s.sections_loaded()[i] = 0xffffffff;
	const BiqVersion version = s.version();
	version.unread() = 0;
	version.unknown_8() = 0;
	version.major() = 12;
	version.minor() = 8;
	version.description() = std::string_view{};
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
	s.path().bytes()[0] = 0;
	s.file().bytes()[0] = 0;
	s.load_path().bytes()[0] = 0;
	s.rules_file().bytes()[0] = 0;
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
	civ3::ui::map_renderer_destruct(civ3::cast<civ3::MapRenderer>(map.renderer()));
	// The landmasses' list's destructor: each landmass deleted through its
	// scalar deleting destructor, and the slots freed.
	const IdList landmasses = map.landmasses();
	landmasses.vtable() = CIV3_VTABLE(landmass_list_vtable);
	if (landmasses.slots().get()) {
		landmasses.free_head() = -1;
		landmasses.last() = -1;
		landmasses.free_count() = 0;
		for (int32_t i = 0; i < landmasses.capacity(); ++i) {
			const IdSlot slot = landmasses.slots()[u32(i)];
			slot.next_free() = -1;
			if (const Continent item = slot.item()->as<Continent>(); item) (void)item.delete_vector(1);
			landmasses.slots()[u32(i)].item() = 0;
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
	ui::advisors_free_art(civ3::the_advisors());
	civ3::engine::form_reset(net::screens::palace_view().form());
	civ3::ui::civilopedia_clear(civ3::the_civilopedia());
	civ3::engine::text_labels_free();
	civ3::engine::string_pool_clear(civ3::the_text_buffer());
	ui::aerial_view_free_art(net::screens::aerial_view().as<AerialView>());
	civ3::engine::engine_zero();
	ui::interface_art_free();
	ui::improvement_art_free();
	ui::combo_art_free();
	ui::main_screen_save_scroll_speed(the_main_screen());
	civ3::map::free_all(s.map());
	if (const gaddr<uint8_t> palette = s.explosion_palette().get())
		crt::operator_delete(gaddr<void>(palette));
}

void civ3::ui::advisors_free_art(AdvisorsForm advisors) {
	const Array<Sprite, 96> pictures = advisors.advisor_pictures();
	const Array<Sprite, 10> backgrounds = advisors.background_sprites();
	for (uint32_t i = 0; i < pictures.count; ++i) engine::sprite_release(pictures[i]);
	for (uint32_t i = 0; i < backgrounds.count; ++i) engine::sprite_release(backgrounds[i]);
	for (uint32_t i = 0; i < 8; ++i) {
		const Advisor screen = *advisors.screens()[i];
		if (!screen) continue;
		screen.free_art();
		engine::form_reset((*advisors.screens()[i]).form());
	}
	engine::window_reset(advisors.form().window());
}

void civ3::ui::main_screen_save_scroll_speed(MainScreen screen) {
	prefs::write_int(::civ3::source_literals::str_scroll_speed.ptr().as<const char>(), u32(screen.scroll_speed()), 0);
}

void civ3::ui::combo_art_free() {
	civ3::ui::combo_free_topbar();
	civ3::ui::combo_free_buttons();
}

namespace {

CIV3_GLOBAL(unit_icon_array, unit_icons, civ3::gaddr<civ3::Sprite>);

} // namespace

void civ3::ui::interface_art_free() {
	improvement_art_free();
	// The vector deleting destructor's flags: an array (2), freed (1).
	if (const Sprite icons = *unit_icon_array()) {
		(void)icons.delete_vector(3);
		unit_icon_array() = nullptr;
	}
}

int32_t civ3::scenario::static_init() {
	construct(the_scenario());
	return platform::lifetime::on_exit(&static_destroy);
}
void civ3::scenario::static_destroy() {
	destruct(the_scenario());
}
