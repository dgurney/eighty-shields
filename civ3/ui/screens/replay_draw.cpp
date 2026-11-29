// The replay screen's drawing of a turn of the replay log
// (civ3/include/civ3/game/replay.h) on its map view: each entry of the turn
// at the log's cursor marked on the view and handed to the screen, and the
// tiles of the cities founded in the turn kept in a vector, so that a
// territory's change redraws their marks over it and a city razed drops its;
// and its undoing, as the screen steps back.

#include "civ3/game/biq/unit_type.h"
#include "civ3/engine/state.h"
#include "civ3/game/int_vector.h"
#include "civ3/game/player.h"
#include "civ3/game/replay.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/ui/map_view.h"
#include "civ3/ui/replay_screen.h"
#include "civ3/ui/state.h"

namespace {

using civ3::ListNode;
using civ3::Replay;
using civ3::ReplayEntry;
using civ3::ReplayTurn;
using civ3::biq::IntVector;
// The calls go below the original's frame: its 0x14 bytes of locals and the
// four registers it saves.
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

CIV3_GLOBAL(count, replay_city_tile_count, uint32_t);

// The original's checked subscript (0x0058c170) accepts every index here.
// The vector grows before count reaches its number of allocated slots.
ReplayCityTile slot(uint32_t i) {
	return civ3::Bytes(civ3::the_replay_city_tiles().first()).at<ReplayCityTile>(i * sizeof(ReplayCityTileLayout));
}

// A founded city's tile kept: in the first free slot (x below 0), else at
// the count of tiles, which grows, the slots grown by ten where it reaches
// theirs. The original's new slots take a pair of its frame that nothing
// sets (0x0058b9b7, 0x0058ba71), which decides whether they count as free:
// initialize them as free, matching the slots freed by razed cities.
void keep(int32_t x, int32_t y) {
	civ3::storage_t<ReplayCityTile> fill_storage{};
	const ReplayCityTile fill = civ3::local_view<ReplayCityTile>(fill_storage);
	for (uint32_t i = 0; i < civ3::int_vector::pairs_count(civ3::the_replay_city_tiles()); ++i) {
		if (slot(i).x() < 0) {
			slot(i).set(x, y);
			return;
		}
	}
	if (count() >= civ3::int_vector::pairs_count(civ3::the_replay_city_tiles())) {
		fill.set(free_slot, free_slot);
		civ3::int_vector::lava_resize(civ3::the_replay_city_tiles(), civ3::int_vector::pairs_count(civ3::the_replay_city_tiles()) + grow_by, fill.ptr());
	}
	slot(count()).set(x, y);
	count() = count() + 1;
}

// The first slot of (x, y), or 0.
ReplayCityTile find(int32_t x, int32_t y) {
	const uint32_t size = civ3::int_vector::pairs_count(civ3::the_replay_city_tiles());
	for (uint32_t i = 0; i < size; ++i) {
		const ReplayCityTile tile = slot(i);
		if (tile.x() == x && tile.y() == y) return tile;
	}
	return ReplayCityTile::none();
}

uint32_t colour_of(uint8_t player) {
	return civ3::players::civ_color(civ3::player(player));
}

// A node of the replay's list of turns, its turn.
ReplayTurn turn_of(ListNode node) { return ReplayTurn(node.value().get().as<ReplayTurn>()); }

} // namespace

namespace civ3::ui {

// The turn at the log's cursor drawn on `view` (the replay screen's map
// view), entry by entry: a city founded marked and its tile kept, a city
// razed marked in its owner's colour, or no one's, and its tile dropped, a
// city taken marked, and a territory's change painted, or cleared for no
// one, with the mark of a city kept there drawn again over it; then the
// entry handed to the screen with the turn's number.
void replay_draw_turn(Replay self, MapView view) {
	IntVector v = the_replay_city_tiles();
	v.last().set(v.first().get());
	count() = 0;
	const auto entries = [&]() -> gaddr<ListNode> { return turn_of(*self.cursor()).entries().get(); };
	for (ListNode node = *ListNode(entries()).next(); node.ptr() != entries(); node = *node.next()) {
		const auto entry = [&] { return ReplayEntry(node.value().get().as<ReplayEntry>()); };
		const auto x = [&] { return int32_t{uint16_t(entry().x())}; };
		const auto y = [&] { return int32_t{uint16_t(entry().y())}; };
		const auto mark = [&] { replay_mark_city(view, x(), y()); };
		switch (uint8_t{entry().kind()}) {
		case Replay::city_founded_0:
		case Replay::city_founded:
			mark();
			keep(x(), y());
			break;
		case Replay::city_razed:
		case Replay::city_razed_own: {
			if (entry().kind() == Replay::city_razed) {
				the_jgl()->is_rgb565();
				replay_mark_razed_city(view, x(), y(), no_colour);
			} else {
				const uint32_t colour = colour_of(entry().player());
				replay_mark_razed_city(view, x(), y(), colour);
			}
			if (const ReplayCityTile tile = find(x(), y())) {
				tile.y() = free_slot;
				tile.x() = free_slot;
			}
			break;
		}
		case Replay::city_taken: mark(); break;
		case Replay::territory:
			if (entry().player()) {
				const uint32_t colour = colour_of(entry().player());
				replay_paint_tile_territory(view, x(), y(), colour);
			} else {
				replay_clear_tile_territory(view, x(), y());
			}
			if (find(x(), y())) mark();
			break;
		default: break;
		}
		const int32_t turn = turn_of(*self.cursor()).turn();
		replay_screen_show_entry(the_replay_screen(), entry(), turn, uint8_t{0});
	}
}

// The turn at the log's cursor undone on `view`, entry by entry: a city
// founded greyed as a razed one is, a city razed or taken marked again, a
// territory's change painted in its old owner's colour, or cleared where it
// had none; the view's dirty tiles drawn, and unless `quiet` the entry handed
// to the screen to take its row off, with the turn's number.
void replay_undraw_turn(Replay self, MapView view, uint8_t quiet) {
	// The calls go below the original's four saved registers.
	const auto entries = [&]() -> gaddr<ListNode> { return turn_of(*self.cursor()).entries().get(); };
	for (ListNode node = *ListNode(entries()).next(); node.ptr() != entries(); node = *node.next()) {
		const auto entry = [&] { return ReplayEntry(node.value().get().as<ReplayEntry>()); };
		const auto x = [&] { return int32_t(uint16_t(entry().x())); };
		const auto y = [&] { return int32_t(uint16_t(entry().y())); };
		switch (uint8_t{entry().kind()}) {
		case Replay::city_founded_0:
		case Replay::city_founded:
			the_jgl()->is_rgb565();
			replay_mark_razed_city(view, x(), y(), no_colour);
			break;
		case Replay::city_razed:
		case Replay::city_razed_own:
		case Replay::city_taken: replay_mark_city(view, x(), y()); break;
		case Replay::territory:
			if (const uint8_t old = entry().other()) {
				const uint32_t colour = colour_of(old);
				replay_paint_tile_territory(view, x(), y(), colour);
			} else {
				replay_clear_tile_territory(view, x(), y());
			}
			break;
		default: break;
		}
		map_view_redraw_tiles(view, uint8_t{0});
		if (!quiet) {
			const int32_t turn = turn_of(*self.cursor()).turn();
			replay_screen_show_entry(the_replay_screen(), entry(), turn, uint8_t{1});
		}
	}
}

} // namespace civ3::ui

