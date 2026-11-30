// Tile* construction, reset, serialization, and volcano/tile effects.

#include "civ3/crt/runtime.h"
#include "civ3/engine/state.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/saved_fields.h"
#include "civ3/engine/unit_art.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/int_vector.h"
#include "civ3/game/map.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario.h"
#include "civ3/game/source_literals.h"
#include "civ3/game/tile.h"
#include "civ3/game/tile_effect.h"
#include "civ3/guest/global.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
#include "civ3/game/interface.h"
#include "civ3/game/state.h"
#include "civ3/raw.h"

namespace {

using civ3::Animation;
using civ3::Tile;
using civ3::TileEffect;

CIV3_LITERAL(volcano_shake, int32_t[16], {0, 0, -11, 11, -15, 16, 6, -12, 6, 11, 0, 2, 16, 22, 11, 8});

constexpr uint32_t ocean = Tile::ocean;
constexpr uint32_t river_features = 0x0f000000;
constexpr uint32_t nowhere = 0xFFFFFFFFu;
constexpr int32_t first_major_with_version = 0x16;
constexpr int32_t first_minor_without_gap = 8;
constexpr uint32_t gap_before_view = 12;
constexpr uint32_t random_start_kind = 3;
constexpr int32_t effect_direction = 5;

Tile* tile_of(civ3::DataIO* io) {
	return civ3::containing<Tile*>(io, offsetof(Tile, io));
}

constexpr civ3::SavedRange<Tile> blocks[4] = {
	CIV3_SAVED(Tile, rivers, unknown_24),
	CIV3_SAVED(Tile, flags, flags),
	CIV3_SAVED(Tile, unknown_34, unknown_34),
	CIV3_SAVED(Tile, explored, radar_cover),
};

void set_block(Tile* t, int k) { t->io.set_block(t, blocks[k]); }

void remove_effect(Tile* t) {
	if (civ3::TileEffect* effect = t->effect)
		civ3::game::the_interface().remove_tile_effect(effect);
	t->effect = nullptr;
}

} // namespace

civ3::Tile* civ3::game::tile_construct(civ3::Tile* t) {
	civ3::game::tile_base_construct(t);
	civ3::engine::dataio_construct(&t->io);
	t->vtable = CIV3_VTABLE(tile_vtable);
	t->io.vtable = CIV3_VTABLE(tile_dataio_vtable);
	t->effect = 0;
	t->io.fourcc = civ3::record_code(reinterpret_cast<const uint8_t*>(::civ3::source_literals::str_tile.get()), true);
	return t;
}

civ3::Tile* civ3::game::tile_base_construct(civ3::Tile* t) {
	t->vtable = CIV3_VTABLE(tile_base_vtable);
	// Reset checks for flood plain before clearing flags.
	t->flags[Tile::terrain] = 0;
	civ3::tile::base::reset(t, ocean);
	return t;
}

namespace civ3::tile {

void base::reset(Tile* t, int32_t type) {
	// set_stage stores 0 for any value outside 2..4.
	t->set_stage(6);
	t->rivers = 0;
	t->clear_flags(static_cast<int32_t>(Tile::features), river_features, static_cast<int32_t>(nowhere), static_cast<int32_t>(nowhere));
	if (static_cast<uint32_t>(t->terrain_type()) == Tile::flood_plain)
		t->set_terrain(static_cast<int32_t>(Tile::desert));
	t->territory = 0;
	t->resource = -1;
	t->unit = -1;
	t->art = 0;
	t->old_flags = 0;
	for (uint32_t k = 0; k < 3; ++k) t->flags[k] = 0;
	t->barbarian_tribe = -1;
	t->city = -1;
	t->building = -1;
	t->landmass = -1;
	t->victory_location = -1;
	t->unknown_24 = 0;
	t->version = Tile::current_version;
	base::set_terrain_at(t, type, -1, -1);
	t->set_unknown_34(0);
	t->shake = 0;
}

void reset(Tile* t, int32_t type) {
	t->explored = 0;
	for (uint32_t k = 0; k < 3; ++k) t->visible[k] = 0;
	t->sight_mask = 0;
	t->visible_by_recon = 0;
	t->radar_cover = 0;
	for (uint32_t k = 0; k < 32; ++k) t->seen_overlays[k] = 0;
	t->city_area = -1;
	for (uint32_t k = 0; k < 32; ++k) t->connected_city[k] = -1;
	remove_effect(t);
	base::reset(t, type);
}

void destruct(Tile* t) {
	t->vtable = CIV3_VTABLE(tile_vtable);
	t->io.vtable = CIV3_VTABLE(tile_dataio_vtable);
	remove_effect(t);
	civ3::engine::dataio_destruct(&t->io);
	civ3::tile::base::destruct(t);
}

void start_effect(Tile* t, int32_t kind, int32_t x, int32_t y, uint8_t random_start, int32_t) {
	remove_effect(t);
	TileEffect* at(civ3::cast<TileEffect*>(civ3::crt::operator_new(uint32_t{sizeof(TileEffect)})));
	TileEffect* e = at;
	if (e) engine::animation_construct(&e->animation);
	t->effect = at;
	e->x = x;
	e->y = y;
	e->unknown_194 = 0;
	e->random_start = random_start;
	e->kind = kind;
	e->next = nullptr;
	e->prev = nullptr;
	Animation* a = &e->animation;
	civ3::animations::load_effect(&the_unit_art(), a, kind);
	a->tile_y = y;
	a->tile_x = x;
	const auto halved = [](int32_t v) { return static_cast<int32_t>(static_cast<uint32_t>(v) - static_cast<uint32_t>(v >> 31)) >> 1; };
	const int32_t px = halved(static_cast<int32_t>(static_cast<uint32_t>(x) << 7)), py = halved(static_cast<int32_t>(static_cast<uint32_t>(y) << 6));
	engine::animation_set_position(a, px, py);
	civ3::animations::set_target(a, px, py);
	a->direction = effect_direction;
	if (random_start) {
		a->kind = static_cast<int32_t>(random_start_kind);
		const auto frames = civ3::animations::art_frame_count(civ3::cast<civ3::UnitTypeArt*>(a->info), static_cast<int32_t>(random_start_kind));
		const auto r = static_cast<int32_t>(civ3::crt::rand());
		if (frames == 0) divide_error("tile_start_effect");
		a->frame = r % frames;
		a->queued_kind = 0;
	}
	TileEffect* last{tile_effects()};
	if (!last) {
		tile_effects() = e;
		return;
	}
	while (last->next) last = last->next;
	last->next = at;
	e->prev = last;
}

void stop_effect(Tile* t) { remove_effect(t); }

bool is_volcano(Tile* t) { return static_cast<uint32_t>(t->terrain_type()) == Tile::volcano; }

void volcano_offset(Tile* t, int32_t* x, int32_t*) {
	constexpr int32_t smoke = 9, lava = 10;
	TileEffect* effect = t->effect;
	if (!effect) return;
	const int32_t kind = effect->kind;
	if (kind != smoke && kind != lava) return;
	if (static_cast<uint32_t>(t->terrain_type()) != Tile::volcano) return;
	const int32_t shake = (volcano_shake.ptr())[t->shake];
	(*x) = (*x) + static_cast<uint32_t>(shake);
}

} // namespace civ3::tile

uint32_t civ3::game::tile_record_size(DataIO* io) {
	Tile* t = tile_of(io);
	uint32_t total = 0;
	for (int k = 0; k < 4; ++k) {
		set_block(t, k);
		total += civ3::engine::dataio_record_size(&t->io);
	}
	return total;
}

uint32_t civ3::game::tile_write(DataIO* io, void* bytes) {
	Tile* t = tile_of(io);
	uint32_t written = 0;
	for (int k = 0; k < 4; ++k) {
		const uint32_t n = civ3::write_saved_record(io, t, blocks[k], civ3::raw_bytes(static_cast<uint8_t*>(bytes) + static_cast<int32_t>(written)));
		if (!n) return written;
		written += n;
	}
	return written;
}

// Reads up to 4 TILE records depending on version; first tile latches tile_record_version.
uint32_t civ3::game::tile_read(DataIO* io, void* bytes) {
	Tile* t = tile_of(io);
	const uint32_t n = civ3::read_saved_record(io, t, blocks[0], civ3::raw_bytes(bytes));
	if (!n) return 0;
	if (civ3::save_major() < first_major_with_version) t->version = 0;
	auto&& known = tile_record_version();
	const int8_t version = t->version;
	if (version == known) {
		if (known == -1) known = 0;
	} else if (known != -1) {
		t->version = static_cast<int8_t>(known);
	} else {
		known = version > 0 ? version : 0;
	}
	uint32_t offset = n;
	if (t->version >= 3) {
		const uint32_t r = civ3::read_saved_record(io, t, blocks[1], civ3::raw_bytes(static_cast<uint8_t*>(bytes) + static_cast<int32_t>(n)));
		if (!r) return 0;
		offset += r;
	}
	if (t->version >= 5) {
		const uint32_t r = civ3::read_saved_record(io, t, blocks[2], civ3::raw_bytes(static_cast<uint8_t*>(bytes) + static_cast<int32_t>(offset)));
		if (!r) return 0;
		offset += r;
	}
	remove_effect(t);
	if (t->version >= Tile::current_version && civ3::save_minor() < first_minor_without_gap)
		offset += gap_before_view;
	civ3::tile::upgrade(t, civ3::the_scenario().old_format != 0);
	const uint32_t r = civ3::read_saved_record(io, t, blocks[3], civ3::raw_bytes(static_cast<uint8_t*>(bytes) + static_cast<int32_t>(offset)));
	if (!r) return 0;
	t->unit = -1;
	return r + offset;
}

int32_t* civ3::game::lava_at(civ3::biq::IntVector* v, const uint32_t i) {
	int32_t* const first = v->first;
	if (!first || static_cast<uint32_t>(static_cast<int32_t>(v->last - first) >> 1) <= i)
		civ3::game::lava_out_of_range(v);
	return (v->first + static_cast<int32_t>(i * 2));
}
