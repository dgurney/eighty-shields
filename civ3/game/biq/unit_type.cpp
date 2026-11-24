#include "civ3/game/native/folded_methods.h"
// The unit types' records: their
// constructor, reset and destructor, the scenario's resize of their array,
// the reader of a record and of its lists, the record's write, and the PRTO
// section's reader, which sets up what files of older versions lack.
//
// The lists are MSVC 6's std::vector<int>, whose methods are called as the
// original calls them.

#include "civ3/guest/code.h"
#include "civ3/game/biq/native/unit_type.h"
#include "civ3/game/int_vector.h"
#include "civ3/guest/override.h"
#include "civ3/game/biq/unit_type.h"
#include "platform/process.h"
#include "records.h"
#include "version.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/section_readers.h"
#include "civ3/game/biq/writer.h"
#include "civ3/game/scenario.h"

namespace {
namespace source_literals {

CIV3_STRING(str_new_proto, "New Proto");
CIV3_STRING(str_prto_translating, "[Scenario::loadPRTO()]: Translating Civ3 unit actions to Civ3X unit actions\n");
CIV3_STRING(str_prto_v11_00, "[Scenario::loadPRTO()]: Setting up data added in v11.00\n");
CIV3_STRING(str_prto_v11_01, "[Scenario::loadPRTO()]: Setting up data added in v11.01\n");
CIV3_STRING(str_prto_v11_03, "[Scenario::loadPRTO()]: Setting up data added in v11.03\n");
CIV3_STRING(str_prto_v11_05, "[Scenario::loadPRTO()]: Setting up data added in v11.05\n");
CIV3_STRING(str_prto_v2_11, "[Scenario::loadPRTO()]: Setting up data added in v2.11\n");

} // namespace source_literals
} // namespace


namespace {

using civ3::biq::clamped;
using civ3::biq::IntList;
using civ3::biq::IntVector;
using civ3::biq::UnitType;
using rc::Cpu;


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
uint32_t civ3::game::int_list_reset(rc::Cpu&, const civ3::biq::IntList list) {
	list.unknown_0() = 1;
	list.count() = 0;
	const IntVector v = list.items();
	if (!v.first() || !vector_size(v)) return 0;
	const uint32_t old_last = v.last().get();
	v.last().set(v.first().get());
	return old_last;
}
CIV3_ADAPTER(int_list_reset, civ3::game::int_list_reset);

// read(stream, record): the list's own field, then the count and that many
// ints, while the record's length holds them; the vector grows or shrinks
// to the count first, new ints 0, and keeps those it does not read. A
// record with less than a dword left resets the list. Returns what the
// original leaves in eax.
uint32_t civ3::biq::int_list::read(rc::Cpu& c, IntList list, gaddr<CrtFile> stream, gaddr<uint32_t> record) {
	const IntVector v = list.items();
	// The record's argument slot, which the original keeps the 0 in whose
	// address the insert takes for new ints, and reads each int into.
	Local<int32_t> slot = Frame(c).arg<int32_t>(1);
	civ3::biq::RecordReader in(c, stream, record);
	if (in.left() < 4) {
		list.unknown_0() = 1;
		list.count() = 0;
		const uint32_t first = v.first().get();
		if (!first) return 0;
		const uint32_t n = vector_size(v);
		if (!n) return first;
		const uint32_t start = civ3::direct<civ3::int_vector::copy>(c, v.last().get(), v.last().get(), first);
		const uint32_t last = v.last().get();
		civ3::direct<civ3::game::method_noop_2>(c, start, last);
		v.last().set(start);
		// The destroy of ints does nothing, and leaves eax the end that the
		// original loads for it.
		return last;
	}
	in.field(list.unknown_0().addr, 4);
	if (in.left() < 4) return in.left();
	in.field(list.count().addr, 4);
	slot = 0;
	const uint32_t count = list.count();
	if (vector_size(v) < count) {
		civ3::direct<civ3::int_vector::insert>(c, civ3::biq::IntVector(c, v.addr), v.last().get(),
			count - vector_size(v), slot.addr);
	} else if (v.first() && count < vector_size(v)) {
		const uint32_t end = v.first().get() + count * 4;
		civ3::direct<civ3::game::method_noop_2>(c, end, v.last().get());
		v.last().set(end);
	}
	// Where the file ends before the record, fread reads short and the int
	// keeps what the slot held: the last int read, or for the first the 0
	// above.
	for (int32_t i = 0; i < list.count(); ++i)
		if (in.field(slot.addr, 4)) v.first()[static_cast<uint32_t>(i)] = slot.get();
	return list.count();
}

// The reset: the default name and an empty entry, a movement of 1, no tech,
// upgrade or resources, every standard order, support required, the
// current cost format, a worker strength of 1, the first two lists empty
// and the rest 0. The third list and the old actions it leaves alone.
// Returns what its last call leaves in eax.
uint32_t civ3::game::unit_type_reset(rc::Cpu& c, civ3::biq::UnitType t) {
	t.unread() = 0;
	t.zone_of_control() = 0;
	t.name() = ::source_literals::str_new_proto.get();
	t.civilopedia_entry() = "";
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
	t.telepad_range() = 0;
	t.unit_telepads().unknown_0() = 1;
	t.unit_telepads().count() = 0;
	// The 0 the vector's resize takes by reference, in the slot that
	// `push ecx` reserved; the call is below it.
	civ3::Local<uint32_t> zero = civ3::Frame(c).local<uint32_t>(4);
	zero = 0;
	civ3::direct_at<civ3::int_vector::resize_entry>(c, 4, civ3::biq::IntVector(c, t.unit_telepads().items().addr),
		0, zero.addr);
	t.enslave_results_in() = -1;
	const IntVector targets = t.stealth_targets().items();
	t.stealth_targets().unknown_0() = 1;
	t.stealth_targets().count() = 0;
	civ3::direct<civ3::int_vector::size>(c, civ3::biq::IntVector(c, targets.addr));
	uint32_t result = civ3::direct<civ3::int_vector::size>(c, civ3::biq::IntVector(c, targets.addr));
	if (result)
		result = civ3::direct<civ3::int_vector::erase>(c, civ3::biq::IntVector(c, targets.addr),
			targets.first().get(), targets.last().get());
	t.creates_craters() = 0;
	t.cost_format() = UnitType::current_cost_format;
	t.worker_strength() = 1.0f;
	t.air_defence() = 0;
	return result;
}
CIV3_ADAPTER(unit_type_reset, civ3::game::unit_type_reset);

// The constructor: the lists made empty, their allocators 0 (an empty
// class's byte that nothing reads, which the original copies from an
// uninitialised byte of its frame), then the reset.
civ3::biq::UnitType civ3::game::unit_type_construct(rc::Cpu& c, const civ3::biq::UnitType t) {
	const IntList lists[3] = {t.unit_telepads(), t.stealth_targets(), t.building_telepads()};
	for (const IntList& list : lists) {
		const IntVector v = list.items();
		v.allocator() = 0;
		civ3::dead_stack_copied(c, v.allocator().addr, 1);
		v.first().set(0);
		v.last().set(0);
		v.end().set(0);
		civ3::direct<int_list_reset>(c, list);
	}
	civ3::direct<civ3::game::unit_type_reset>(c, civ3::biq::UnitType(c, t.addr));
	return t;
}
CIV3_ADAPTER(unit_type_construct, civ3::game::unit_type_construct);

// The destructor: the lists' blocks freed, last first.
uint32_t civ3::game::unit_type_destruct(rc::Cpu& c, const civ3::biq::UnitType t) {
	const IntVector vectors[3] = {t.building_telepads().items(), t.stealth_targets().items(),
	                              t.unit_telepads().items()};
	uint32_t result = 0;
	for (uint32_t k = 0; k < 3; ++k) {
		civ3::direct<civ3::crt::operator_delete>(c, vectors[k].first().get());
		result = civ3::previous_result(c);
		vectors[k].first().set(0);
		vectors[k].last().set(0);
		vectors[k].end().set(0);
	}
	return result;
}
CIV3_ADAPTER(unit_type_destruct, civ3::game::unit_type_destruct);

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
uint32_t civ3::game::unit_type_upgrade_actions(rc::Cpu&, const civ3::biq::UnitType t) {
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
CIV3_ADAPTER(unit_type_upgrade_actions, civ3::game::unit_type_upgrade_actions);

// read(stream, version): the record from its length on, with the defaults of
// the fields a short record lacks; the cost of an older cost format in tens.
// The version is not used. Returns fseek's result.
int32_t civ3::biq::unit_type::read(rc::Cpu& c, UnitType t, gaddr<CrtFile> stream, uint32_t) {
	civ3::biq::RecordReader in(c, stream, t.unread().addr);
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
	if (!in.field(t.telepad_range().addr, 4)) t.telepad_range() = 0;
	direct<int_list::read>(c, t.unit_telepads(), stream, gaddr<uint32_t>(t.unread().addr));
	if (!in.field(t.enslave_results_in().addr, 4)) t.enslave_results_in() = -1;
	direct<int_list::read>(c, t.stealth_targets(), stream, gaddr<uint32_t>(t.unread().addr));
	direct<int_list::read>(c, t.building_telepads(), stream, gaddr<uint32_t>(t.unread().addr));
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
	const Frame frame(c);
	Local<int32_t> item = frame.local<int32_t>(4);
	RecordWriter w(c, file, frame.arg<uint32_t>(0).ptr(), 4);
	const auto list = [&](const IntList& l) {
		w.fields(l.unknown_0(), l.count());
		for (int32_t i = 0; i < l.count(); ++i) {
			if (w.written() < 4) continue;
			item = l.items().first()[static_cast<uint32_t>(i)].get();
			w.field(item.addr, 4);
		}
	};
	w.fields(t.zone_of_control(), t.name(), t.civilopedia_entry(), t.bombard_strength(), t.bombard_range(),
	         t.capacity(), t.shield_cost(), t.defence(), t.icon(), t.attack(), t.operational_range(),
	         t.population_cost(), t.rate_of_fire(), t.movement(), t.required_tech(), t.upgrade_to(),
	         t.required_resources(), t.abilities(), t.ai_strategies(), t.available_to(), t.old_orders(),
	         t.old_air_missions(), t.unit_class(), t.base_type(), t.hit_point_bonus(), t.actions(),
	         t.bombard_effects(), t.ignore_movement_cost(), t.requires_support(), t.cost_format(), t.telepad_range());
	list(t.unit_telepads());
	w.fields(t.enslave_results_in());
	list(t.stealth_targets());
	list(t.building_telepads());
	w.fields(t.creates_craters(), t.worker_strength(), t.more_abilities(), t.air_defence());
	return w.finish();
}

CIV3_ADAPTER(unit_type_write, civ3::biq::unit_type::write);

// resize(count), the scenario's (records.h).
uint32_t civ3::biq::unit_types_resize(rc::Cpu& c, Scenario s, int32_t count) {
	return civ3::biq::resize_array(c, s.unit_types(), s.unit_type_count(), count, civ3::code_of<&civ3::game::unit_type_construct>().addr,
	                               civ3::code_of<&civ3::game::unit_type_destruct>().addr);
}

CIV3_ADAPTER(unit_types_resize, civ3::biq::unit_types_resize);

// The PRTO section's reader: its tag again and count, the array made for
// them and each record read, counting the types of their own; then what
// files of older versions lack, version by version, as the original's notes
// say.
void civ3::biq::read_unit_types(Cpu& c, Scenario s, gaddr<CrtFile> stream) {
	// The tag and the count, which fread fills, are in the frame, and the
	// calls below them.
	constexpr uint32_t depth = 0x10;
	const civ3::Frame frame(c);
	const civ3::Local<uint32_t> tag = frame.local<uint32_t>(0xc);
	const civ3::Local<int32_t> count = frame.local<int32_t>(depth);
	direct_at<crt::fread>(c, depth, tag.ptr().as<void>(), 4u, 1u, stream);
	direct_at<crt::fread>(c, depth, count.ptr().as<void>(), 4u, 1u, stream);
	civ3::direct_at<civ3::biq::unit_types_resize>(c, depth, s,
		count.get());
	const Version version(s);
	s.base_unit_type_count() = 0;
	for (int32_t i = 0; i < s.unit_type_count(); ++i) {
		const UnitType t = s.unit_types()[static_cast<uint32_t>(i)];
		civ3::direct_at<civ3::biq::unit_type::read>(c, depth, civ3::biq::UnitType(c, t.addr), stream.addr,
			version.bits());
		if (s.unit_types()[static_cast<uint32_t>(i)].base_type() == -1) ++s.base_unit_type_count();
	}
	const auto each = [&](auto&& fn) {
		for (int32_t i = 0; i < s.unit_type_count(); ++i) fn(s.unit_types()[static_cast<uint32_t>(i)]);
	};
	const auto note = [&](uint32_t text) {
		civ3::platform_at<platform::process::debug_output>(c, depth, text);
	};
	if (version.below(10.0f)) {
		note(::source_literals::str_prto_translating.ptr().addr);
		each([&](const UnitType& t) { direct_at<game::unit_type_upgrade_actions>(c, depth, t); });
	}
	if (version.below(2.11f)) {
		note(::source_literals::str_prto_v2_11.ptr().addr);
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
	if (version.below(11.0f)) {
		note(::source_literals::str_prto_v11_00.ptr().addr);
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
	if (version.below(11.01f)) {
		note(::source_literals::str_prto_v11_01.ptr().addr);
		each([&](const UnitType& t) {
			if (!immobile(t)) t.actions()[UnitType::orders] |= 0x20;
		});
	}
	if (version.below(11.03f)) {
		note(::source_literals::str_prto_v11_03.ptr().addr);
		each([&](const UnitType& t) { t.actions()[UnitType::actions_mix] |= 0x10000; });
	}
	if (version.below(11.05f)) {
		note(::source_literals::str_prto_v11_05.ptr().addr);
		each([&](const UnitType& t) {
			if (t.bombard_strength() > 0) t.bombard_effects() = 1;
		});
	}
}

CIV3_ADAPTER(unit_types_read, civ3::biq::read_unit_types);

CIV3_ADAPTER(unit_type_read, civ3::biq::unit_type::read);

CIV3_ADAPTER(int_list_read, civ3::biq::int_list::read);
