// The unit types' records (docs/re/bic.md, "PRTO, TERR and GOOD"): their
// constructor, reset and destructor, the scenario's resize of their array,
// the reader of a record and of its lists, the record's write, and the PRTO
// section's reader, which sets up what files of older versions lack. The code is the same in
// both releases but for where the list's reader keeps its numbers.
//
// The lists are MSVC 6's std::vector<int>, whose methods stay recompiled
// and are called as the original calls them.

#include "records.h"
#include "version.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/section_readers.h"
#include "civ3/game/biq/writer.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(int_list_read);
CIV3_HAND_WRITTEN(int_list_reset);
CIV3_HAND_WRITTEN(unit_type_read);
CIV3_HAND_WRITTEN(unit_type_reset);
CIV3_HAND_WRITTEN(unit_type_upgrade_actions);
CIV3_HAND_WRITTEN(unit_types_resize);
CIV3_RECOMPILED(int_vector_insert);
CIV3_RECOMPILED(int_vector_destroy);
CIV3_RECOMPILED(int_copy);
CIV3_RECOMPILED(int_vector_resize);
CIV3_RECOMPILED(int_vector_erase);
CIV3_RECOMPILED(int_vector_size);

namespace {

using civ3::biq::clamped;
using civ3::biq::IntList;
using civ3::biq::IntVector;
using civ3::biq::UnitType;
using rc::Cpu;

constexpr uint32_t record_size = sizeof(UnitType::Layout);

// The worker actions whose units have a worker strength when the file
// gives none: those of terraforming.
constexpr uint32_t terraforming_actions = 0x1e7fd;

// The vector's ints, as the original counts them (`sar`), which it compares
// unsigned.
uint32_t vector_size(const IntVector& v) {
	if (!v.first()) return 0;
	return static_cast<uint32_t>(static_cast<int32_t>(v.last().get() - v.first().get()) >> 2);
}

// A unit type's `actions`, the words the version fix-ups set bits in.
using ActionWords = civ3::Array<civ3::Field<uint32_t>, 5>;

} // namespace

// The list's reset: its own field 1, no ints. Returns what the original
// leaves in eax: the vector's old end if it had ints, else 0.
CIV3_THISCALL(int_list_reset, 0) {
	const IntList list(c, c.ecx);
	list.unknown_0() = 1;
	list.count() = 0;
	const IntVector v = list.items();
	if (!v.first() || !vector_size(v)) return 0;
	const uint32_t old_last = v.last().get();
	v.last().set(v.first().get());
	return old_last;
}

// read(stream, record): the list's own field, then the count and that many
// ints, while the record's length holds them; the vector grows or shrinks
// to the count first, new ints 0, and keeps those it does not read. A
// record with less than a dword left resets the list. Returns what the
// original leaves in eax.
CIV3_THISCALL(int_list_read, 2) {
	const IntList list(c, c.ecx);
	const uint32_t stream = A(0), record = A(1);
	const IntVector v = list.items();
	// The record's argument slot, which the original keeps the 0 in whose
	// address the insert takes for new ints, and reads each int into.
	const uint32_t slot = c.esp + 8;
	civ3::biq::RecordReader in(c, stream, record);
	if (in.left() < 4) {
		list.unknown_0() = 1;
		list.count() = 0;
		const uint32_t first = v.first().get();
		if (!first) return 0;
		const uint32_t n = vector_size(v);
		if (!n) return first;
		const uint32_t start = civ3::call(c, civ3_int_copy, {v.last().get(), v.last().get(), first});
		const uint32_t last = v.last().get();
		civ3::call_method(c, civ3_int_vector_destroy, v.addr, {start, last});
		v.last().set(start);
		// The destroy of ints does nothing, and leaves eax the end that the
		// original loads for it.
		return last;
	}
	in.field(list.unknown_0().addr, 4);
	if (in.left() < 4) return in.left();
	in.field(list.count().addr, 4);
	rc::wr32(c.mem, slot, 0);
	const uint32_t count = list.count();
	if (vector_size(v) < count) {
		civ3::call_method(c, civ3_int_vector_insert, v.addr, {v.last().get(), count - vector_size(v), slot});
	} else if (v.first() && count < vector_size(v)) {
		const uint32_t end = v.first().get() + count * 4;
		civ3::call_method(c, civ3_int_vector_destroy, v.addr, {end, v.last().get()});
		v.last().set(end);
	}
	// Where the file ends before the record, fread reads short and the int
	// keeps what the slot held: the last int read, or for the first an
	// uninitialised local that each build placed in another dead slot,
	// Steam's in the stream's. The game faults on such a scenario before it
	// uses the list (docs/re/bic.md).
	for (int32_t i = 0; i < list.count(); ++i)
		if (in.field(slot, 4)) v.first()[static_cast<uint32_t>(i)] = static_cast<int32_t>(rc::rd32(c.mem, slot));
	return list.count();
}

// The reset: the default name and an empty entry, a movement of 1, no tech,
// upgrade or resources, every standard order, support required, the
// current cost format, a worker strength of 1, the first two lists empty
// and the rest 0. The third list and the old actions it leaves alone.
// Returns what its last call leaves in eax.
CIV3_THISCALL(unit_type_reset, 0) {
	const UnitType t(c, c.ecx);
	t.unread() = 0;
	t.zone_of_control() = 0;
	t.name() = civ3::ptr(c, civ3::globals::str_new_proto);
	t.civilopedia_entry() = civ3::ptr(c, civ3::globals::ansi_empty);
	t.bombard_strength() = clamped(c, 0, 0, 1000);
	t.bombard_range() = clamped(c, 0, 0, 362);
	t.capacity() = clamped(c, 0, 0, 100);
	t.shield_cost() = clamped(c, 0, 0, 1000);
	t.defence() = clamped(c, 0, 0, 1000);
	t.icon() = 0;
	t.attack() = clamped(c, 0, 0, 1000);
	t.operational_range() = clamped(c, 0, 0, 362);
	t.population_cost() = clamped(c, 0, 0, 255);
	t.rate_of_fire() = clamped(c, 0, 0, 10);
	t.movement() = clamped(c, 1, 1, 100);
	t.required_tech() = -1;
	t.upgrade_to() = -1;
	for (uint32_t k = 0; k < 3; ++k) t.required_resources()[k] = -1;
	t.abilities() = 0;
	t.more_abilities() = 0;
	t.ai_strategies() = 0;
	t.available_to() = 0;
	for (uint32_t k = 0; k < 5; ++k) t.actions()[k] = 0;
	t.actions()[UnitType::orders] |= UnitType::action_bits;
	t.unit_class() = UnitType::land;
	t.base_type() = -1;
	t.hit_point_bonus() = 0;
	t.bombard_effects() = 0;
	t.requires_support() = 1;
	for (uint32_t k = 0; k < 14; ++k) t.ignore_movement_cost()[k] = 0;
	t.unknown_d8() = 0;
	t.unit_telepads().unknown_0() = 1;
	t.unit_telepads().count() = 0;
	// The 0 the vector's resize takes by reference, in the slot that
	// `push ecx` reserved; the call is below it.
	const uint32_t zero = c.esp - 4;
	rc::wr32(c.mem, zero, 0);
	civ3::method_at(c, 4, civ3_int_vector_resize, t.unit_telepads().items().addr, {0, zero});
	t.enslave_results_in() = -1;
	const IntVector targets = t.stealth_targets().items();
	t.stealth_targets().unknown_0() = 1;
	t.stealth_targets().count() = 0;
	civ3::call_method(c, civ3_int_vector_size, targets.addr);
	uint32_t result = civ3::call_method(c, civ3_int_vector_size, targets.addr);
	if (result)
		result = civ3::call_method(c, civ3_int_vector_erase, targets.addr,
		                           {targets.first().get(), targets.last().get()});
	t.creates_craters() = 0;
	t.cost_format() = UnitType::current_cost_format;
	t.worker_strength() = 1.0f;
	t.air_defence() = 0;
	return result;
}

// The constructor: the lists made empty, with the allocator byte that the
// original copies from an uninitialised byte of its frame, then the reset.
CIV3_THISCALL(unit_type_construct, 0) {
	const UnitType t(c, c.ecx);
	const uint8_t allocator = rc::rd8(c.mem, c.esp - 0x15);
	const IntList lists[3] = {t.unit_telepads(), t.stealth_targets(), t.building_telepads()};
	for (const IntList& list : lists) {
		const IntVector v = list.items();
		v.allocator() = allocator;
		v.first().set(0);
		v.last().set(0);
		v.end().set(0);
		civ3::call_method(c, civ3_int_list_reset, list.addr);
	}
	civ3::call_method(c, civ3_unit_type_reset, t.addr);
	return t.addr;
}

// The destructor: the lists' blocks freed, last first.
CIV3_THISCALL(unit_type_destruct, 0) {
	const UnitType t(c, c.ecx);
	const IntVector vectors[3] = {t.building_telepads().items(), t.stealth_targets().items(),
	                              t.unit_telepads().items()};
	uint32_t result = 0;
	for (uint32_t k = 0; k < 3; ++k) {
		civ3::direct<civ3::crt::operator_delete>(c, vectors[k].first().get());
		result = c.eax;
		vectors[k].first().set(0);
		vectors[k].last().set(0);
		vectors[k].end().set(0);
	}
	return result;
}

namespace civ3::biq::unit_type {

// The original leaves the record's address in the rest of eax, which its
// callers only merge with what they replace.
bool has_ability(rc::Cpu&, UnitType t, int32_t ability) {
	const uint32_t bits = ability < 32 ? t.abilities() : t.more_abilities();
	return bits & 1u << ((ability < 32 ? ability : ability - 32) & 31);
}

} // namespace civ3::biq::unit_type

CIV3_ADAPTER(unit_type_has_ability, civ3::biq::unit_type::has_ability);

// The translation of a file's actions before 10.0: the old orders' and
// air missions' bits become the actions' five words, and the old fields 0.
CIV3_THISCALL(unit_type_upgrade_actions, 0) {
	const UnitType t(c, c.ecx);
	for (uint32_t k = 0; k < 5; ++k) t.actions()[k] = 0;
	const uint32_t orders = t.old_orders(), missions = t.old_air_missions();
	t.actions()[UnitType::orders] |= orders & 0x1f;
	t.actions()[UnitType::special_actions] |= orders >> 5 & 0x1ff;
	t.actions()[UnitType::worker_actions] |= orders >> 14 & 0x1fff;
	t.actions()[UnitType::air_missions] |= missions & 0x1f;
	t.actions()[UnitType::actions_mix] |= missions >> 5 & 0x3fff;
	t.old_air_missions() = 0;
	t.old_orders() = 0;
	return 0;
}

// read(stream, version): the record from its length on (docs/re/bic.md),
// with the defaults of the fields a short record lacks; the cost of an older
// cost format in tens. The version is not used. Returns fseek's result.
CIV3_THISCALL(unit_type_read, 2) {
	const UnitType t(c, c.ecx);
	civ3::biq::RecordReader in(c, A(0), t.unread().addr);
	in.read_length();
	in.field(t.zone_of_control().addr, 4);
	if (in.field(t.name().addr, sizeof(UnitType::Layout::name)))
		in.field(t.civilopedia_entry().addr, sizeof(UnitType::Layout::civilopedia_entry));
	in.group({{t.bombard_strength().addr, 4},
	        {t.bombard_range().addr, 4},
	        {t.capacity().addr, 4},
	        {t.shield_cost().addr, 4},
	        {t.defence().addr, 4},
	        {t.icon().addr, 4},
	        {t.attack().addr, 4},
	        {t.operational_range().addr, 4},
	        {t.population_cost().addr, 4},
	        {t.rate_of_fire().addr, 4},
	        {t.movement().addr, 4},
	        {t.required_tech().addr, 4},
	        {t.upgrade_to().addr, 4}});
	in.field(t.required_resources().addr, 0xc);
	in.group({{t.abilities().addr, 4},
	        {t.ai_strategies().addr, 4},
	        {t.available_to().addr, 4},
	        {t.old_orders().addr, 4},
	        {t.old_air_missions().addr, 4},
	        {t.unit_class().addr, 4},
	        {t.base_type().addr, 4},
	        {t.hit_point_bonus().addr, 4}});
	in.field(t.actions().addr, 0x14);
	in.field(t.bombard_effects().addr, 4);
	in.field(t.ignore_movement_cost().addr, 0xe);
	in.field(t.requires_support().addr, 4);
	if (!in.field(t.cost_format().addr, 4)) t.cost_format() = 0;
	if (!in.field(t.unknown_d8().addr, 4)) t.unknown_d8() = 0;
	civ3::call_method(c, civ3_int_list_read, t.unit_telepads().addr, {in.file(), t.addr});
	if (!in.field(t.enslave_results_in().addr, 4)) t.enslave_results_in() = -1;
	civ3::call_method(c, civ3_int_list_read, t.stealth_targets().addr, {in.file(), t.addr});
	civ3::call_method(c, civ3_int_list_read, t.building_telepads().addr, {in.file(), t.addr});
	if (!in.field(t.creates_craters().addr, 1)) t.creates_craters() = 0;
	if (!in.field(t.worker_strength().addr, 4)) {
		const bool worker = t.ai_strategies() >> UnitType::terraform & 1 ||
		                    t.actions()[UnitType::worker_actions] & terraforming_actions;
		t.worker_strength() = worker ? 1.0f : 0.0f;
	}
	if (!in.field(t.more_abilities().addr, 4)) t.more_abilities() = 0;
	if (!in.field(t.air_defence().addr, 4)) t.air_defence() = 0;
	if (t.cost_format() < UnitType::current_cost_format) t.shield_cost() *= 10;
	t.cost_format() = UnitType::current_cost_format;
	return in.finish();
}

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order; of each list its own field, its count and then
// `count` ints from the vector's first, whatever its size, each copied to a
// local and written from there, but only while the length so far is at
// least 4, as if it were the reader's test of what is left. Returns fseek's
// result.
int32_t civ3::biq::unit_type::write(rc::Cpu& c, UnitType t, gaddr<CrtFile> file) {
	// The local, below the length in the file's slot; the calls are below it.
	const uint32_t item = c.esp - 4;
	RecordWriter w(c, file, c.esp + 4, 4);
	const auto list = [&](const IntList& l) {
		w.fields(l.unknown_0(), l.count());
		for (int32_t i = 0; i < l.count(); ++i) {
			if (w.written() < 4) continue;
			rc::wr32(c.mem, item, static_cast<uint32_t>(l.items().first()[static_cast<uint32_t>(i)].get()));
			w.field(item, 4);
		}
	};
	w.fields(t.zone_of_control(), t.name(), t.civilopedia_entry(), t.bombard_strength(), t.bombard_range(),
	         t.capacity(), t.shield_cost(), t.defence(), t.icon(), t.attack(), t.operational_range(),
	         t.population_cost(), t.rate_of_fire(), t.movement(), t.required_tech(), t.upgrade_to(),
	         t.required_resources(), t.abilities(), t.ai_strategies(), t.available_to(), t.old_orders(),
	         t.old_air_missions(), t.unit_class(), t.base_type(), t.hit_point_bonus(), t.actions(),
	         t.bombard_effects(), t.ignore_movement_cost(), t.requires_support(), t.cost_format(), t.unknown_d8());
	list(t.unit_telepads());
	w.fields(t.enslave_results_in());
	list(t.stealth_targets());
	list(t.building_telepads());
	w.fields(t.creates_craters(), t.worker_strength(), t.more_abilities(), t.air_defence());
	return w.finish();
}

CIV3_ADAPTER(unit_type_write, civ3::biq::unit_type::write);

// resize(count), the scenario's (records.h).
CIV3_THISCALL(unit_types_resize, 1) {
	const civ3::Scenario s(c, c.ecx);
	return civ3::biq::resize_array(c, s.unit_types().addr, s.unit_type_count().addr,
	                               static_cast<int32_t>(A(0)), record_size, civ3::entries::unit_type_construct,
	                               civ3::entries::unit_type_destruct);
}

// The PRTO section's reader: its tag again and count, the array made for
// them and each record read, counting the types of their own; then what
// files of older versions lack, version by version, as the original's notes
// say.
void civ3::biq::read_unit_types(Cpu& c, Scenario s, gaddr<CrtFile> stream) {
	// The tag and the count, which fread fills, are in the frame, and the
	// calls below them.
	constexpr uint32_t depth = 0x10;
	const uint32_t tag = c.esp - 0xc, count = c.esp - depth;
	direct_at<crt::fread>(c, depth, tag, 4u, 1u, stream);
	direct_at<crt::fread>(c, depth, count, 4u, 1u, stream);
	method_at(c, depth, civ3_unit_types_resize, s.addr, {rc::rd32(c.mem, count)});
	// The version, as a float in the stream's argument slot.
	Version version(c, s);
	version.store(c.esp + 4);
	s.base_unit_type_count() = 0;
	for (int32_t i = 0; i < s.unit_type_count(); ++i) {
		const UnitType t = s.unit_types()[static_cast<uint32_t>(i)];
		method_at(c, depth, civ3_unit_type_read, t.addr, {stream.addr, version.bits()});
		if (s.unit_types()[static_cast<uint32_t>(i)].base_type() == -1) ++s.base_unit_type_count();
	}
	uint32_t eax = 0;
	const auto each = [&](auto&& fn) {
		for (int32_t i = 0; i < s.unit_type_count(); ++i) fn(s.unit_types()[static_cast<uint32_t>(i)]);
	};
	const auto note = [&](uint32_t text) {
		import_at(c, depth, imports::OutputDebugStringA, {text});
	};
	if (version.below(eax, 10.0f)) {
		note(globals::str_prto_translating);
		each([&](const UnitType& t) { method_at(c, depth, civ3_unit_type_upgrade_actions, t.addr); });
	}
	if (version.below(eax, 2.11f)) {
		note(globals::str_prto_v2_11);
		each([&](const UnitType& t) {
			const ActionWords a = t.actions();
			const uint32_t special = a[UnitType::special_actions], worker = a[UnitType::worker_actions],
						   air = a[UnitType::air_missions];
			const auto add = [&](bool on, uint32_t bit) {
				if (on) a[UnitType::actions_mix] |= bit;
			};
			add(special >> 4 & 1, 0x2);
			add(worker & 5, 0x4);
			add(worker >> 2 & 1, 0x8);
			add(worker >> 3 & 1, 0x10);
			add(worker >> 2 & 1, 0x20);
			add(worker >> 6 & 1, 0x40);
			add(worker >> 7 & 1, 0x80);
			add(worker >> 8 & 1, 0x100);
			add(worker >> 10 & 1, 0x200);
			add(worker >> 11 & 1, 0x400);
			add(worker >> 11 & 1, 0x800);
			add(air & 1, 0x1000);
			add(air >> 4 & 1, 0x2000);
		});
	}
	const auto immobile = [&](const UnitType& t) {
		return direct_at<unit_type::has_ability>(c, depth, t, int32_t{UnitType::immobile});
	};
	if (version.below(eax, 11.0f)) {
		note(globals::str_prto_v11_00);
		each([&](const UnitType& t) {
			const ActionWords a = t.actions();
			if (a[UnitType::orders] >> 2 & 1) a[UnitType::orders] |= 0x40;
			if (t.ai_strategies() >> 3 & 1) a[UnitType::orders] |= 0x20;
			if (!immobile(t) && t.attack() > 0 && t.unit_class() == UnitType::land)
				a[UnitType::special_actions] |= 0x200;
			for (const uint32_t bit : {0x2000u, 0x4000u, 0x8000u})
				if (t.ai_strategies() >> UnitType::terraform & 1) a[UnitType::worker_actions] |= bit;
			if (a[UnitType::orders] >> 6 & 1) a[UnitType::actions_mix] |= 0x1;
			if (a[UnitType::worker_actions] >> 11 & 1) a[UnitType::actions_mix] |= 0x4000;
			if (a[UnitType::orders] >> 4 & 1 || a[UnitType::air_missions] >> 3 & 1)
				a[UnitType::actions_mix] |= 0x8000;
		});
	}
	if (version.below(eax, 11.01f)) {
		note(globals::str_prto_v11_01);
		each([&](const UnitType& t) {
			if (!immobile(t)) t.actions()[UnitType::orders] |= 0x20;
		});
	}
	if (version.below(eax, 11.03f)) {
		note(globals::str_prto_v11_03);
		each([&](const UnitType& t) { t.actions()[UnitType::actions_mix] |= 0x10000; });
	}
	if (version.below(eax, 11.05f)) {
		note(globals::str_prto_v11_05);
		each([&](const UnitType& t) {
			if (t.bombard_strength() > 0) t.bombard_effects() = 1;
		});
	}
}

CIV3_ADAPTER(unit_types_read, civ3::biq::read_unit_types);
