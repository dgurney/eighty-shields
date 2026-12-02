// Exercise the same object registration and field dispatch as a scripted hash.
#include "civ3/game/state.h"
#include "civ3/engine/state.h"
#include "civ3/inspect.h"
#include "game_start.h"
#include "platform/host/autotest.h"
#include "platform/host/process.h"
#include "platform/vfs.h"

#include <cstdio>
#include <filesystem>
#include <random>

namespace {

uint64_t checkpoint() {
	uint64_t elsewhere;
	return platform::host::autotest::value_hash()(nullptr, elsewhere);
}

bool check_fighter(const char* name, civ3::Unit*& field, civ3::Unit* a, civ3::Unit* b) {
	auto& slot = civ3::the_unit_list().slots[0].item;
	slot = a;
	field = nullptr;
	const auto empty = checkpoint();
	field = a;
	const auto registered = checkpoint();
	// The same id and otherwise identical unit now live at b. The old
	// battle record still points at a, as after a deferred deletion.
	slot = b;
	const auto unregistered = checkpoint();
	field = b;
	const auto other = checkpoint();
	field = nullptr;
	if (registered == unregistered && registered == other && registered != empty && checkpoint() == empty)
		return true;
	std::fprintf(stderr, "Fighter::%s changed with unit registration/address or ignored null\n", name);
	return false;
}

bool check_art(civ3::Unit& live, civ3::Unit& detached) {
	// release_animation leaves info set. A replacement allocation at that
	// address may even be a unit registered in the current walk.
	auto& info = live.animation.info;
	info = &live;
	const auto reused = checkpoint();
	info = &detached;
	const auto released = checkpoint();
	info = nullptr;
	if (reused == released && released != checkpoint()) return true;
	std::fprintf(stderr, "Animation::info followed released art\n");
	return false;
}

bool check_cache(civ3::Unit& a, civ3::Unit& b) {
	auto& key = civ3::the_trade_net().key_unit;
	auto& units = civ3::the_unit_list();
	units.last = 1;
	units.slots[0].item = &a;
	units.slots[1].item = &b;
	key = &a;
	const auto first = checkpoint();
	key = &b;
	const auto second = checkpoint();
	units.slots[1].item = nullptr;
	// At this checkpoint b has lost its slot but deferred deletion has
	// yet to release it. Neither b nor another allocation can hit for a.
	const auto detached = checkpoint();
	key = reinterpret_cast<civ3::Unit*>(&a.animation);
	const auto interior = checkpoint();
	key = nullptr;
	if (first != second && detached == interior && detached != checkpoint()) return true;
	std::fprintf(stderr, "TradeNet::key_unit lost a live identity or followed a non-unit address\n");
	return false;
}

bool check_dump() {
	// Two arrays with null storage. One has zero elements, the other
	// promises an element the walk cannot read. Their tags stay compatible.
	auto& game = civ3::the_game();
	game.continent_count = 1;
	auto* dump = std::tmpfile();
	if (!dump) return false;
	uint64_t elsewhere;
	const auto with_dump = platform::host::autotest::value_hash()(dump, elsewhere);
	const bool same_hash = with_dump == checkpoint();
	game.continent_count = 0;
	std::rewind(dump);
	bool empty = false, unreadable = false, present = false;
	char line[256];
	while (std::fgets(line, sizeof line, dump)) {
		const std::string_view text(line);
		empty |= text == "game.wonder_cities = empty buffer (null)\n";
		unreadable |= text == "game.per_continent = unreadable buffer (null)\n";
		present |= text == "scenario.fighter.attacker = present\n";
	}
	std::fclose(dump);
	if (same_hash && empty && unreadable && present) return true;
	std::fprintf(stderr, "field dump lost a pointer diagnostic or changed the checkpoint\n");
	return false;
}

bool check_pointers() {
	civ3::ZeroFilled<civ3::Unit> a, b;
	// The constructor draws each animation's initial idle countdown.
	b->animation.idle_countdown = a->animation.idle_countdown;
	auto& units = civ3::the_unit_list();
	units.reset(civ3::game_state, 2);
	units.last = 0;
	auto& fighter = civ3::the_fighter();
	const bool attacker = check_fighter("attacker", fighter.attacker, a.get(), b.get());
	const bool defender = check_fighter("defender", fighter.defender, a.get(), b.get());
	units.slots[0].item = a.get();
	const bool art = check_art(*a, *b);
	const bool cache = check_cache(*a, *b);
	fighter.attacker = a.get();
	const bool dump = check_dump();
	fighter.attacker = nullptr;
	units.slots[0].item = nullptr;
	return attacker && defender && art && cache && dump;
}

bool check_palette_identity() {
	// UnitArt starts at 0x0073da40. Its palettes have their own symbol at
	// 0x0073da44, even on hosts where the preceding vptr takes eight bytes.
	const auto& art = civ3::the_unit_art();
	const auto& image = civ3::inspect::source_image();
	const auto owner = image.locate(civ3::inspect::address(&art));
	const auto palettes = image.locate(civ3::inspect::address(&art.palettes));
	if (owner && owner->symbol == civ3::globals::unit_art &&
	    palettes && palettes->symbol == civ3::globals::player_palettes &&
	    palettes->available == sizeof(art.palettes)) return true;
	std::fprintf(stderr, "UnitArt or its palette array lost its registered range\n");
	return false;
}

} // namespace

int main(int argc, char** argv) {
	if (argc != 2) return 1;
	namespace fs = std::filesystem;
	fs::path overlay;
	do {
		overlay = fs::temp_directory_path() / ("civ3-value-hash-" + std::to_string(std::random_device{}()));
	} while (!fs::create_directory(overlay));
	platform::vfs::init(argv[1], platform::vfs::kGameFolder);
	platform::vfs::set_overlay(overlay);
	initialize_game_process();
	initialize_game_objects();
	const bool passed = check_palette_identity() && check_pointers();
	fs::remove_all(overlay);
	// The game registers an exit handler that exits successfully. Return
	// the test verdict directly, as the rules harness does.
	platform::host::process_exit(passed ? 0 : 1);
}
