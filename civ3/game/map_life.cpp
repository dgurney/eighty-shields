// The map's destructor (which inlines its renderer's), its deleting
// destructor and its WRLD record's DataIO's, its freeing, those of its base,
// and the destructor of its list of landmasses by id.

#include "civ3/engine/native/dataio.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/flc.h"
#include "civ3/game/map_life.h"
#include "civ3/guest/override.h"
#include "civ3/ui/map_renderer.h"

namespace {

using civ3::gaddr;
using civ3::IdList;
using civ3::Map;
using rc::Cpu;

void free_resource_counts(Cpu& c, const Map& self) {
	if (!self.resource_counts()) return;
	civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(self.resource_counts().get()));
	self.resource_counts().set(0);
}

} // namespace

namespace civ3::map {

void destruct(Cpu& c, Map self) {
	const MapRenderer renderer(c, self.renderer().addr);
	// The map's destructor inlines the renderer's teardown after freeing its
	// resource sprites (0x005dc3cf); the first array is destroyed at 0x005dc3ec.
	renderer.vtable() = CIV3_VTABLE(map_renderer_vtable);
	direct<ui::map_renderer_free_resource_sprites>(c, renderer);
	ui::destroy_map_renderer_sprites(c, renderer, 0);
	direct<landmass_list::destruct>(c, self.landmasses());
	// The DataIO of a null map is at 0; its callers never pass one.
	direct<engine::dataio_destruct>(c, self ? self.world_record() : DataIO(c, 0));
	direct<base_destruct>(c, self);
}

// The original's helper makes the counts anew, of a count it is given, after
// freeing them; this, its only caller, gives it none.
void free_all(Cpu& c, Map self) {
	free_resource_counts(c, self);
	::civ3::Map(c, self.addr).free_tiles(c);
	::civ3::Map(c, self.addr).clear_continents(c);
}

void base_destruct(Cpu& c, Map self) {
	self.vtable() = CIV3_VTABLE(map_base_vtable);
	free_resource_counts(c, self);
	::civ3::Map(c, self.addr).free_tiles(c);
}

Map base_scalar_deleting_destructor(Cpu& c, Map self, uint32_t flags) {
	// The base's destructor, which the original inlines.
	self.vtable() = CIV3_VTABLE(map_base_vtable);
	free_resource_counts(c, self);
	::civ3::Map(c, self.addr).free_tiles(c);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

void base_free(Cpu& c, Map self) {
	free_resource_counts(c, self);
	::civ3::Map(c, self.addr).free_tiles(c);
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
	self.vtable() = CIV3_VTABLE(landmass_list_vtable).addr;
	if (!self.slots()) return;
	self.free_head() = -1;
	self.free_count() = 0;
	self.last() = -1;
	for (int32_t i = 0; i < self.capacity(); ++i) {
		const IdSlot slot = self.slots()[static_cast<uint32_t>(i)];
		slot.next_free() = -1;
		if (const uint32_t item = slot.item()) IdItem(c, item).delete_with(c, 1);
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
