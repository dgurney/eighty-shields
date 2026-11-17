// The replay screen's drawing of a turn of the replay log
// (civ3/include/civ3/game/replay.h) on its map view: each entry of the turn
// at the log's cursor marked on the view and handed to the screen, and the
// tiles of the cities founded in the turn kept in a vector, so that a
// territory's change redraws their marks over it and a city razed drops its.

#include "civ3/game/biq/unit_type.h"
#include "civ3/game/int_vector.h"
#include "civ3/game/player.h"
#include "civ3/game/replay.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(lava_resize);
CIV3_HAND_WRITTEN(player_civ_color);
CIV3_RECOMPILED(replay_mark_city);
CIV3_RECOMPILED(replay_mark_razed_city);
CIV3_RECOMPILED(replay_clear_tile_territory);
CIV3_RECOMPILED(replay_paint_tile_territory);
CIV3_RECOMPILED(replay_screen_show_entry);

namespace {

using civ3::Field;
using civ3::ListNode;
using civ3::Replay;
using civ3::ReplayEntry;
using civ3::ReplayTurn;
using civ3::biq::IntVector;
using rc::Cpu;

// The calls go below the original's frame: its 0x14 bytes of locals and the
// four registers it saves.
constexpr uint32_t depth = 0x24;
// jgl's IsRGB565 (jgl/include/jgl/surface.h), which the original asks
// before it marks a razed city of no one, its answer unused.
constexpr uint32_t jgl_is_rgb565 = 0xb4;
// A razed city's mark of no one's colour.
constexpr uint32_t no_colour = 0x80000000u;
// The tiles' slots the vector grows by, and a free slot's x and y.
constexpr uint32_t grow_by = 10;
constexpr uint32_t free_slot = 0xffffffffu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

IntVector tiles(Cpu& c) { return IntVector(c, civ3::globals::replay_city_tiles); }
Field<uint32_t> count(Cpu& c) { return Field<uint32_t>(c.mem, civ3::globals::replay_city_tile_count); }

// The vector's i-th slot. The original calls its checked subscript
// (0x0058c170), whose range error no call reaches: every index is below the
// count of slots, which the vector grows past its count of tiles first.
uint32_t slot(Cpu& c, uint32_t i) { return tiles(c).first().get() + i * 8; }

void put(Cpu& c, uint32_t i, uint32_t x, uint32_t y) {
	rc::wr32(c.mem, slot(c, i), x);
	rc::wr32(c.mem, slot(c, i) + 4, y);
}

// A founded city's tile kept: in the first free slot (x below 0), else at
// the count of tiles, which grows, the slots grown by ten where it reaches
// theirs. The original's new slots take a pair of its frame that nothing
// sets (0x0058b9b7, 0x0058ba71), which decides whether they count as free:
// the rewrite takes them free, as the slots its razed cities free are
// (docs/re/departures.md, "The replay's new slots for founded cities").
void keep(Cpu& c, uint32_t x, uint32_t y) {
	const uint32_t fill = c.esp - 0x10;
	for (uint32_t i = 0; i < civ3::int_vector::pairs_count(c, tiles(c)); ++i) {
		if (static_cast<int32_t>(rc::rd32(c.mem, slot(c, i))) < 0) {
			put(c, i, x, y);
			return;
		}
	}
	if (count(c) >= civ3::int_vector::pairs_count(c, tiles(c))) {
		rc::wr32(c.mem, fill, free_slot);
		rc::wr32(c.mem, fill + 4, free_slot);
		civ3::method_at(c, depth, civ3_lava_resize, tiles(c).addr,
		                {civ3::int_vector::pairs_count(c, tiles(c)) + grow_by, fill});
	}
	put(c, count(c), x, y);
	count(c) = count(c) + 1;
}

// The first slot of (x, y), or 0.
uint32_t find(Cpu& c, uint32_t x, uint32_t y) {
	for (uint32_t at = tiles(c).first().get(); at != tiles(c).last().get(); at += 8)
		if (rc::rd32(c.mem, at) == x && rc::rd32(c.mem, at + 4) == y) return at;
	return 0;
}

uint32_t colour_of(Cpu& c, uint8_t player) {
	return civ3::method_at(c, depth, civ3_player_civ_color, civ3::player(c, player).addr);
}

} // namespace

namespace civ3::ui {

// The turn at the log's cursor drawn on `view` (the replay screen's map
// view), entry by entry: a city founded marked and its tile kept, a city
// razed marked in its owner's colour, or no one's, and its tile dropped, a
// city taken marked, and a territory's change painted, or cleared for no
// one, with the mark of a city kept there drawn again over it; then the
// entry handed to the screen with the turn's number.
void replay_draw_turn(rc::Cpu& c, Replay self, uint32_t view) {
	IntVector v = tiles(c);
	v.last().set(v.first().get());
	count(c) = 0;
	const auto entries = [&] { return ReplayTurn(c, ListNode(c, self.cursor()).value()).entries(); };
	for (uint32_t node = ListNode(c, entries()).next(); node != entries(); node = ListNode(c, node).next()) {
		const auto entry = [&] { return ReplayEntry(c, ListNode(c, node).value()); };
		const auto x = [&] { return u32(uint16_t(entry().x())); };
		const auto y = [&] { return u32(uint16_t(entry().y())); };
		switch (uint8_t{entry().kind()}) {
		case Replay::city_founded_0:
		case Replay::city_founded:
			method_at(c, depth, civ3_replay_mark_city, view, {x(), y()});
			keep(c, x(), y());
			break;
		case Replay::city_razed:
		case Replay::city_razed_own: {
			if (entry().kind() == Replay::city_razed) {
				virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), jgl_is_rgb565);
				method_at(c, depth, civ3_replay_mark_razed_city, view, {x(), y(), no_colour});
			} else {
				const uint32_t colour = colour_of(c, entry().player());
				method_at(c, depth, civ3_replay_mark_razed_city, view, {x(), y(), colour});
			}
			if (const uint32_t at = find(c, x(), y())) {
				rc::wr32(c.mem, at + 4, free_slot);
				rc::wr32(c.mem, at, free_slot);
			}
			break;
		}
		case Replay::city_taken: method_at(c, depth, civ3_replay_mark_city, view, {x(), y()}); break;
		case Replay::territory:
			if (entry().player()) {
				const uint32_t colour = colour_of(c, entry().player());
				method_at(c, depth, civ3_replay_paint_tile_territory, view, {x(), y(), colour});
			} else {
				method_at(c, depth, civ3_replay_clear_tile_territory, view, {x(), y()});
			}
			if (find(c, x(), y())) method_at(c, depth, civ3_replay_mark_city, view, {x(), y()});
			break;
		default: break;
		}
		const int32_t turn = ReplayTurn(c, ListNode(c, self.cursor()).value()).turn();
		method_at(c, depth, civ3_replay_screen_show_entry, globals::replay_screen, {entry().addr, u32(turn), 0});
	}
}

} // namespace civ3::ui

CIV3_THISCALL(replay_draw_turn, 1) {
	civ3::ui::replay_draw_turn(c, civ3::Replay(c, c.ecx), A(0));
	return c.eax;
}
