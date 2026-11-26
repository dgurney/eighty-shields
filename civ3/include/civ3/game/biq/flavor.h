// The scenario's flavours, its FLAV section: the
// heap object at the scenario's `flavors`, whose std::vector holds one group
// of flavours, each with its relations to the others. Laid out flat. Its
// methods are in civ3/game/biq/flavor.cpp.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/guest/native.h"
#include "civ3/guest/virtual.h"
#include "civ3/guest/view.h"

namespace civ3::biq {

// A flavour: the file's record, a version, a name and the relations, which
// MSVC 6's std::vector<int> holds.
struct FlavorLayout {
	int32_t version;                   // 0x000, 1: the reader throws on another
	char name[256];                    // 0x004
	int32_t relation_count;            // 0x104, the group's count from the reset
	embed<IntVector> relations;        // 0x108, by flavour: the reset's 100 for itself, 50 for the others
};
static_assert(offsetof(FlavorLayout, name) == 0x004);
static_assert(offsetof(FlavorLayout, relation_count) == 0x104);
static_assert(offsetof(FlavorLayout, relations) == 0x108);
static_assert(sizeof(FlavorLayout) == 0x118);

struct Flavor : View<Flavor, FlavorLayout> {
	using View::View;
	CIV3_FIELDS(version, name, relation_count, relations)
};

// MSVC 6's std::vector<Flavor>, as IntVector is std::vector<int>.
struct FlavorVectorLayout {
	uint8_t allocator;                 // 0x00
	uint8_t pad0[3];
	gaddr<Flavor> first;               // 0x04
	gaddr<Flavor> last;                // 0x08
	gaddr<Flavor> end;                 // 0x0c
};
static_assert(offsetof(FlavorVectorLayout, first) == 0x04);
static_assert(offsetof(FlavorVectorLayout, last) == 0x08);
static_assert(offsetof(FlavorVectorLayout, end) == 0x0c);
static_assert(sizeof(FlavorVectorLayout) == 0x10);

struct FlavorVector : View<FlavorVector, FlavorVectorLayout> {
	using View::View;
	CIV3_FIELDS(allocator, first, last, end)
};

// The FLAV section's object: a class with a vtable (0x0066c900,
// its scalar deleting destructor), the section's group version and count,
// and the flavours.
struct FlavorsLayout {
	vptr vtable;                   // 0x00
	int32_t version;                   // 0x04, 1: the reader throws on another
	int32_t count;                     // 0x08, 7 from the reset; the reader and the reset make `flavors` as many
	embed<FlavorVector> flavors;       // 0x0c
};
static_assert(offsetof(FlavorsLayout, version) == 0x04);
static_assert(offsetof(FlavorsLayout, count) == 0x08);
static_assert(offsetof(FlavorsLayout, flavors) == 0x0c);
static_assert(sizeof(FlavorsLayout) == 0x1c);

struct Flavors : View<Flavors, FlavorsLayout> {
	using View::View;
	CIV3_FIELDS(vtable, version, count, flavors)
	CIV3_VIRTUAL(delete_with, 0, Flavors(uint32_t))

	// What a new flavour is (the reset's and the flavour reader's defaults).
	static constexpr int32_t current_version = 1, default_relation_count = 7;
};

namespace flavor {
uint32_t set_defaults(rc::Cpu& c, Flavor f);
uint32_t destruct(rc::Cpu& c, Flavor f);

// A flavour's record read from `file` (FLAV's reader's, for each flavour):
// the defaults first (version 1, no name, seven relations of 0), then the
// version, which must be 1, the name, the count, and as many relations.
void read(rc::Cpu& c, Flavor f, gaddr<CrtFile> file);

} // namespace flavor

namespace flavors {
uint32_t size(rc::Cpu& c, FlavorVector v);

// write(file): the version, the count and each flavour, after the vector is
// made as many as the count.
void write(rc::Cpu& c, Flavors f, gaddr<CrtFile> file);
// The constructor (the scenario's, which makes the object on the heap),
// its vector empty and then reset; the destructor and the scalar deleting
// destructor, slot 0 of the vtable.
Flavors construct(rc::Cpu& c, Flavors f);
void destruct(rc::Cpu& c, Flavors f);
Flavors scalar_deleting_destructor(rc::Cpu& c, Flavors f, uint32_t flags);
// The seven default flavours, and FLAV's section read from `file`.
void reset(rc::Cpu& c, Flavors f);
void read(rc::Cpu& c, Flavors f, gaddr<CrtFile> file);
// The affinity of two sets of flavours, a bit each: the mean of their
// relations, 50 for none.
int32_t affinity(rc::Cpu& c, Flavors f, uint32_t ours, uint32_t theirs);
// std::vector<Flavor>'s insert(pos, n, &value) and erase(first, last).
void vector_insert(rc::Cpu& c, FlavorVector v, gaddr<Flavor> pos, uint32_t n, Flavor value);
gaddr<Flavor> vector_erase(rc::Cpu& c, FlavorVector v, gaddr<Flavor> first, gaddr<Flavor> last);

} // namespace flavors

} // namespace civ3::biq

CIV3_NATIVE(thiscall, civ3::biq::flavors::write, flavors_write);
CIV3_NATIVE(thiscall, civ3::biq::flavor::read, flavor_read);
CIV3_NATIVE(thiscall, civ3::biq::flavors::construct, flavors_construct);
CIV3_NATIVE(thiscall, civ3::biq::flavors::destruct, flavors_destruct);
CIV3_NATIVE(thiscall, civ3::biq::flavors::scalar_deleting_destructor, flavors_scalar_deleting_destructor);
CIV3_NATIVE(thiscall, civ3::biq::flavors::reset, flavors_reset);
CIV3_NATIVE(thiscall, civ3::biq::flavors::read, flavors_read);
CIV3_NATIVE(thiscall, civ3::biq::flavors::affinity, flavors_affinity);
CIV3_NATIVE(thiscall, civ3::biq::flavors::vector_insert, flavor_vector_insert);
CIV3_NATIVE(thiscall, civ3::biq::flavors::vector_erase, flavor_vector_erase);
CIV3_NATIVE(thiscall, civ3::biq::flavor::set_defaults, flavor_set_defaults);
CIV3_NATIVE(thiscall, civ3::biq::flavor::destruct, flavor_destruct);
CIV3_NATIVE(thiscall, civ3::biq::flavors::size, flavor_vector_size);
