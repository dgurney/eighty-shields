// The replay screen's drawing of a turn of the replay log
// (civ3/include/civ3/game/replay.h) on its map view: each entry of the turn
// at the log's cursor marked on the view and handed to the screen, and the
// tiles of the cities founded in the turn kept in a vector, so that a
// territory's change redraws their marks over it and a city razed drops its;
// and its undoing, as the screen steps back.

#include "civ3/game/biq/unit_type.h"
#include "civ3/game/int_vector.h"
#include "civ3/game/player.h"
#include "civ3/game/replay.h"
#include "civ3/guest/override.h"
#include "civ3/ui/map_view.h"
#include "civ3/ui/replay_screen.h"

CIV3_HAND_WRITTEN(lava_resize);
CIV3_HAND_WRITTEN(player_civ_color);
CIV3_HAND_WRITTEN(replay_mark_city);
CIV3_HAND_WRITTEN(replay_mark_razed_city);
CIV3_HAND_WRITTEN(replay_clear_tile_territory);
CIV3_HAND_WRITTEN(replay_paint_tile_territory);
CIV3_HAND_WRITTEN(replay_screen_show_entry);
CIV3_HAND_WRITTEN(map_view_redraw_tiles);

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

uint32_t colour_of(Cpu& c, uint8_t player, uint32_t at = depth) {
	return civ3::method_at(c, at, civ3_player_civ_color, civ3::player(c, player).addr);
}

civ3::ReplayScreen the_screen(Cpu& c) { return civ3::ReplayScreen(c, civ3::globals::replay_screen); }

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
		const auto mark = [&] { direct_at<replay_mark_city>(c, depth, MapView(c, view), int32_t(x()), int32_t(y())); };
		switch (uint8_t{entry().kind()}) {
		case Replay::city_founded_0:
		case Replay::city_founded:
			mark();
			keep(c, x(), y());
			break;
		case Replay::city_razed:
		case Replay::city_razed_own: {
			if (entry().kind() == Replay::city_razed) {
				virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), jgl_is_rgb565);
				direct_at<replay_mark_razed_city>(c, depth, MapView(c, view), int32_t(x()), int32_t(y()), no_colour);
			} else {
				const uint32_t colour = colour_of(c, entry().player());
				direct_at<replay_mark_razed_city>(c, depth, MapView(c, view), int32_t(x()), int32_t(y()), colour);
			}
			if (const uint32_t at = find(c, x(), y())) {
				rc::wr32(c.mem, at + 4, free_slot);
				rc::wr32(c.mem, at, free_slot);
			}
			break;
		}
		case Replay::city_taken: mark(); break;
		case Replay::territory:
			if (entry().player()) {
				const uint32_t colour = colour_of(c, entry().player());
				direct_at<replay_paint_tile_territory>(c, depth, MapView(c, view), int32_t(x()), int32_t(y()), colour);
			} else {
				direct_at<replay_clear_tile_territory>(c, depth, MapView(c, view), int32_t(x()), int32_t(y()));
			}
			if (find(c, x(), y())) mark();
			break;
		default: break;
		}
		const int32_t turn = ReplayTurn(c, ListNode(c, self.cursor()).value()).turn();
		direct_at<replay_screen_show_entry>(c, depth, the_screen(c), entry(), turn, uint8_t{0});
	}
}

// The turn at the log's cursor undone on `view`, entry by entry: a city
// founded greyed as a razed one is, a city razed or taken marked again, a
// territory's change painted in its old owner's colour, or cleared where it
// had none; the view's dirty tiles drawn, and unless `quiet` the entry handed
// to the screen to take its row off, with the turn's number.
void replay_undraw_turn(rc::Cpu& c, Replay self, MapView view, uint8_t quiet) {
	// The calls go below the original's four saved registers.
	constexpr uint32_t at = 0x10;
	const auto entries = [&] { return ReplayTurn(c, ListNode(c, self.cursor()).value()).entries(); };
	for (uint32_t node = ListNode(c, entries()).next(); node != entries(); node = ListNode(c, node).next()) {
		const auto entry = [&] { return ReplayEntry(c, ListNode(c, node).value()); };
		const auto x = [&] { return int32_t(uint16_t(entry().x())); };
		const auto y = [&] { return int32_t(uint16_t(entry().y())); };
		switch (uint8_t{entry().kind()}) {
		case Replay::city_founded_0:
		case Replay::city_founded:
			virtual_at(c, at, rc::rd32(c.mem, globals::jgl), jgl_is_rgb565);
			direct_at<replay_mark_razed_city>(c, at, view, x(), y(), no_colour);
			break;
		case Replay::city_razed:
		case Replay::city_razed_own:
		case Replay::city_taken: direct_at<replay_mark_city>(c, at, view, x(), y()); break;
		case Replay::territory:
			if (const uint8_t old = entry().other()) {
				const uint32_t colour = colour_of(c, old, at);
				direct_at<replay_paint_tile_territory>(c, at, view, x(), y(), colour);
			} else {
				direct_at<replay_clear_tile_territory>(c, at, view, x(), y());
			}
			break;
		default: break;
		}
		direct_at<map_view_redraw_tiles>(c, at, view, uint8_t{0});
		if (!quiet) {
			const int32_t turn = ReplayTurn(c, ListNode(c, self.cursor()).value()).turn();
			direct_at<replay_screen_show_entry>(c, at, the_screen(c), entry(), turn, uint8_t{1});
		}
	}
}

} // namespace civ3::ui

CIV3_ADAPTER(replay_draw_turn, civ3::ui::replay_draw_turn);
CIV3_ADAPTER(replay_undraw_turn, civ3::ui::replay_undraw_turn);
