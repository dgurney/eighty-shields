// The scenario's flavours, its FLAV section (docs/re/bic.md, "FLAV"): the
// FLAV object's write, the same code in both releases. The writer writes
// the section's tag, and the object the rest: no record's length, so not
// RecordWriter's shape. The object's reset and readers stay recompiled.
//
// The vectors are MSVC 6's, whose methods stay recompiled and are called as
// the original calls them: std::vector<int>'s resize, and std::vector<Flavor>'s
// insert(where, n, &value) and erase(first, last).

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/flavor.h"
#include "civ3/override.h"

CIV3_RECOMPILED(int_vector_resize);
CIV3_RECOMPILED(flavor_vector_insert);
CIV3_RECOMPILED(flavor_vector_erase);

namespace {

using civ3::biq::Flavor;
using civ3::biq::Flavors;
using civ3::biq::FlavorVector;

constexpr uint32_t flavor_size = sizeof(Flavor::Layout);

// The flavours, as the original counts them (a signed division), which it
// compares unsigned.
uint32_t vector_size(const FlavorVector& v) {
	if (!v.first()) return 0;
	return static_cast<uint32_t>(static_cast<int32_t>(v.last().get() - v.first().get()) /
	                             static_cast<int32_t>(flavor_size));
}

} // namespace

// The version and the count, then the vector made as many flavours as the
// count, as the reader makes it: new ones are copies of a default flavour
// (version 1, no name, 7 relations of 0), extra ones erased. The reader and
// the reset leave it so, and nothing else sets the count, so the game's
// writes never change it; the default's block of relations is allocated and
// freed whatever happens. Then each flavour: its version, name and
// relation_count, and `relation_count` ints from its vector's start,
// whatever the vector holds, as PRTO's lists are written (all with
// `fwrite(x, size, 1)`).
void civ3::biq::flavors::write(rc::Cpu& c, Flavors f, gaddr<CrtFile> file) {
	// The default flavour and the 0 its relations' resize takes, whose
	// addresses go to the vectors' methods, are in the frame, and the calls
	// below them. Its allocator byte is the one the original copies from an
	// uninitialised byte of its frame, which the insert copies to the new
	// flavours.
	constexpr uint32_t depth = flavor_size + 4;
	const Flavor value(c, c.esp - flavor_size);
	const uint32_t zero = c.esp - depth;
	const uint8_t allocator = rc::rd8(c.mem, c.esp - 0x12d);
	const auto put = [&](uint32_t at, uint32_t size) { direct_at<crt::fwrite>(c, depth, at, size, 1u, file); };
	put(f.version().addr, 4);
	put(f.count().addr, 4);
	const civ3::biq::IntVector relations = value.relations();
	relations.allocator() = allocator;
	relations.first().set(0);
	relations.last().set(0);
	relations.end().set(0);
	value.version() = Flavors::current_version;
	value.name().set("");
	value.relation_count() = Flavors::default_relation_count;
	rc::wr32(c.mem, zero, 0);
	method_at(c, depth, civ3_int_vector_resize, relations.addr,
	          {static_cast<uint32_t>(Flavors::default_relation_count), zero});
	const uint32_t count = static_cast<uint32_t>(f.count().get());
	const FlavorVector v = f.flavors();
	const uint32_t size = vector_size(v);
	if (size < count)
		method_at(c, depth, civ3_flavor_vector_insert, v.addr, {v.last().get(), count - size, value.addr});
	else if (v.first() && count < size)
		method_at(c, depth, civ3_flavor_vector_erase, v.addr, {v.first().get() + count * flavor_size, v.last().get()});
	direct_at<crt::operator_delete>(c, depth, gaddr<void>(relations.first().get()));
	for (int32_t i = 0; i < f.count(); ++i) {
		const Flavor flavor = f.flavors().first()[static_cast<uint32_t>(i)];
		put(flavor.version().addr, 4);
		put(flavor.name().addr, sizeof(Flavor::Layout::name));
		put(flavor.relation_count().addr, 4);
		for (int32_t j = 0; j < flavor.relation_count(); ++j)
			put(flavor.relations().first()[static_cast<uint32_t>(j)].addr, 4);
	}
}

CIV3_ADAPTER(flavors_write, civ3::biq::flavors::write);
