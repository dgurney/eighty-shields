// The scenario's flavours, its FLAV section (docs/re/bic.md, "FLAV"): the
// heap object at the scenario's `flavors`, whose std::vector holds one group
// of flavours, each with its relations to the others. Laid out flat, the
// same in both releases. Its write is in civ3/game/biq/flavor.cpp; its
// reset and readers stay recompiled.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/native.h"
#include "civ3/view.h"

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

// The FLAV section's object: a class with a vtable (0x006899f0 / 0x0066c900,
// its scalar deleting destructor), the section's group version and count,
// and the flavours.
struct FlavorsLayout {
	uint32_t vtable;                   // 0x00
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

	// What a new flavour is (the reset's and the flavour reader's defaults).
	static constexpr int32_t current_version = 1, default_relation_count = 7;
};

namespace flavors {

// write(file): the version, the count and each flavour, after the vector is
// made as many as the count.
void write(rc::Cpu& c, Flavors f, gaddr<CrtFile> file);

} // namespace flavors

} // namespace civ3::biq

CIV3_NATIVE(thiscall, civ3::biq::flavors::write, flavors_write);
