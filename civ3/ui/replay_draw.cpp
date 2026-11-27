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
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/ui/map_view.h"
#include "civ3/ui/replay_screen.h"

namespace {

using civ3::ListNode;
using civ3::Replay;
using civ3::ReplayEntry;
using civ3::ReplayTurn;
using civ3::biq::IntVector;
using rc::Cpu;

// The calls go below the original's frame: its 0x14 bytes of locals and the
// four registers it saves.
constexpr uint32_t depth = 0x24;
// The colour used for a razed city whose owner is absent. The original
// asks jgl's IsRGB565 (jgl/include/jgl/surface.h) and ignores its answer.
constexpr uint32_t no_colour = 0x80000000u;
// The tiles' slots the vector grows by, and a free slot's x and y.
constexpr uint32_t grow_by = 10;
constexpr int32_t free_slot = -1;

struct ReplayCityTileLayout {
	int32_t x;
	int32_t y;
};
static_assert(offsetof(ReplayCityTileLayout, y) == 4);
static_assert(sizeof(ReplayCityTileLayout) == 8);

struct ReplayCityTile : civ3::View<ReplayCityTile, ReplayCityTileLayout> {
	using View::View;
	CIV3_FIELDS(x, y)

	void set(int32_t new_x, int32_t new_y) const {
		x() = new_x;
		y() = new_y;
	}
};

CIV3_GLOBAL(tiles, replay_city_tiles, IntVector);
CIV3_GLOBAL(count, replay_city_tile_count, uint32_t);

// The original's checked subscript (0x0058c170) accepts every index here.
// The vector grows before count reaches its number of allocated slots.
ReplayCityTile slot(Cpu& c, uint32_t i) {
	return civ3::Bytes(tiles(c).first()).at<ReplayCityTile>(i * sizeof(ReplayCityTileLayout));
}

// A founded city's tile kept: in the first free slot (x below 0), else at
// the count of tiles, which grows, the slots grown by ten where it reaches
// theirs. The original's new slots take a pair of its frame that nothing
// sets (0x0058b9b7, 0x0058ba71), which decides whether they count as free:
// the rewrite takes them free, as the slots its razed cities free are
// (docs/re/departures.md, "The replay's new slots for founded cities").
void keep(Cpu& c, int32_t x, int32_t y) {
	civ3::storage_t<ReplayCityTile> fill_storage{};
	const ReplayCityTile fill = civ3::local_view<ReplayCityTile>(fill_storage);
	for (uint32_t i = 0; i < civ3::int_vector::pairs_count(c, tiles(c)); ++i) {
		if (slot(c, i).x() < 0) {
			slot(c, i).set(x, y);
			return;
		}
	}
	if (count(c) >= civ3::int_vector::pairs_count(c, tiles(c))) {
		fill.set(free_slot, free_slot);
		civ3::direct_at<civ3::int_vector::lava_resize>(c, depth, tiles(c),
			civ3::int_vector::pairs_count(c, tiles(c)) + grow_by, fill.ptr());
	}
	slot(c, count(c)).set(x, y);
	count(c) = count(c) + 1;
}

// The first slot of (x, y), or 0.
ReplayCityTile find(Cpu& c, int32_t x, int32_t y) {
	const uint32_t size = civ3::int_vector::pairs_count(c, tiles(c));
	for (uint32_t i = 0; i < size; ++i) {
		const ReplayCityTile tile = slot(c, i);
		if (tile.x() == x && tile.y() == y) return tile;
	}
	return {c, 0};
}

uint32_t colour_of(Cpu& c, uint8_t player, uint32_t at = depth) {
	return civ3::direct_at<civ3::players::civ_color>(c, at, civ3::player(c, player));
}

// A node of the replay's list of turns, its turn.
ReplayTurn turn_of(rc::Cpu& c, ListNode node) { return ReplayTurn(c, node.value().get().as<ReplayTurn>()); }

} // namespace

namespace civ3::ui {

// The turn at the log's cursor drawn on `view` (the replay screen's map
// view), entry by entry: a city founded marked and its tile kept, a city
// razed marked in its owner's colour, or no one's, and its tile dropped, a
// city taken marked, and a territory's change painted, or cleared for no
// one, with the mark of a city kept there drawn again over it; then the
// entry handed to the screen with the turn's number.
void replay_draw_turn(rc::Cpu& c, Replay self, MapView view) {
	IntVector v = tiles(c);
	v.last().set(v.first().get());
	count(c) = 0;
	const auto entries = [&]() -> gaddr<ListNode> { return turn_of(c, *self.cursor()).entries().get(); };
	for (ListNode node = *ListNode(c, entries()).next(); node.ptr() != entries(); node = *node.next()) {
		const auto entry = [&] { return ReplayEntry(c, node.value().get().as<ReplayEntry>()); };
		const auto x = [&] { return int32_t{uint16_t(entry().x())}; };
		const auto y = [&] { return int32_t{uint16_t(entry().y())}; };
		const auto mark = [&] { direct_at<replay_mark_city>(c, depth, view, x(), y()); };
		switch (uint8_t{entry().kind()}) {
		case Replay::city_founded_0:
		case Replay::city_founded:
			mark();
			keep(c, x(), y());
			break;
		case Replay::city_razed:
		case Replay::city_razed_own: {
			if (entry().kind() == Replay::city_razed) {
				jgl_object_ptr(c)->is_rgb565_at(c, depth);
				direct_at<replay_mark_razed_city>(c, depth, view, x(), y(), no_colour);
			} else {
				const uint32_t colour = colour_of(c, entry().player());
				direct_at<replay_mark_razed_city>(c, depth, view, x(), y(), colour);
			}
			if (const ReplayCityTile tile = find(c, x(), y())) {
				tile.y() = free_slot;
				tile.x() = free_slot;
			}
			break;
		}
		case Replay::city_taken: mark(); break;
		case Replay::territory:
			if (entry().player()) {
				const uint32_t colour = colour_of(c, entry().player());
				direct_at<replay_paint_tile_territory>(c, depth, view, x(), y(), colour);
			} else {
				direct_at<replay_clear_tile_territory>(c, depth, view, x(), y());
			}
			if (find(c, x(), y())) mark();
			break;
		default: break;
		}
		const int32_t turn = turn_of(c, *self.cursor()).turn();
		direct_at<replay_screen_show_entry>(c, depth, the_replay_screen(c), entry(), turn, uint8_t{0});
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
	const auto entries = [&]() -> gaddr<ListNode> { return turn_of(c, *self.cursor()).entries().get(); };
	for (ListNode node = *ListNode(c, entries()).next(); node.ptr() != entries(); node = *node.next()) {
		const auto entry = [&] { return ReplayEntry(c, node.value().get().as<ReplayEntry>()); };
		const auto x = [&] { return int32_t(uint16_t(entry().x())); };
		const auto y = [&] { return int32_t(uint16_t(entry().y())); };
		switch (uint8_t{entry().kind()}) {
		case Replay::city_founded_0:
		case Replay::city_founded:
			jgl_object_ptr(c)->is_rgb565_at(c, at);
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
			const int32_t turn = turn_of(c, *self.cursor()).turn();
			direct_at<replay_screen_show_entry>(c, at, the_replay_screen(c), entry(), turn, uint8_t{1});
		}
	}
}

} // namespace civ3::ui

CIV3_ADAPTER(replay_draw_turn, civ3::ui::replay_draw_turn);
CIV3_ADAPTER(replay_undraw_turn, civ3::ui::replay_undraw_turn);
