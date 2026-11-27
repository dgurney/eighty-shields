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
void free_resource_counts(const Map& self) {
	if (!self.resource_counts()) return;
	civ3::crt::operator_delete(gaddr<void>(self.resource_counts().get()));
	self.resource_counts().set(0);
}

} // namespace

namespace civ3::map {

void destruct(Map self) {
	const MapRenderer renderer = civ3::cast<MapRenderer>(self.renderer());
	// The map's destructor inlines the renderer's teardown after freeing its
	// resource sprites (0x005dc3cf); the first array is destroyed at 0x005dc3ec.
	renderer.vtable() = CIV3_VTABLE(map_renderer_vtable);
	ui::map_renderer_free_resource_sprites(renderer);
	ui::destroy_map_renderer_sprites(renderer);
	landmass_list::destruct(self.landmasses());
	// The DataIO of a null map is at 0; its callers never pass one.
	engine::dataio_destruct(self ? self.world_record() : DataIO(0));
	base_destruct(self);
}

// The original's helper makes the counts anew, of a count it is given, after
// freeing them; this, its only caller, gives it none.
void free_all(Map self) {
	free_resource_counts(self);
	self.free_tiles();
	self.clear_continents();
}

void base_destruct(Map self) {
	self.vtable() = CIV3_VTABLE(map_base_vtable);
	free_resource_counts(self);
	self.free_tiles();
}

Map base_scalar_deleting_destructor(Map self, uint32_t flags) {
	// The base's destructor, which the original inlines.
	self.vtable() = CIV3_VTABLE(map_base_vtable);
	free_resource_counts(self);
	self.free_tiles();
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

void base_free(Map self) {
	free_resource_counts(self);
	self.free_tiles();
}

Map scalar_deleting_destructor(Map self, uint32_t flags) {
	destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

Map io_delete(civ3::DataIO io, uint32_t flags) {
	return scalar_deleting_destructor(civ3::containing<Map>(io, uint32_t{offsetof(Map::Layout, world_record)}), flags);
}

} // namespace civ3::map

namespace civ3::landmass_list {

void destruct(IdList self) {
	self.vtable() = CIV3_VTABLE(landmass_list_vtable);
	if (!self.slots()) return;
	self.free_head() = -1;
	self.free_count() = 0;
	self.last() = -1;
	for (int32_t i = 0; i < self.capacity(); ++i) {
		const IdSlot slot = self.slots()[static_cast<uint32_t>(i)];
		slot.next_free() = -1;
		if (const gaddr<IdItem> item = slot.item()) IdItem(item).delete_with(1);
		slot.item() = 0;
	}
	crt::operator_delete(gaddr<void>(self.slots().get()));
	self.slots().set(0);
}

// The deleting destructor (its vtable's slot 0): the destructor inlined,
// then the list's block freed where the flags' bit 0 says.
IdList delete_with(IdList self, uint32_t flags) {
	destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

} // namespace civ3::landmass_list

