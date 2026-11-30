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
#include "civ3/engine/state.h"
#include "civ3/engine/files.h"
#include "civ3/engine/text.h"
#include "civ3/game/biq/flavor.h"
#include "civ3/game/int_vector.h"
#include "civ3/game/labels.h"
#include "civ3/guest/frame.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/guest/diagnostics.h"
#include "civ3/game/state.h"

#include <exception>
#include <string>

namespace {
using civ3::Local;
using civ3::gaddr;
using civ3::biq::Flavor;
using civ3::biq::Flavors;
using civ3::biq::FlavorVector;
using civ3::biq::IntVector;
constexpr uint32_t flavor_size = sizeof(Flavor);
// The bytes of a flavour's name.
constexpr uint32_t name_size = sizeof(Flavor::name);
// The labels of the seven default flavours' names, from the labels'
// 0x13d.
constexpr uint32_t first_name_label = 0x13d;
// A flavour's relation to itself and to the others, as the reset makes
// them.
constexpr int32_t own_relation = 100, other_relation = 50;
// What the affinity answers for no relation between the sets, and its
// highest, which a relation of it or more answers at once.
constexpr int32_t no_affinity = 50, full_affinity = 100;

CIV3_LITERAL(throw_info_int, uint32_t, 0);

// The flavours from `first` to `last`, by their count.
int32_t count_of(Flavor* first, Flavor* last) {
	return static_cast<int32_t>(reinterpret_cast<const uint8_t*>(last) - reinterpret_cast<const uint8_t*>(first)) /
	       static_cast<int32_t>(flavor_size);
}
// A vector of ints' size, as the original counts it.
uint32_t int_count(IntVector* v) {
	return v->first ? static_cast<uint32_t>((v->last.as<uint8_t>() - v->first.as<uint8_t>()) >> 2) : 0;
}

// The flavours, as the original counts them (a signed division), which it
// compares unsigned.
uint32_t vector_size(FlavorVector* v) {
	if (!v->first) return 0;
	return static_cast<uint32_t>(count_of(v->first, v->last));
}

// The relations made `n`, new ones copies of the int at `zero`, through
// the vector's insert where it is short, called `depth` below the frame.
void resize_relations(IntVector* v, uint32_t n, gaddr<int32_t> zero) {
	const uint32_t size = int_count(v);
	if (size < n) civ3::int_vector::insert(v, v->last, n - size, zero);
	else if (v->first && n < size) v->last = v->first.plus(static_cast<int32_t>(n));
}

// The readers' throw on a version not 1, of the int at `at`: the game never
// catches C++ exceptions, so terminate via platform::process::uncaught_throw
// where the original calls _CxxThrowException (`thrown`).
[[noreturn]] void throw_int_at(uint32_t, civ3::DiagnosticSite thrown, gaddr<uint32_t> at, uint32_t value) {
	civ3::deref(at) = value;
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
void construct_copy(Flavor* t, Flavor* f) {
	if (!t) return;
	t->version = f->version;
	t->name = f->name;
	t->relation_count = f->relation_count;
	t->relations.allocator = f->relations.allocator;

	const int32_t n = f->relations.first
	                      ? (f->relations.last.as<uint8_t>() - f->relations.first.as<uint8_t>()) >> 2
	                      : 0;
	gaddr<int32_t> at = civ3::crt::operator_new(static_cast<uint32_t>(n < 0 ? 0 : n) * 4).as<int32_t>();
	t->relations.first = at;
	for (gaddr<int32_t> k = f->relations.first; k != f->relations.last; k = k.plus(1), at = at.plus(1))
		if (at) civ3::deref(at) = civ3::deref(k).get();
	t->relations.last = at;
	t->relations.end = at;
}
void assign(Flavor* t, Flavor* f) {
	t->version = f->version;
	t->name = f->name;
	t->relation_count = f->relation_count;
	civ3::int_vector::assign(&t->relations, &f->relations);
}
// The flavour's destructor: its relations' block freed.
void destroy(Flavor* at) {
	IntVector* r = &at->relations;
	civ3::crt::operator_delete(r->first);
	r->first = nullptr;
	r->last = nullptr;
	r->end = nullptr;
}
void destroy_range(Flavor* first, Flavor* last) {
	for (; first != last; ++first) destroy(first);
}
Flavor* construct_range(Flavor* first, Flavor* last, Flavor* to) {
	for (; first != last; ++first, ++to) construct_copy(to, first);
	return to;
}
void construct_n(Flavor* to, uint32_t n, Flavor* value) {
	for (; n; --n, ++to) construct_copy(to, value);
}
void fill(Flavor* first, Flavor* last, Flavor* value) {
	for (; first != last; ++first) assign(first, value);
}

// The vector made `count` flavours, as the reset and the read make it:
// copies of `value` added at its end, or those past `count` erased.
void resize_flavors(FlavorVector* v, uint32_t count, Flavor* value) {
	const uint32_t size = vector_size(v);
	if (size < count) civ3::biq::flavors::vector_insert(v, v->last, count - size, value);
	else if (v->first && size > count)
		civ3::biq::flavors::vector_erase(v, v->first + count, v->last);
}

// The reset's frame below its entry, and its default flavour's and its 0's
// places in it; the reader's, with its 0 for the relations' resizes and the
// int it throws.
constexpr uint32_t read_frame = 0x148;
// The other callers' frames, from which they call the reset or the
// destructor.
constexpr uint32_t flavor_read_frame = 0x14;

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
void civ3::biq::flavors::write(Flavors* f, gaddr<CrtFile> file) {
	// The default flavour and the 0 its relations' resize takes, whose
	// addresses go to the vectors' methods, are in the frame, and the calls
	// below them. Its allocator, an empty class's byte that nothing reads,
	// is 0 (the original copies an uninitialised byte of its frame, which
	// the insert copies to the new flavours).

	Flavor value_storage{};
	Flavor* value = &value_storage;
	civ3::storage_t<uint32_t> zero_storage{};
	Local<uint32_t> zero = civ3::local_view<uint32_t>(zero_storage);
	const auto put = [&](gaddr<const void> at, uint32_t size) { crt::fwrite(at, size, 1u, file); };
	put(&f->version, 4);
	put(&f->count, 4);
	civ3::biq::IntVector* relations = &value->relations;
	relations->allocator = 0;

	relations->first = nullptr;
	relations->last = nullptr;
	relations->end = nullptr;
	value->version = Flavors::current_version;
	value->name.assign_padded("");
	value->relation_count = Flavors::default_relation_count;
	zero = 0;
	civ3::int_vector::resize_entry(relations, static_cast<uint32_t>(Flavors::default_relation_count), zero.ptr());
	const uint32_t count = static_cast<uint32_t>(f->count);
	FlavorVector* v = &f->flavors;
	const uint32_t size = vector_size(v);
	if (size < count)
		vector_insert(v, v->last, count - size, value);
	else if (v->first && count < size)
		vector_erase(v, v->first + count, v->last);
	crt::operator_delete(relations->first);
	for (int32_t i = 0; i < f->count; ++i) {
		Flavor* flavor = &f->flavors.first[i];
		put(&flavor->version, 4);
		put(flavor->name.ptr(), sizeof(Flavor::name));
		put(&flavor->relation_count, 4);
		for (int32_t j = 0; j < flavor->relation_count; ++j)
			put(&flavor->relations.first[j], 4);
	}
}

namespace civ3::biq {

namespace flavor {

void read(Flavor* f, gaddr<CrtFile> file) {
	civ3::storage_t<uint32_t> result_storage{};
	// The int that the inserts copy and the reads read into.
	const uint32_t depth = flavor_read_frame;

	civ3::storage_t<int32_t> slot_storage{};
	Local<int32_t> slot = civ3::local_view<int32_t>(slot_storage);
	f->version = Flavors::current_version;
	f->name.assign_padded("");
	f->relation_count = Flavors::default_relation_count;
	slot = 0;
	resize_relations(&f->relations, static_cast<uint32_t>(Flavors::default_relation_count), slot.ptr());
	const auto get = [&](gaddr<void> at, uint32_t size) { crt::fread(at, size, 1u, file); };
	get(&f->version, 4);
	// The original throws its argument's slot, which it has made the int.
	if (f->version != Flavors::current_version) throw_int_at(depth, DiagnosticSite::flavor_version_throw, civ3::local_view<uint32_t>(result_storage).ptr(), 1);
	get(f->name.ptr(), name_size);
	get(&f->relation_count, 4);
	slot = 0;
	resize_relations(&f->relations, static_cast<uint32_t>(f->relation_count), slot.ptr());
	// Each relation through the slot, which a short read leaves as it was:
	// the last relation read, or 0.
	for (int32_t i = 0; i < f->relation_count; ++i) {
		get(slot.ptr(), 4);
		f->relations.first[i] = slot.get();
	}
}

} // namespace flavor

namespace flavors {

Flavors* construct(Flavors* f) {
	f->flavors.allocator = 0;

	f->flavors.first = 0;
	f->flavors.last = 0;
	f->flavors.end = 0;
	f->vtable = CIV3_VTABLE(flavors_vtable);
	reset(f);
	return f;
}

// The reset first, which leaves as many flavours as its count, then each
// flavour's relations freed, then the vector's block.
void destruct(Flavors* f) {
	f->vtable = CIV3_VTABLE(flavors_vtable);
	reset(f);
	FlavorVector* v = &f->flavors;
	for (Flavor* at = v->first; at != v->last; ++at) destroy(at);
	crt::operator_delete(v->first);
	v->first = 0;
	v->last = 0;
	v->end = 0;
}

Flavors* scalar_deleting_destructor(Flavors* f, uint32_t flags) {
	destruct(f);
	if (flags & 1) crt::operator_delete(f);
	return f;
}

// The version 1 and seven flavours, copies of a default one (version 1, no
// name, seven relations of 0); each flavour's relations made as many as
// the count, 100 to itself and 50 to each other; and, once the labels are
// loaded, the seven names from them, cut to 254 bytes.
void reset(Flavors* f) {
	civ3::storage_t<uint8_t> result_storage{};

	Flavor value_storage{};
	Flavor* value = &value_storage;
	civ3::storage_t<uint32_t> zero_storage{};
	Local<uint32_t> zero = civ3::local_view<uint32_t>(zero_storage);
	f->version = Flavors::current_version;
	f->count = Flavors::default_relation_count;
	// The relations' constructor takes its allocator from the frame's byte
	// below the 0.
	units::int_vector_construct(&value->relations, civ3::local_view<uint8_t>(result_storage).ptr().as<const uint8_t>());
	flavor::set_defaults(value);
	resize_flavors(&f->flavors, static_cast<uint32_t>(f->count), value);
	units::int_vector_destruct(&value->relations);
	for (int32_t i = 0; i < f->count; ++i) {
		Flavor* flavor = &f->flavors.first[i];
		flavor->relation_count = f->count;
		zero = 0;
		int_vector::resize_entry(&flavor->relations, static_cast<uint32_t>(f->count), zero.ptr());
		for (int32_t j = 0; j < f->count; ++j)
			flavor->relations.first[j] = i == j ? own_relation : other_relation;
	}
	StringPool* labels = &the_text_buffer();
	if (!labels->filled) return;
	for (uint32_t k = 0; k < static_cast<uint32_t>(Flavors::default_relation_count); ++k) {
		const gaddr<const char> label = text_labels()[static_cast<int32_t>(first_name_label + k)];
		const gaddr<char> text = engine::text_buffer_check_ptr(labels, gaddr<const char>(label));
		Flavor* flavor = &f->flavors.first[k];
		flavor->name.assign_padded("");
		flavor->name.assign_n(civ3::chars(text), name_size - 2);
	}
}

// The reset, the version (which must be 1) and the count; the vector made
// as many flavours, copies of a default one (version 1, no name, seven
// relations of 0); then each flavour's relations made as many as the count
// before its read.
void read(Flavors* f, gaddr<CrtFile> file) {
	civ3::storage_t<uint32_t> result_storage{};
	reset(f);

	Flavor value_storage{};
	Flavor* value = &value_storage;
	civ3::storage_t<uint32_t> zero_storage{};
	Local<uint32_t> zero = civ3::local_view<uint32_t>(zero_storage);
	const auto get = [&](gaddr<int32_t> at) { crt::fread(gaddr<void>(at), 4u, 1u, file); };
	get(&f->version);
	if (f->version != Flavors::current_version)
		throw_int_at(read_frame, DiagnosticSite::flavors_version_throw, civ3::local_view<uint32_t>(result_storage).ptr(), 0);
	get(&f->count);
	value->version = Flavors::current_version;
	value->name.assign_padded("");
	value->relation_count = Flavors::default_relation_count;
	value->relations.allocator = 0;
	value->relations.first = 0;
	value->relations.last = nullptr;
	value->relations.end = nullptr;
	zero = 0;
	int_vector::resize_entry(&value->relations, static_cast<uint32_t>(Flavors::default_relation_count), zero.ptr());
	resize_flavors(&f->flavors, static_cast<uint32_t>(f->count), value);
	crt::operator_delete(value->relations.first);
	for (int32_t i = 0; i < f->count; ++i) {
		Flavor* flavor = &f->flavors.first[i];
		civ3::storage_t<int32_t> relations_zero_storage{};
		Local<int32_t> relations_zero = civ3::local_view<int32_t>(relations_zero_storage);
		relations_zero = 0;
		resize_relations(&flavor->relations, static_cast<uint32_t>(f->count), relations_zero.ptr());
		flavor::read(flavor, file);
	}
}

// The mean of the relations of each flavour of `ours` to each of `theirs`
// (a bit per flavour, of the flavours' count, the shift's count taken mod
// 32), 50 where there is none, and 100 at once for a relation of 100 or
// more.
int32_t affinity(Flavors* f, uint32_t ours, uint32_t theirs) {
	int32_t sum = no_affinity, n = 0;
	for (int32_t i = 0; i < f->count; ++i) {
		if (!(ours & (1u << (static_cast<uint32_t>(i) & 31)))) continue;
		for (int32_t j = 0; j < f->count; ++j) {
			if (!(theirs & (1u << (static_cast<uint32_t>(j) & 31)))) continue;
			const int32_t r = f->flavors.first[i].relations.first[j];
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
void vector_insert(FlavorVector* v, Flavor* pos, uint32_t n, Flavor* value) {
	Flavor* last = v->last;
	const int32_t count = static_cast<int32_t>(n);
	if (static_cast<uint32_t>(count_of(last, v->end)) < n) {
		Flavor* first = v->first;
		const uint32_t old = first ? static_cast<uint32_t>(count_of(first, last)) : 0;
		const int32_t total = static_cast<int32_t>((first && n < old ? old : n) + old);
		Flavor* block = static_cast<Flavor*>(crt::operator_new(static_cast<uint32_t>(total < 0 ? 0 : total) * flavor_size));
		Flavor* to = construct_range(first, pos, block);
		construct_n(to, n, value);
		to += count;
		construct_range(pos, v->last, to);
		destroy_range(v->first, v->last);
		crt::operator_delete(v->first);
		v->end = block + total;
		const uint32_t kept = vector_size(v);
		v->first = block;
		v->last = block + static_cast<int32_t>(n + kept);
	} else if (static_cast<uint32_t>(count_of(pos, last)) < n) {
		construct_range(pos, last, pos + count);
		Flavor* after = v->last;
		construct_n(after, n - static_cast<uint32_t>(count_of(pos, after)), value);
		fill(pos, v->last, value);
		v->last += count;
	} else if (n) {
		construct_range(last - count, last, last);
		for (Flavor *from = v->last - count, *to = v->last; from != pos;) {
			--from;
			--to;
			assign(to, from);
		}
		fill(pos, pos + count, value);
		v->last += count;
	}
}

// erase(first, last): the flavours after the range moved down over it,
// those it leaves at the end destroyed. Returns `first`.
Flavor* vector_erase(FlavorVector* v, Flavor* first, Flavor* last) {
	Flavor* to = first;
	for (Flavor* from = last; from != v->last; ++from, ++to)
		assign(to, from);
	destroy_range(to, v->last);
	v->last = to;
	return first;
}

} // namespace flavors

} // namespace civ3::biq

// A flavour's defaults: version 1, no name, and its relations made the default
// count of 0s, by the vector's resize (inlined), from a 0 of the frame.
uint32_t civ3::biq::flavor::set_defaults(Flavor* f) {
	f->version = Flavors::current_version;
	f->name.assign_padded("");
	f->relation_count = Flavors::default_relation_count;
	civ3::storage_t<uint32_t> zero_storage{};
	Local<uint32_t> zero = civ3::local_view<uint32_t>(zero_storage);
	zero = 0;
	civ3::int_vector::resize(&f->relations, static_cast<uint32_t>(Flavors::default_relation_count), zero.ptr());
	return 0u;
}

// Its destructor: the relations' block given back, the vector emptied.
uint32_t civ3::biq::flavor::destruct(Flavor* f) {
	civ3::biq::IntVector* relations = &f->relations;
	civ3::crt::operator_delete(relations->first);
	relations->first = nullptr;
	relations->last = nullptr;
	relations->end = nullptr;
	return 0;
}

// The flavours' vector's size.
uint32_t civ3::biq::flavors::size(FlavorVector* v) { return vector_size(v); }

