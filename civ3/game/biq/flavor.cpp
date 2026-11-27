// The scenario's flavours, its FLAV section: the FLAV object's
// constructor, destructors, reset, reads and write, the affinity of two sets
// of flavours, and std::vector<Flavor>'s insert and erase (MSVC 6's, with
// the flavour's copy constructor and assignment they inline), and a
// flavour's defaults, destructor and the flavours' count. The writer
// writes the section's tag, and the object the rest: no record's length, so
// not RecordWriter's shape.
//
// The relations are MSVC 6's std::vector<int>, whose methods
// (civ3/game/int_vector.cpp) are called as the original calls them; an erase of ints
// moves and destroys nothing, so it only sets `last`. Where the original
// makes a vector without its constructor (the object's own, the reader's
// default flavour's relations), its allocator byte is a leftover byte of the
// frame, which the copies take into the flavours' relations; nothing reads
// an allocator's byte (the class is empty), and the hand-written vectors' is
// 0. The reset's default flavour's goes through the constructor, as the
// original's does.

#include "civ3/crt/runtime.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/game/biq/flavor.h"
#include "civ3/game/int_vector.h"
#include "civ3/game/labels.h"
#include "civ3/guest/bytes.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/guest/diagnostics.h"

#include <exception>
#include <string>


namespace {

using civ3::Bytes;
using civ3::Local;
using civ3::gaddr;
using civ3::biq::Flavor;
using civ3::biq::Flavors;
using civ3::biq::FlavorVector;
using civ3::biq::IntVector;
using rc::Cpu;

constexpr uint32_t flavor_size = sizeof(Flavor::Layout);
// The bytes of a flavour's name.
constexpr uint32_t name_size = sizeof(Flavor::Layout::name);
// The labels of the seven default flavours' names, from the labels'
// 0x13d.
constexpr uint32_t first_name_label = 0x13d;
// A flavour's relation to itself and to the others, as the reset makes
// them.
constexpr int32_t own_relation = 100, other_relation = 50;
// What the affinity answers for no relation between the sets, and its
// highest, which a relation of it or more answers at once.
constexpr int32_t no_affinity = 50, full_affinity = 100;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
CIV3_LITERAL(throw_info_int, uint32_t, 0);

// The flavours from `first` to `last`, by their count.
int32_t count_of(gaddr<Flavor> first, gaddr<Flavor> last) {
	return (last.as<uint8_t>() - first.as<uint8_t>()) / static_cast<int32_t>(flavor_size);
}
// A vector of ints' size, as the original counts it.
uint32_t int_count(const IntVector& v) {
	return v.first() ? u32((v.last().get().as<uint8_t>() - v.first().get().as<uint8_t>()) >> 2) : 0;
}

// The flavours, as the original counts them (a signed division), which it
// compares unsigned.
uint32_t vector_size(const FlavorVector& v) {
	if (!v.first()) return 0;
	return u32(count_of(v.first().get(), v.last().get()));
}

// The relations made `n`, new ones copies of the int at `zero`, through
// the vector's insert where it is short, called `depth` below the frame.
void resize_relations(Cpu& c, uint32_t depth, const IntVector& v, uint32_t n, gaddr<int32_t> zero) {
	const uint32_t size = int_count(v);
	if (size < n) civ3::direct_at<civ3::int_vector::insert>(c, depth, v,
		v.last().get(), n - size, zero);
	else if (v.first() && n < size) v.last().set(v.first().get().plus(static_cast<int32_t>(n)));
}

// The readers' throw on a version not 1, of the int at `at`: the
// platform's end of the process (the game catches none,
// docs/ARCHITECTURE.md's "Exceptions"; platform::process::uncaught_throw),
// where the original calls _CxxThrowException (`thrown`).
[[noreturn]] void throw_int_at(Cpu& c, uint32_t, civ3::DiagnosticSite thrown, gaddr<uint32_t> at, uint32_t value) {
	Bytes(c, at).at<uint32_t>(0) = value;
	civ3::uncaught_throw_at(thrown, "int",
		std::to_string(static_cast<int32_t>(value)));
}

// The flavour's copy constructor and assignment, as the vector's insert and
// erase inline them: the version, the name's bytes, the count, and the
// relations, copied into a new block of as many ints (none for a negative
// count), or assigned by the vector's own assignment. The allocator, an
// empty class's byte that nothing reads, is the copied flavour's: the
// default flavour that the write, the reset and the read make in their
// frames, where the original's is a byte of the frame that nothing set and
// the rewrite's is 0.
void construct_copy(Cpu& c, Flavor t, Flavor f) {
	if (!t) return;
	t.version() = f.version().get();
	civ3::bytes_of(t.name()).copy_forward(c, civ3::bytes_of(f.name()), name_size);
	t.relation_count() = f.relation_count().get();
	t.relations().allocator() = f.relations().allocator().get();

	const int32_t n = f.relations().first()
	                      ? (f.relations().last().get().as<uint8_t>() - f.relations().first().get().as<uint8_t>()) >> 2
	                      : 0;
	gaddr<int32_t> at = civ3::direct<civ3::crt::operator_new>(c, u32(n < 0 ? 0 : n) * 4).as<int32_t>();
	t.relations().first().set(at);
	for (gaddr<int32_t> k = f.relations().first().get(); k != f.relations().last().get(); k = k.plus(1), at = at.plus(1))
		if (at) civ3::deref(c, at) = civ3::deref(c, k).get();
	t.relations().last().set(at);
	t.relations().end().set(at);
}
void assign(Cpu& c, Flavor t, Flavor f) {
	t.version() = f.version().get();
	civ3::bytes_of(t.name()).copy_forward(c, civ3::bytes_of(f.name()), name_size);
	t.relation_count() = f.relation_count().get();
	civ3::direct<civ3::int_vector::assign>(c, t.relations(), f.relations());
}
// The flavour's destructor: its relations' block freed.
void destroy(Cpu& c, Flavor at) {
	const IntVector r = at.relations();
	civ3::direct<civ3::crt::operator_delete>(c, r.first().get());
	r.first().set(nullptr);
	r.last().set(nullptr);
	r.end().set(nullptr);
}
void destroy_range(Cpu& c, gaddr<Flavor> first, gaddr<Flavor> last) {
	for (; first != last; first = first.plus(1)) destroy(c, Flavor(c, first));
}
gaddr<Flavor> construct_range(Cpu& c, gaddr<Flavor> first, gaddr<Flavor> last, gaddr<Flavor> to) {
	for (; first != last; first = first.plus(1), to = to.plus(1)) construct_copy(c, Flavor(c, to), Flavor(c, first));
	return to;
}
void construct_n(Cpu& c, gaddr<Flavor> to, uint32_t n, Flavor value) {
	for (; n; --n, to = to.plus(1)) construct_copy(c, Flavor(c, to), value);
}
void fill(Cpu& c, gaddr<Flavor> first, gaddr<Flavor> last, Flavor value) {
	for (; first != last; first = first.plus(1)) assign(c, Flavor(c, first), value);
}

// The vector made `count` flavours, as the reset and the read make it:
// copies of `value` added at its end, or those past `count` erased.
void resize_flavors(Cpu& c, uint32_t depth, const FlavorVector& v, uint32_t count, const Flavor& value) {
	const uint32_t size = vector_size(v);
	if (size < count) civ3::direct_at<civ3::biq::flavors::vector_insert>(c, depth, v, v.last().get(), count - size, value);
	else if (v.first() && size > count)
		civ3::direct_at<civ3::biq::flavors::vector_erase>(c, depth, v, v.first().get().plus(static_cast<int32_t>(count)), v.last().get());
}

// The reset's frame below its entry, and its default flavour's and its 0's
// places in it; the reader's, with its 0 for the relations' resizes and the
// int it throws.
constexpr uint32_t reset_frame = 0x13c;
constexpr uint32_t read_frame = 0x148;
// The other callers' frames, from which they call the reset or the
// destructor.
constexpr uint32_t construct_frame = 0x18, destruct_frame = 0x24, delete_frame = 4, flavor_read_frame = 0x14;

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
	// below them. Its allocator, an empty class's byte that nothing reads,
	// is 0 (the original copies an uninitialised byte of its frame, which
	// the insert copies to the new flavours).
	constexpr uint32_t depth = flavor_size + 4;

	civ3::storage_t<Flavor> value_storage{};
	const Flavor value = civ3::local_view<Flavor>(value_storage);
	civ3::storage_t<uint32_t> zero_storage{};
	Local<uint32_t> zero = civ3::local_view<uint32_t>(zero_storage);
	const auto put = [&](gaddr<const void> at, uint32_t size) { direct_at<crt::fwrite>(c, depth, at, size, 1u, file); };
	put(f.version().ptr(), 4);
	put(f.count().ptr(), 4);
	const civ3::biq::IntVector relations = value.relations();
	relations.allocator() = 0;

	relations.first().set(nullptr);
	relations.last().set(nullptr);
	relations.end().set(nullptr);
	value.version() = Flavors::current_version;
	value.name().set("");
	value.relation_count() = Flavors::default_relation_count;
	zero = 0;
	civ3::direct_at<civ3::int_vector::resize_entry>(c, depth, relations,
		static_cast<uint32_t>(Flavors::default_relation_count), zero.ptr());
	const uint32_t count = static_cast<uint32_t>(f.count().get());
	const FlavorVector v = f.flavors();
	const uint32_t size = vector_size(v);
	if (size < count)
		direct_at<vector_insert>(c, depth, v, v.last().get(), count - size, value);
	else if (v.first() && count < size)
		direct_at<vector_erase>(c, depth, v, v.first().get().plus(static_cast<int32_t>(count)), v.last().get());
	direct_at<crt::operator_delete>(c, depth, relations.first().get());
	for (int32_t i = 0; i < f.count(); ++i) {
		const Flavor flavor = f.flavors().first()[static_cast<uint32_t>(i)];
		put(flavor.version().ptr(), 4);
		put(flavor.name().ptr(), sizeof(Flavor::Layout::name));
		put(flavor.relation_count().ptr(), 4);
		for (int32_t j = 0; j < flavor.relation_count(); ++j)
			put(flavor.relations().first()[static_cast<uint32_t>(j)].ptr(), 4);
	}
}

namespace civ3::biq {

namespace flavor {

void read(Cpu& c, Flavor f, gaddr<CrtFile> file) {
	civ3::storage_t<uint32_t> result_storage{};
	// The int that the inserts copy and the reads read into.
	const uint32_t depth = flavor_read_frame;

	civ3::storage_t<int32_t> slot_storage{};
	Local<int32_t> slot = civ3::local_view<int32_t>(slot_storage);
	f.version() = Flavors::current_version;
	f.name().set("");
	f.relation_count() = Flavors::default_relation_count;
	slot = 0;
	resize_relations(c, depth, f.relations(), u32(Flavors::default_relation_count), slot.ptr());
	const auto get = [&](gaddr<void> at, uint32_t size) { direct_at<crt::fread>(c, depth, at, size, 1u, file); };
	get(f.version().ptr(), 4);
	// The original throws its argument's slot, which it has made the int.
	if (f.version() != Flavors::current_version) throw_int_at(c, depth, DiagnosticSite::flavor_version_throw, civ3::local_view<uint32_t>(result_storage).ptr(), 1);
	get(f.name().ptr(), name_size);
	get(f.relation_count().ptr(), 4);
	slot = 0;
	resize_relations(c, depth, f.relations(), u32(f.relation_count()), slot.ptr());
	// Each relation through the slot, which a short read leaves as it was:
	// the last relation read, or 0.
	for (int32_t i = 0; i < f.relation_count(); ++i) {
		get(slot.ptr(), 4);
		f.relations().first()[u32(i)] = slot.get();
	}
}

} // namespace flavor

namespace flavors {

Flavors construct(Cpu& c, Flavors f) {
	f.flavors().allocator() = 0;

	f.flavors().first().set(0);
	f.flavors().last().set(0);
	f.flavors().end().set(0);
	f.vtable() = CIV3_VTABLE(flavors_vtable);
	direct_at<reset>(c, construct_frame, f);
	return f;
}

// The reset first, which leaves as many flavours as its count, then each
// flavour's relations freed, then the vector's block.
void destruct(Cpu& c, Flavors f) {
	f.vtable() = CIV3_VTABLE(flavors_vtable);
	direct_at<reset>(c, destruct_frame, f);
	const FlavorVector v = f.flavors();
	for (gaddr<Flavor> at = v.first().get(); at != v.last().get(); at = at.plus(1)) destroy(c, Flavor(c, at));
	direct<crt::operator_delete>(c, v.first().get());
	v.first().set(0);
	v.last().set(0);
	v.end().set(0);
}

Flavors scalar_deleting_destructor(Cpu& c, Flavors f, uint32_t flags) {
	direct_at<destruct>(c, delete_frame, f);
	if (flags & 1) direct<crt::operator_delete>(c, f.ptr());
	return f;
}

// The version 1 and seven flavours, copies of a default one (version 1, no
// name, seven relations of 0); each flavour's relations made as many as
// the count, 100 to itself and 50 to each other; and, once the labels are
// loaded, the seven names from them, cut to 254 bytes.
void reset(Cpu& c, Flavors f) {
	civ3::storage_t<uint8_t> result_storage{};

	civ3::storage_t<Flavor> value_storage{};
	const Flavor value = civ3::local_view<Flavor>(value_storage);
	civ3::storage_t<uint32_t> zero_storage{};
	Local<uint32_t> zero = civ3::local_view<uint32_t>(zero_storage);
	f.version() = Flavors::current_version;
	f.count() = Flavors::default_relation_count;
	// The relations' constructor takes its allocator from the frame's byte
	// below the 0.
	direct_at<units::int_vector_construct>(c, reset_frame, value.relations(),
		civ3::local_view<uint8_t>(result_storage).ptr().as<const uint8_t>());
	direct_at<flavor::set_defaults>(c, reset_frame, value);
	resize_flavors(c, reset_frame, f.flavors(), u32(f.count()), value);
	direct_at<units::int_vector_destruct>(c, reset_frame, value.relations());
	for (int32_t i = 0; i < f.count(); ++i) {
		const Flavor flavor = f.flavors().first()[u32(i)];
		flavor.relation_count() = f.count().get();
		zero = 0;
		civ3::direct_at<int_vector::resize_entry>(c, reset_frame, flavor.relations(),
			u32(f.count()), zero.ptr());
		for (int32_t j = 0; j < f.count(); ++j)
			flavor.relations().first()[u32(j)] = i == j ? own_relation : other_relation;
	}
	const StringPool labels = the_text_buffer(c);
	if (!labels.filled()) return;
	for (uint32_t k = 0; k < u32(Flavors::default_relation_count); ++k) {
		const gaddr<const char> label = text_labels(c)[first_name_label + k].get();
		const gaddr<char> text = direct_at<engine::text_buffer_check_ptr>(c, reset_frame, labels, gaddr<const char>(label));
		const Flavor flavor = f.flavors().first()[k];
		flavor.name().set("");
		flavor.name().strncpy<name_size - 2>(Bytes(c, text).at<char[name_size - 2]>(0).get());
	}
}

// The reset, the version (which must be 1) and the count; the vector made
// as many flavours, copies of a default one (version 1, no name, seven
// relations of 0); then each flavour's relations made as many as the count
// before its read.
void read(Cpu& c, Flavors f, gaddr<CrtFile> file) {
	civ3::storage_t<uint32_t> result_storage{};
	direct_at<reset>(c, read_frame, f);

	civ3::storage_t<Flavor> value_storage{};
	const Flavor value = civ3::local_view<Flavor>(value_storage);
	civ3::storage_t<uint32_t> zero_storage{};
	Local<uint32_t> zero = civ3::local_view<uint32_t>(zero_storage);
	const auto get = [&](gaddr<int32_t> at) { direct_at<crt::fread>(c, read_frame, gaddr<void>(at), 4u, 1u, file); };
	get(f.version().ptr());
	if (f.version() != Flavors::current_version)
		throw_int_at(c, read_frame, DiagnosticSite::flavors_version_throw,
		             civ3::local_view<uint32_t>(result_storage).ptr(), 0);
	get(f.count().ptr());
	value.version() = Flavors::current_version;
	value.name().set("");
	value.relation_count() = Flavors::default_relation_count;
	value.relations().allocator() = 0;
	value.relations().first().set(0);
	value.relations().last().set(nullptr);
	value.relations().end().set(nullptr);
	zero = 0;
	civ3::direct_at<int_vector::resize_entry>(c, read_frame, value.relations(),
		u32(Flavors::default_relation_count), zero.ptr());
	resize_flavors(c, read_frame, f.flavors(), u32(f.count()), value);
	direct_at<crt::operator_delete>(c, read_frame, value.relations().first().get());
	for (int32_t i = 0; i < f.count(); ++i) {
		const Flavor flavor = f.flavors().first()[u32(i)];
		civ3::storage_t<int32_t> relations_zero_storage{};
		Local<int32_t> relations_zero = civ3::local_view<int32_t>(relations_zero_storage);
		relations_zero = 0;
		resize_relations(c, read_frame, flavor.relations(), u32(f.count()), relations_zero.ptr());
		direct_at<flavor::read>(c, read_frame, flavor, file);
	}
}

// The mean of the relations of each flavour of `ours` to each of `theirs`
// (a bit per flavour, of the flavours' count, the shift's count taken mod
// 32), 50 where there is none, and 100 at once for a relation of 100 or
// more.
int32_t affinity(Cpu&, Flavors f, uint32_t ours, uint32_t theirs) {
	int32_t sum = no_affinity, n = 0;
	for (int32_t i = 0; i < f.count(); ++i) {
		if (!(ours & (1u << (u32(i) & 31)))) continue;
		for (int32_t j = 0; j < f.count(); ++j) {
			if (!(theirs & (1u << (u32(j) & 31)))) continue;
			const int32_t r = f.flavors().first()[u32(i)].relations().first()[u32(j)];
			if (r >= full_affinity) return full_affinity;
			sum = n ? sum + r : r;
			++n;
		}
	}
	return n ? sum / n : no_affinity;
}

// insert(pos, n, value): where the room past the last is short of n, a new
// block of the size and the larger of the size and n, the flavours before
// pos, the n copies and those after it built there, the old ones destroyed
// and their block freed; else the flavours moved up by n and the copies
// assigned and built where the move leaves room.
void vector_insert(Cpu& c, FlavorVector v, gaddr<Flavor> pos, uint32_t n, Flavor value) {
	const gaddr<Flavor> last = v.last().get();
	const int32_t count = static_cast<int32_t>(n);
	if (u32(count_of(last, v.end().get())) < n) {
		const gaddr<Flavor> first = v.first().get();
		const uint32_t old = first ? u32(count_of(first, last)) : 0;
		const int32_t total = static_cast<int32_t>((first && n < old ? old : n) + old);
		const gaddr<Flavor> block = direct<crt::operator_new>(c, u32(total < 0 ? 0 : total) * flavor_size).as<Flavor>();
		gaddr<Flavor> to = construct_range(c, first, pos, block);
		construct_n(c, to, n, value);
		to = to.plus(count);
		construct_range(c, pos, v.last().get(), to);
		destroy_range(c, v.first().get(), v.last().get());
		direct<crt::operator_delete>(c, v.first().get());
		v.end().set(block.plus(total));
		const uint32_t kept = vector_size(v);
		v.first().set(block);
		v.last().set(block.plus(static_cast<int32_t>(n + kept)));
	} else if (u32(count_of(pos, last)) < n) {
		construct_range(c, pos, last, pos.plus(count));
		const gaddr<Flavor> after = v.last().get();
		construct_n(c, after, n - u32(count_of(pos, after)), value);
		fill(c, pos, v.last().get(), value);
		v.last().set(v.last().get().plus(count));
	} else if (n) {
		construct_range(c, last.plus(-count), last, last);
		for (gaddr<Flavor> from = v.last().get().plus(-count), to = v.last().get(); from != pos;) {
			from = from.plus(-1);
			to = to.plus(-1);
			assign(c, Flavor(c, to), Flavor(c, from));
		}
		fill(c, pos, pos.plus(count), value);
		v.last().set(v.last().get().plus(count));
	}
}

// erase(first, last): the flavours after the range moved down over it,
// those it leaves at the end destroyed. Returns `first`.
gaddr<Flavor> vector_erase(Cpu& c, FlavorVector v, gaddr<Flavor> first, gaddr<Flavor> last) {
	gaddr<Flavor> to = first;
	for (gaddr<Flavor> from = last; from != v.last().get(); from = from.plus(1), to = to.plus(1))
		assign(c, Flavor(c, to), Flavor(c, from));
	destroy_range(c, to, v.last().get());
	v.last().set(to);
	return first;
}

} // namespace flavors

} // namespace civ3::biq

CIV3_ADAPTER(flavors_write, civ3::biq::flavors::write);
CIV3_ADAPTER(flavor_read, civ3::biq::flavor::read);
CIV3_ADAPTER(flavors_construct, civ3::biq::flavors::construct);
CIV3_ADAPTER(flavors_destruct, civ3::biq::flavors::destruct);
CIV3_ADAPTER(flavors_scalar_deleting_destructor, civ3::biq::flavors::scalar_deleting_destructor);
CIV3_ADAPTER(flavors_reset, civ3::biq::flavors::reset);
CIV3_ADAPTER(flavors_read, civ3::biq::flavors::read);
CIV3_ADAPTER(flavors_affinity, civ3::biq::flavors::affinity);
CIV3_ADAPTER(flavor_vector_insert, civ3::biq::flavors::vector_insert);
CIV3_ADAPTER(flavor_vector_erase, civ3::biq::flavors::vector_erase);

// A flavour's defaults: version 1, no name, and its relations made the default
// count of 0s, by the vector's resize (inlined), from a 0 of the frame.
uint32_t civ3::biq::flavor::set_defaults(Cpu& c, Flavor f) {
	f.version() = Flavors::current_version;
	f.name().set("");
	f.relation_count() = Flavors::default_relation_count;
	civ3::storage_t<uint32_t> zero_storage{};
	Local<uint32_t> zero = civ3::local_view<uint32_t>(zero_storage);
	zero = 0;
	civ3::int_vector::resize(c, f.relations(), static_cast<uint32_t>(Flavors::default_relation_count), zero.ptr(), 0xc);
	return 0u;
}

// Its destructor: the relations' block given back, the vector emptied.
uint32_t civ3::biq::flavor::destruct(Cpu& c, Flavor f) {
	const civ3::biq::IntVector relations = f.relations();
	civ3::direct<civ3::crt::operator_delete>(c, relations.first().get());
	relations.first().set(nullptr);
	relations.last().set(nullptr);
	relations.end().set(nullptr);
	return 0;
}

// The flavours' vector's size.
uint32_t civ3::biq::flavors::size(Cpu&, FlavorVector v) { return vector_size(v); }

CIV3_ADAPTER(flavor_set_defaults, civ3::biq::flavor::set_defaults);
CIV3_ADAPTER(flavor_destruct, civ3::biq::flavor::destruct);
CIV3_ADAPTER(flavor_vector_size, civ3::biq::flavors::size);
