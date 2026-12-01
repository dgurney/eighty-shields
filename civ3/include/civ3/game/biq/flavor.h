// The scenario's flavours, its FLAV section: the
// heap object at the scenario's `flavors`, whose std::vector holds one group
// of flavours, each with its relations to the others. Laid out flat. Its
// methods are in civ3/game/biq/flavor.cpp.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/by_value.h"
#include "civ3/classes.h"

namespace civ3 { struct GameState; }

namespace civ3::biq {

// A flavour: the file's record, a version, a name and the relations, which
// MSVC 6's std::vector<int> holds.
struct Flavor {
	int32_t version;                   // 0x000, 1: the reader throws on another
	FixedString<256> name;             // 0x004
	int32_t relation_count;            // 0x104, the group's count from the reset
	IntVector relations;               // 0x108, by flavour: the reset's 100 for itself, 50 for the others
	CIV3_FIELDS(version, name, relation_count, relations)

	// Its constructor makes the relations empty and leaves the rest as the
	// storage has it; its copy (the vector's insert's) copies the relations
	// into a block of their own, which its destructor frees. Its assignment
	// is the vector's insert's and erase's own (civ3/game/biq/flavor.cpp).
	Flavor() = default;
	Flavor(const Flavor& from);
	Flavor& operator=(const Flavor&) = delete;

	uint32_t set_defaults();
	// A flavour's record read from `file` (FLAV's reader's, for each flavour):
	// the defaults first (version 1, no name, seven relations of 0), then the
	// version, which must be 1, the name, the count, and as many relations.
	void read(CrtFile* file);
};

// MSVC 6's std::vector<Flavor>, as IntVector is std::vector<int>.
struct FlavorVector {
	uint8_t allocator;                 // 0x00
	uint8_t pad0[3];
	Flavor* first;                     // 0x04
	Flavor* last;                      // 0x08
	Flavor* end;                       // 0x0c
	CIV3_FIELDS(allocator, first, last, end)

	// Empty; the destructor destroys the flavours and frees their block.
	FlavorVector();
	~FlavorVector();
	uint32_t size();
	// std::vector<Flavor>'s insert(pos, n, &value) and erase(first, last).
	void vector_insert(Flavor* pos, uint32_t n, Flavor* value);
	Flavor* vector_erase(Flavor* first, Flavor* last);
};

// The FLAV section's object: a class with a vtable (0x0066c900,
// its scalar deleting destructor), the section's group version and count,
// and the flavours.
struct Flavors {
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	int32_t version;                   // 0x04, 1: the reader throws on another
	int32_t count;                     // 0x08, 7 from the reset; the reader and the reset make `flavors` as many
	FlavorVector flavors;              // 0x0c
	CIV3_FIELDS(vtable, version, count, flavors)
	virtual Flavors* delete_with(uint32_t);

	// The constructor (the scenario's, which makes the object on the heap):
	// its vector empty, then the reset. The destructor resets it first, which
	// leaves as many flavours as its count, and then the vector's.
	explicit Flavors(GameState&);
	~Flavors();

	// What a new flavour is (the reset's and the flavour reader's defaults).
	static constexpr int32_t current_version = 1, default_relation_count = 7;

	// write(file): the version, the count and each flavour, after the vector is
	// made as many as the count.
	void write(CrtFile* file);
	// The seven default flavours, and FLAV's section read from `file`.
	void reset(GameState&);
	void read(GameState&, CrtFile* file);
	// The affinity of two sets of flavours, a bit each: the mean of their
	// relations, 50 for none.
	int32_t affinity(uint32_t ours, uint32_t theirs);

	void append_trait_name(GameState&, int32_t trait);
};

} // namespace civ3::biq

