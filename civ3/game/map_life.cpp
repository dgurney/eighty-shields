// The map's destructor (which inlines its renderer's), its deleting
// destructor and its WRLD record's DataIO's, its freeing, those of its base,
// and the destructor of its list of landmasses by id.

#include "civ3/crt/runtime.h"
#include "civ3/engine/flc.h"
#include "civ3/game/map_life.h"
#include "civ3/guest/override.h"
#include "civ3/ui/map_renderer.h"

CIV3_HAND_WRITTEN(map_renderer_free_resource_sprites);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(surface_destruct);

namespace {

using civ3::gaddr;
using civ3::IdList;
using civ3::Map;
using rc::Cpu;

// The renderer's arrays of sprites, as its destructor takes them down: each
// one's offset in the renderer and its count of sprites, in that order.
struct SpriteArray {
	uint32_t at, count;
};
constexpr SpriteArray sprite_arrays[] = {
	{0x191a4, 0x2d9}, {0x18ee4, 0x10}, {0x18cd4, 0xc}, {0x18b1c, 0xa}, {0x189bc, 0x8}, {0x186fc, 0x10},
	{0x1859c, 0x8},   {0x1801c, 0x20}, {0x102d0, 0x2d9}, {0xfa90, 0x30}, {0xef90, 0x40}, {0xed80, 0xc},
	{0xec20, 0x8},    {0xe120, 0x40},  {0xdaf0, 0x24},  {0xd5c8, 0x1e}, {0xd1a8, 0x18}, {0xc6a8, 0x40},
	{0xc498, 0xc},    {0xc338, 0x8},   {0xc204, 0x7},   {0xc154, 0x4},  {0xc0d0, 0x3},  {0xc04c, 0x3},
	{0xbfc8, 0x3},    {0xbf44, 0x3},   {0xbec0, 0x3},   {0xbe3c, 0x3},  {0xbe10, 0x1},  {0xbde4, 0x1},
	{0xb998, 0x19},   {0xb54c, 0x19},  {0xb4c8, 0x3},   {0xb444, 0x3},  {0xb2e4, 0x8},  {0xb234, 0x4},
	{0xb184, 0x4},    {0xb0d4, 0x4},   {0xb07c, 0x2},   {0xb024, 0x2},  {0x8424, 0x100}, {0x5564, 0x110},
	{0x4fe4, 0x20},   {0x41f8, 0x51},  {0x3f38, 0x10},
};
// Its three sprites of its own, last to first.
constexpr uint32_t sprites[] = {0x3f0c, 0x3ee0, 0x3eb4};

void free_resource_counts(Cpu& c, const Map& self) {
	if (!self.resource_counts()) return;
	civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(self.resource_counts().get()));
	self.resource_counts().set(0);
}

} // namespace

namespace civ3::map {

void destruct(Cpu& c, Map self) {
	const uint32_t renderer = self.addr + Map::renderer_at;
	rc::wr32(c.mem, renderer, globals::map_renderer_vtable);
	call_method(c, civ3_map_renderer_free_resource_sprites, renderer);
	for (const SpriteArray& a : sprite_arrays)
		direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(renderer + a.at), Sprite::size,
		                                           static_cast<int32_t>(a.count), entries::sprite_destruct);
	for (const uint32_t at : sprites) {
		rc::wr32(c.mem, renderer + at, globals::sprite_vtable);
		call_method(c, civ3_sprite_release, renderer + at);
	}
	call_method(c, civ3_surface_destruct, renderer);
	direct<landmass_list::destruct>(c, self.landmasses());
	// The DataIO of a null map is at 0; its callers never pass one.
	call_method(c, civ3_dataio_destruct, self ? self.world_record().addr : 0);
	direct<base_destruct>(c, self);
}

// The original's helper makes the counts anew, of a count it is given, after
// freeing them; this, its only caller, gives it none.
void free_all(Cpu& c, Map self) {
	free_resource_counts(c, self);
	self.call_virtual(c, Map::free_tiles_slot);
	self.call_virtual(c, Map::clear_continents_slot);
}

void base_destruct(Cpu& c, Map self) {
	self.vtable() = globals::map_base_vtable;
	free_resource_counts(c, self);
	self.call_virtual(c, Map::free_tiles_slot);
}

Map base_scalar_deleting_destructor(Cpu& c, Map self, uint32_t flags) {
	// The base's destructor, which the original inlines.
	self.vtable() = globals::map_base_vtable;
	free_resource_counts(c, self);
	self.call_virtual(c, Map::free_tiles_slot);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

void base_free(Cpu& c, Map self) {
	free_resource_counts(c, self);
	self.call_virtual(c, Map::free_tiles_slot);
}

Map scalar_deleting_destructor(Cpu& c, Map self, uint32_t flags) {
	direct<destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

Map io_delete(Cpu& c, uint32_t io, uint32_t flags) {
	return direct<scalar_deleting_destructor>(c, Map(c, io - static_cast<uint32_t>(offsetof(Map::Layout, world_record))),
	                                          flags);
}

} // namespace civ3::map

namespace civ3::landmass_list {

void destruct(Cpu& c, IdList self) {
	rc::wr32(c.mem, self.addr, globals::landmass_list_vtable);
	if (!self.slots()) return;
	self.free_head() = -1;
	self.free_count() = 0;
	self.last() = -1;
	for (int32_t i = 0; i < self.capacity(); ++i) {
		const IdSlot slot = self.slots()[static_cast<uint32_t>(i)];
		slot.next_free() = -1;
		if (const uint32_t item = slot.item()) call_virtual(c, item, 0, {1});
		slot.item() = 0;
	}
	direct<crt::operator_delete>(c, gaddr<void>(self.slots().get()));
	self.slots().set(0);
}

// The deleting destructor (its vtable's slot 0): the destructor inlined,
// then the list's block freed where the flags' bit 0 says.
IdList delete_with(Cpu& c, IdList self, uint32_t flags) {
	destruct(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

} // namespace civ3::landmass_list

CIV3_ADAPTER(map_destruct, civ3::map::destruct);
CIV3_ADAPTER(map_scalar_deleting_destructor, civ3::map::scalar_deleting_destructor);
CIV3_ADAPTER(map_io_delete, civ3::map::io_delete);
CIV3_ADAPTER(map_free, civ3::map::free_all);
CIV3_ADAPTER(map_base_destruct, civ3::map::base_destruct);
CIV3_ADAPTER(map_base_scalar_deleting_destructor, civ3::map::base_scalar_deleting_destructor);
CIV3_ADAPTER(map_base_free, civ3::map::base_free);
CIV3_ADAPTER(landmass_list_destruct, civ3::landmass_list::destruct);
CIV3_ADAPTER(landmass_list_delete, civ3::landmass_list::delete_with);
