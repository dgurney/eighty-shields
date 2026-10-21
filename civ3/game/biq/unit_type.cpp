// The unit types' records (docs/re/bic.md, "PRTO, TERR and GOOD"): their
// constructor, reset and destructor, the scenario's resize of their array,
// the reader of a record and of its lists, and the PRTO section's reader,
// which sets up what files of older versions lack. The code is the same in
// both releases but for the registers the readers hold and where the list's
// reader keeps its numbers.
//
// The lists are MSVC 6's std::vector<int>, whose methods stay recompiled
// and are called as the original calls them.

#include "records.h"
#include "version.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(int_list_read);
CIV3_HAND_WRITTEN(int_list_reset);
CIV3_HAND_WRITTEN(unit_type_read);
CIV3_HAND_WRITTEN(unit_type_reset);
CIV3_HAND_WRITTEN(unit_type_has_ability);
CIV3_HAND_WRITTEN(unit_type_upgrade_actions);
CIV3_HAND_WRITTEN(unit_types_resize);
CIV3_RECOMPILED(int_vector_insert);
CIV3_RECOMPILED(int_vector_destroy);
CIV3_RECOMPILED(int_copy);
CIV3_RECOMPILED(int_vector_resize);
CIV3_RECOMPILED(int_vector_erase);
CIV3_RECOMPILED(int_vector_size);

namespace {

using civ3::Holding;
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
	constexpr uint32_t depth = 0x10;
	const IntList list(c, c.ecx);
	const uint32_t stream = A(0), record = A(1);
	const IntVector v = list.items();
	// The argument slots, which the original keeps its numbers in: the 0
	// that new ints are, and where it reads each int.
	const uint32_t stream_slot = c.esp + 4, record_slot = c.esp + 8;
	civ3::biq::RecordReader in(c, depth, stream, record);
	const Holding esi(c, &Cpu::esi, record);
	if (in.left() < 4) {
		list.unknown_0() = 1;
		list.count() = 0;
		rc::wr32(c.mem, stream_slot, 0);
		const uint32_t first = v.first().get();
		if (!first) return 0;
		const uint32_t n = vector_size(v);
		if constexpr (civ3::release_is_gog) rc::wr32(c.mem, record_slot, n);
		if (!n) return first;
		const Holding ebx(c, &Cpu::ebx, v.addr);
		const uint32_t start = civ3::call_at(c, depth, civ3_int_copy, {v.last().get(), v.last().get(), first});
		const Holding esi_start(c, &Cpu::esi, start);
		const uint32_t last = v.last().get();
		civ3::method_at(c, depth, civ3_int_vector_destroy, v.addr, {start, last});
		v.last().set(start);
		// The destroy of ints does nothing, and leaves eax the end that the
		// original loads for it.
		return last;
	}
	const Holding ebx(c, &Cpu::ebx, list.addr), ebp(c, &Cpu::ebp, stream);
	in.field(list.unknown_0().addr, 4);
	if (in.left() < 4) return in.left();
	{
		const Holding edi(c, &Cpu::edi, list.count().addr);
		in.field(list.count().addr, 4);
	}
	rc::wr32(c.mem, record_slot, 0);
	const uint32_t count = list.count();
	const Holding edi(c, &Cpu::edi, v.addr);
	if (vector_size(v) < count) {
		const uint32_t n = count - vector_size(v);
		if constexpr (civ3::release_is_gog) c.ebp = n;
		civ3::method_at(c, depth, civ3_int_vector_insert, v.addr, {v.last().get(), n, record_slot});
	} else if (v.first() && count < vector_size(v)) {
		const uint32_t end = v.first().get() + count * 4;
		c.ebp = end;
		civ3::method_at(c, depth, civ3_int_vector_destroy, v.addr, {end, v.last().get()});
		v.last().set(end);
		if constexpr (!civ3::release_is_gog) c.ebp = stream;
	} else if constexpr (civ3::release_is_gog) {
		c.ebp = count;
	}
	// Steam reads each int into the stream's slot, GOG into the record's.
	const uint32_t slot = civ3::release_is_gog ? record_slot : stream_slot;
	for (int32_t i = 0; i < list.count(); ++i) {
		const Holding edi_i(c, &Cpu::edi, static_cast<uint32_t>(i));
		if (in.field(slot, 4)) v.first()[static_cast<uint32_t>(i)] = static_cast<int32_t>(rc::rd32(c.mem, slot));
	}
	return list.count();
}

// The reset: the default name and an empty entry, a movement of 1, no tech,
// upgrade or resources, every standard order, support required, the
// current cost format, a worker strength of 1, the first two lists empty
// and the rest 0. The third list and the old actions it leaves alone.
// Returns what its last call leaves in eax.
CIV3_THISCALL(unit_type_reset, 0) {
	constexpr uint32_t depth = 0x10;
	const UnitType t(c, c.ecx);
	const Holding esi(c, &Cpu::esi, t.addr), ebx(c, &Cpu::ebx, 0);
	t.unread() = 0;
	t.zone_of_control() = 0;
	// The calls' arguments stay on the stack, two strncpys' and four
	// clamps', then six clamps'.
	civ3::direct<civ3::crt::strncpy>(c, depth, t.name().addr, civ3::globals::str_new_proto,
	                                 sizeof(UnitType::Layout::name) - 1);
	t.name().bytes()[sizeof(UnitType::Layout::name) - 1] = 0;
	civ3::direct<civ3::crt::strncpy>(c, depth + 0xc, t.civilopedia_entry().addr, civ3::globals::ansi_empty,
	                                 sizeof(UnitType::Layout::civilopedia_entry) - 1);
	t.civilopedia_entry().bytes()[sizeof(UnitType::Layout::civilopedia_entry) - 1] = 0;
	t.bombard_strength() = clamped(c, depth + 0x18, 0, 0, 1000);
	t.bombard_range() = clamped(c, depth + 0x24, 0, 0, 362);
	t.capacity() = clamped(c, depth + 0x30, 0, 0, 100);
	t.shield_cost() = clamped(c, depth + 0x3c, 0, 0, 1000);
	t.defence() = clamped(c, depth, 0, 0, 1000);
	t.icon() = 0;
	t.attack() = clamped(c, depth + 0xc, 0, 0, 1000);
	t.operational_range() = clamped(c, depth + 0x18, 0, 0, 362);
	t.population_cost() = clamped(c, depth + 0x24, 0, 0, 255);
	t.rate_of_fire() = clamped(c, depth + 0x30, 0, 0, 10);
	t.movement() = clamped(c, depth + 0x3c, 1, 1, 100);
	const Holding edi(c, &Cpu::edi, 0xFFFFFFFFu);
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
	// `push ecx` reserved.
	const uint32_t zero = c.esp - 4;
	rc::wr32(c.mem, zero, 0);
	civ3::method_at(c, depth, civ3_int_vector_resize, t.unit_telepads().items().addr, {0, zero});
	t.enslave_results_in() = -1;
	const IntVector targets = t.stealth_targets().items();
	const Holding edi_targets(c, &Cpu::edi, targets.addr);
	t.stealth_targets().unknown_0() = 1;
	t.stealth_targets().count() = 0;
	civ3::method_at(c, depth, civ3_int_vector_size, targets.addr);
	uint32_t result = civ3::method_at(c, depth, civ3_int_vector_size, targets.addr);
	if (result)
		result = civ3::method_at(c, depth, civ3_int_vector_erase, targets.addr,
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
	constexpr uint32_t depth = 0x20;
	const UnitType t(c, c.ecx);
	const uint8_t allocator = rc::rd8(c.mem, c.esp - 0x15);
	const civ3::Registration registration(c, c.esp - 0xc, civ3::entries::unit_type_construct_unwind);
	const Holding esi(c, &Cpu::esi, t.addr), edi(c, &Cpu::edi, 0);
	const IntList lists[3] = {t.unit_telepads(), t.stealth_targets(), t.building_telepads()};
	for (int k = 0; k < 3; ++k) {
		const IntVector v = lists[k].items();
		v.allocator() = allocator;
		v.first().set(0);
		v.last().set(0);
		v.end().set(0);
		registration.state(static_cast<uint32_t>(2 * k));
		civ3::method_at(c, depth, civ3_int_list_reset, lists[k].addr);
	}
	registration.state(5);
	civ3::method_at(c, depth, civ3_unit_type_reset, t.addr);
	return t.addr;
}

// The destructor: the lists' blocks freed, last first.
CIV3_THISCALL(unit_type_destruct, 0) {
	constexpr uint32_t depth = civ3::release_is_gog ? 8 : 0xc;
	const UnitType t(c, c.ecx);
	const Holding esi(c, &Cpu::esi, t.addr);
	const IntVector vectors[3] = {t.building_telepads().items(), t.stealth_targets().items(),
	                              t.unit_telepads().items()};
	uint32_t result = 0;
	for (uint32_t k = 0; k < 3; ++k) {
		// The calls' arguments stay on the stack; edi is 0 from the first
		// free on.
		const Holding edi(c, &Cpu::edi, k ? 0 : c.edi);
		civ3::direct<civ3::crt::operator_delete>(c, depth + 4 * k, vectors[k].first().get());
		result = c.eax;
		vectors[k].first().set(0);
		vectors[k].last().set(0);
		vectors[k].end().set(0);
	}
	return result;
}

// has_ability(index): bit `index` of the abilities, from 32 on of the more
// abilities, as a bool in al over the rest of what eax holds.
CIV3_THISCALL(unit_type_has_ability, 1) {
	const UnitType t(c, c.ecx);
	const int32_t index = static_cast<int32_t>(A(0));
	const uint32_t bits = index < 32 ? t.abilities() : t.more_abilities();
	// `shl` takes the count modulo 32.
	const bool has = bits & 1u << ((index < 32 ? index : index - 32) & 31);
	return (t.addr & ~0xFFu) | has;
}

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
	constexpr uint32_t depth = civ3::release_is_gog ? 0xc : 0x10;
	const UnitType t(c, c.ecx);
	civ3::biq::RecordReader in(c, depth, A(0), t.unread().addr);
	const Holding esi(c, &Cpu::esi, t.addr), edi(c, &Cpu::edi, in.file());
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
	// From here Steam's ebx is 0, and both releases' ebp the cost format.
	const Holding ebx(c, &Cpu::ebx, civ3::release_is_gog ? c.ebx : 0),
		ebp(c, &Cpu::ebp, t.cost_format().addr);
	if (!in.field(t.cost_format().addr, 4)) t.cost_format() = 0;
	if (!in.field(t.unknown_d8().addr, 4)) t.unknown_d8() = 0;
	civ3::method_at(c, depth, civ3_int_list_read, t.unit_telepads().addr, {in.file(), t.addr});
	if (!in.field(t.enslave_results_in().addr, 4)) t.enslave_results_in() = -1;
	civ3::method_at(c, depth, civ3_int_list_read, t.stealth_targets().addr, {in.file(), t.addr});
	civ3::method_at(c, depth, civ3_int_list_read, t.building_telepads().addr, {in.file(), t.addr});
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

// resize(count), the scenario's (records.h).
CIV3_THISCALL(unit_types_resize, 1) {
	const civ3::Scenario s(c, c.ecx);
	return civ3::biq::resize_array(c, s.addr, s.unit_types().addr, s.unit_type_count().addr,
	                               static_cast<int32_t>(A(0)), record_size, civ3::entries::unit_type_construct,
	                               civ3::entries::unit_type_destruct, civ3::entries::unit_types_resize_unwind);
}

// read(stream), the PRTO section: its tag again and count, the array made
// for them and each record read, counting the types of their own; then what
// files of older versions lack, version by version, as the original's notes
// say. Returns what the original leaves in eax: the count, or the status
// word of its last comparison of the version.
CIV3_THISCALL(unit_types_read, 1) {
	constexpr uint32_t depth = 0x20;
	const civ3::Scenario s(c, c.ecx);
	const uint32_t stream = A(0);
	// The tag and the count, which fread fills.
	const uint32_t tag = c.esp - 0xc, count = c.esp - 0x10;
	const Holding ebp(c, &Cpu::ebp, stream), esi(c, &Cpu::esi, s.addr);
	civ3::direct<civ3::crt::fread>(c, depth, tag, 4, 1, stream);
	civ3::direct<civ3::crt::fread>(c, depth + 0x10, count, 4, 1, stream);
	civ3::method_at(c, depth, civ3_unit_types_resize, s.addr, {rc::rd32(c.mem, count)});
	// The version, as a float in the stream's argument slot.
	civ3::biq::Version version(c, s);
	version.store(c.esp + 4);
	s.base_unit_type_count() = 0;
	uint32_t eax = s.unit_type_count();
	{
		const Holding ebx(c, &Cpu::ebx, 0), edi(c, &Cpu::edi, 0);
		for (int32_t i = 0; i < s.unit_type_count(); ++i) {
			const UnitType t = s.unit_types()[static_cast<uint32_t>(i)];
			c.ebx = static_cast<uint32_t>(i);
			c.edi = static_cast<uint32_t>(i) * record_size;
			civ3::method_at(c, depth, civ3_unit_type_read, t.addr, {stream, version.bits()});
			eax = s.unit_types().get();
			if (s.unit_types()[static_cast<uint32_t>(i)].base_type() == -1) ++s.base_unit_type_count();
		}
	}
	const auto each = [&](auto&& fn) {
		eax = s.unit_type_count();
		for (int32_t i = 0; i < s.unit_type_count(); ++i) fn(s.unit_types()[static_cast<uint32_t>(i)]);
	};
	const auto note = [&](uint32_t text) {
		civ3::import_at(c, depth, civ3::imports::OutputDebugStringA, {text});
	};
	if (version.below(eax, 10.0f)) {
		note(civ3::globals::str_prto_translating);
		each([&](const UnitType& t) { civ3::method_at(c, depth, civ3_unit_type_upgrade_actions, t.addr); });
	}
	if (version.below(eax, 2.11f)) {
		note(civ3::globals::str_prto_v2_11);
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
		if (s.unit_type_count() > 0) eax = static_cast<uint32_t>(s.unit_type_count()) * record_size;
	}
	const auto immobile = [&](const UnitType& t) {
		return civ3::method_at(c, depth, civ3_unit_type_has_ability, t.addr, {UnitType::immobile}) & 0xFF;
	};
	if (version.below(eax, 11.0f)) {
		note(civ3::globals::str_prto_v11_00);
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
		note(civ3::globals::str_prto_v11_01);
		each([&](const UnitType& t) {
			if (!immobile(t)) t.actions()[UnitType::orders] |= 0x20;
		});
	}
	if (version.below(eax, 11.03f)) {
		note(civ3::globals::str_prto_v11_03);
		each([&](const UnitType& t) { t.actions()[UnitType::actions_mix] |= 0x10000; });
	}
	if (version.below(eax, 11.05f)) {
		note(civ3::globals::str_prto_v11_05);
		each([&](const UnitType& t) {
			if (t.bombard_strength() > 0) t.bombard_effects() = 1;
		});
	}
	return eax;
}
