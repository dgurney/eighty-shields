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

CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(biq_game_setup_construct);
CIV3_HAND_WRITTEN(biq_game_setup_destruct);
CIV3_HAND_WRITTEN(biq_rules_reset);
CIV3_HAND_WRITTEN(biq_rules_destruct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(window_reset);
CIV3_HAND_WRITTEN(text_labels_free);
CIV3_HAND_WRITTEN(string_pool_clear);
CIV3_HAND_WRITTEN(engine_zero);
CIV3_HAND_WRITTEN(combo_free_topbar);
CIV3_HAND_WRITTEN(combo_free_buttons);
CIV3_HAND_WRITTEN(map_renderer_construct);
CIV3_HAND_WRITTEN(map_renderer_destruct);
CIV3_HAND_WRITTEN(civilopedia_clear);

namespace {

using civ3::gaddr;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

civ3::Fighter civ3::fighter::construct(Cpu&, Fighter f) {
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

void civ3::map::construct_job(Cpu&, MapJob job, int32_t index) {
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

civ3::Map civ3::map::set_tile_map(Cpu& c, Map map) {
	tile_rules_map(c) = map;
	return map;
}

civ3::Map civ3::map::construct_base(Cpu& c, Map map) {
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
	for (uint32_t i = 0; i < 13; ++i) direct<construct_job>(c, map.jobs()[i], -1);
	map.vtable() = CIV3_VTABLE(map_base_vtable);
	map.landmass_regions() = nullptr;
	map.tile_regions() = nullptr;
	map.resource_counts() = nullptr;
	map.tiles() = nullptr;
	map.tile_count() = 0;
	// The setup's bounds of the map's size (16 to 362, even), of the
	// distance between civilizations and of their count.
	const uint32_t side = static_cast<uint32_t>(civ3::direct<civ3::clamp_int>(c, 100, 16, 362));
	map.width() = static_cast<int32_t>(side & ~1u);
	map.height() = static_cast<int32_t>(side & ~1u);
	map.civ_distance() = civ3::direct<civ3::clamp_int>(c, 1, 1, 362);
	map.civ_count() = civ3::direct<civ3::clamp_int>(c, 8, 1, 31);
	map.wrap_flags() = 5;
	map.unknown_164() = 0;
	map.seed() = 0;
	for (uint32_t i = 0; i < 32; ++i) map.start_locations()[i] = -1;
	for (int32_t i = 0; i < 13; ++i) direct<construct_job>(c, map.jobs()[static_cast<uint32_t>(i)], i);
	direct<set_tile_map>(c, map);
	return map;
}

civ3::Map civ3::map::construct(Cpu& c, Map map) {
	direct<construct_base>(c, map);
	civ3::direct<civ3::engine::dataio_construct>(c, map.world_record());
	const IdList landmasses = map.landmasses();
	landmasses.vtable() = CIV3_VTABLE(landmass_list_vtable).addr;
	landmasses.slots() = nullptr;
	landmasses.free_head() = -1;
	landmasses.free_count() = 0;
	landmasses.last() = -1;
	landmasses.capacity() = 0;
	civ3::direct<civ3::ui::map_renderer_construct>(c, civ3::MapRenderer(c, map.renderer().addr));
	map.vtable() = CIV3_VTABLE(map_vtable);
	map.world_record().vtable() = CIV3_VTABLE(map_io_vtable).addr;
	map.unknown_210() = 0;
	map.continents() = nullptr;
	map.world_record().fourcc() =
		civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_wrld.get()), true);
	return map;
}

void civ3::scenario::set_title(Cpu& c, BiqVersion version, gaddr<const char> title) {
	version.title() = Bytes(c, title).str();
}

civ3::Scenario civ3::scenario::construct_base(Cpu& c, Scenario s) {
	civ3::direct<civ3::engine::dataio_construct>(c, s.io());
	for (uint32_t i = 0; i < 5; ++i) s.sections_loaded()[i] = 0xffffffff;
	const BiqVersion version = s.version();
	version.unread() = 0;
	version.unknown_8() = 0;
	version.major() = 12;
	version.minor() = 8;
	version.description() = std::string_view{};
	direct<set_title>(c, version, gaddr<const char>(::civ3::image_strings::ansi_empty.ptr().addr));
	civ3::direct<civ3::game::biq_game_setup_construct>(c, s.game_setup());
	const biq::Rules rules = s.rules();
	rules.vtable() = CIV3_VTABLE(rules_vtable);
	rules.spaceship_parts() = nullptr;
	rules.culture_level_names() = nullptr;
	civ3::direct<civ3::game::biq_rules_reset>(c, rules);
	s.io().vtable() = CIV3_VTABLE(scenario_base_vtable).addr;
	direct<biq::remove_temp_files>(c);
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
	direct<set_up>(c, s);
	return s;
}

civ3::Scenario civ3::scenario::construct(Cpu& c, Scenario s) {
	direct<construct_base>(c, s);
	direct<fighter::construct>(c, s.fighter());
	direct<map::construct>(c, s.map());
	s.io().vtable() = CIV3_VTABLE(scenario_vtable).addr;
	s.explosion_palette() = nullptr;
	return s;
}

void civ3::scenario::destruct(Cpu& c, Scenario s) {
	const Map map = s.map();
	civ3::direct<civ3::ui::map_renderer_destruct>(c, civ3::MapRenderer(c, map.renderer().addr));
	// The landmasses' list's destructor: each landmass deleted through its
	// scalar deleting destructor, and the slots freed.
	const IdList landmasses = map.landmasses();
	landmasses.vtable() = CIV3_VTABLE(landmass_list_vtable).addr;
	if (landmasses.slots().get()) {
		landmasses.free_head() = -1;
		landmasses.last() = -1;
		landmasses.free_count() = 0;
		for (int32_t i = 0; i < landmasses.capacity(); ++i) {
			const IdSlot slot = landmasses.slots()[u32(i)];
			slot.next_free() = -1;
			if (const Continent item(c, slot.item()); item) (void)item.delete_vector(c, 1);
			landmasses.slots()[u32(i)].item() = 0;
		}
		direct<crt::operator_delete>(c, gaddr<void>(landmasses.slots().get()));
		landmasses.slots() = nullptr;
	}
	civ3::direct<civ3::engine::dataio_destruct>(c, map.world_record());
	direct<civ3::map::base_destruct>(c, map);
	// The base's destructor, which the original inlines.
	base_destruct(c, s);
}

void civ3::scenario::base_destruct(Cpu& c, Scenario s) {
	s.io().vtable() = CIV3_VTABLE(scenario_base_vtable).addr;
	direct<set_up>(c, s);
	direct<biq::remove_temp_files>(c);
	civ3::direct<civ3::game::biq_rules_destruct>(c, s.rules());
	civ3::direct<civ3::biq::game_setup::destruct>(c, s.game_setup());
	civ3::direct<civ3::engine::dataio_destruct>(c, s.io());
}

civ3::Scenario civ3::scenario::base_delete(Cpu& c, Scenario s, uint32_t flags) {
	civ3::direct_at<civ3::scenario::base_destruct>(c, 4, s);
	if (flags & 1) direct_at<crt::operator_delete>(c, 4, gaddr<void>(s.addr));
	return s;
}

civ3::Scenario civ3::scenario::scalar_deleting_destructor(Cpu& c, Scenario s, uint32_t flags) {
	civ3::direct_at<civ3::scenario::destruct>(c, 4, s);
	if (flags & 1) direct_at<crt::operator_delete>(c, 4, gaddr<void>(s.addr));
	return s;
}

void civ3::scenario::run(Cpu& c, Scenario s, int32_t width, int32_t height, int32_t quick_start) {
	s.screen_height() = height;
	s.screen_width() = width;
	if (!direct<game::scenario_start_up>(c, s)) direct<world::game_loop>(c, quick_start);
	direct<ui::advisors_free_art>(c, civ3::the_advisors(c));
	civ3::direct<civ3::engine::form_reset>(c, net::screens::palace_view(c).form());
	civ3::direct<civ3::ui::civilopedia_clear>(c, civ3::the_civilopedia(c));
	civ3::direct<civ3::engine::text_labels_free>(c);
	civ3::direct<civ3::engine::string_pool_clear>(c, civ3::the_text_buffer(c));
	direct<ui::aerial_view_free_art>(c, AerialView(c, net::screens::aerial_view(c).addr));
	civ3::direct<civ3::engine::engine_zero>(c);
	direct<ui::interface_art_free>(c);
	direct<ui::improvement_art_free>(c);
	direct<ui::combo_art_free>(c);
	direct<ui::main_screen_save_scroll_speed>(c, the_main_screen(c));
	direct<civ3::map::free_all>(c, s.map());
	if (const uint32_t palette = s.explosion_palette().get())
		direct<crt::operator_delete>(c, gaddr<void>(palette));
}

void civ3::ui::advisors_free_art(Cpu& c, AdvisorsForm advisors) {
	const Array<Sprite, 96> pictures = advisors.advisor_pictures();
	const Array<Sprite, 10> backgrounds = advisors.background_sprites();
	for (uint32_t i = 0; i < pictures.count; ++i) direct<engine::sprite_release>(c, pictures[i]);
	for (uint32_t i = 0; i < backgrounds.count; ++i) direct<engine::sprite_release>(c, backgrounds[i]);
	for (uint32_t i = 0; i < 8; ++i) {
		const Advisor screen(c, advisors.screens()[i]);
		if (!screen) continue;
		screen.free_art(c);
		direct<engine::form_reset>(c, Advisor(c, advisors.screens()[i]).form());
	}
	direct<engine::window_reset>(c, advisors.form().window());
}

void civ3::ui::main_screen_save_scroll_speed(Cpu& c, MainScreen screen) {
	direct<prefs::write_int>(c, gaddr<const char>(::civ3::source_literals::str_scroll_speed.ptr().addr), u32(screen.scroll_speed()), 0);
}

void civ3::ui::combo_art_free(Cpu& c) {
	civ3::direct<civ3::ui::combo_free_topbar>(c);
	civ3::direct<civ3::ui::combo_free_buttons>(c);
}

namespace {

CIV3_GLOBAL(improvement_art_array, improvement_art, civ3::gaddr<civ3::ImprovementArt>);
CIV3_GLOBAL(unit_icon_array, unit_icons, civ3::gaddr<civ3::Sprite>);

// The improvements' art destroyed and freed, which both of the run's frees
// do (the second finds none).
void free_improvement_art(Cpu& c) {
	const uint32_t art = improvement_art_array(c).get();
	if (!art) return;
	// operator new[]'s block: the count, then the 0x40-byte entries.
	const uint32_t block = art - 4;
	constexpr uint32_t entry_size = sizeof(civ3::ImprovementArtLayout);
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, gaddr<void>(art), entry_size,
	                                                       civ3::Bytes(c, block).at<int32_t>(0).get(),
	                                                       civ3::code_of<&civ3::ui::improvement_art_destruct>().addr);
	civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(block));
	improvement_art_array(c) = nullptr;
}

} // namespace

void civ3::ui::improvement_art_free(Cpu& c) { free_improvement_art(c); }

void civ3::ui::interface_art_free(Cpu& c) {
	free_improvement_art(c);
	// The vector deleting destructor's flags: an array (2), freed (1).
	if (const Sprite icons = *unit_icon_array(c)) {
		(void)icons.delete_vector(c, 3);
		unit_icon_array(c) = nullptr;
	}
}

int32_t civ3::scenario::static_init(rc::Cpu& c) {
	direct<construct>(c, the_scenario(c));
	return direct<crt::atexit>(c, code_of<&static_destroy>());
}
CIV3_ADAPTER(scenario_static_init, civ3::scenario::static_init);

void civ3::scenario::static_destroy(rc::Cpu& c) {
	direct<destruct>(c, the_scenario(c));
}
CIV3_ADAPTER(scenario_static_destroy, civ3::scenario::static_destroy);

CIV3_ADAPTER(fighter_construct, civ3::fighter::construct);
CIV3_ADAPTER(map_job_construct, civ3::map::construct_job);
CIV3_ADAPTER(tile_set_map, civ3::map::set_tile_map);
CIV3_ADAPTER(map_base_construct, civ3::map::construct_base);
CIV3_ADAPTER(map_construct, civ3::map::construct);
CIV3_ADAPTER(biq_version_set_title, civ3::scenario::set_title);
CIV3_ADAPTER(scenario_base_construct, civ3::scenario::construct_base);
CIV3_ADAPTER(scenario_construct, civ3::scenario::construct);
CIV3_ADAPTER(scenario_destruct, civ3::scenario::destruct);
CIV3_ADAPTER(scenario_base_destruct, civ3::scenario::base_destruct);
CIV3_ADAPTER(scenario_base_delete, civ3::scenario::base_delete);
CIV3_ADAPTER(scenario_delete, civ3::scenario::scalar_deleting_destructor);
CIV3_ADAPTER(scenario_run, civ3::scenario::run);
CIV3_ADAPTER(advisors_free_art, civ3::ui::advisors_free_art);
CIV3_ADAPTER(main_screen_save_scroll_speed, civ3::ui::main_screen_save_scroll_speed);
CIV3_ADAPTER(combo_art_free, civ3::ui::combo_art_free);
CIV3_ADAPTER(interface_art_free, civ3::ui::interface_art_free);
CIV3_ADAPTER(improvement_art_free, civ3::ui::improvement_art_free);
