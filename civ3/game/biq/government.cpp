// The scenario's governments, its GOVT section (docs/re/bic.md, "BLDG, TECH,
// GOVT, RACE and CTZN"): a record's constructor, destructor, relations and
// reader, the array's resize and the section's reader. The code is the same
// in both releases.

#include "civ3/crt/runtime.h"
#include "civ3/game/scenario.h"
#include "records.h"

CIV3_HAND_WRITTEN(biq_government_construct);
CIV3_HAND_WRITTEN(biq_government_destruct);
CIV3_HAND_WRITTEN(biq_government_set_relations);
CIV3_HAND_WRITTEN(biq_government_read);
CIV3_HAND_WRITTEN(scenario_resize_governments);

namespace {

using civ3::Holding;
using civ3::Scenario;
using civ3::biq::Government;
using civ3::biq::GovernmentRelation;
using rc::Cpu;

constexpr uint32_t relation_size = sizeof(civ3::biq::GovernmentRelationLayout);
constexpr uint32_t record_size = sizeof(civ3::biq::GovernmentLayout);

} // namespace

// The constructor: no flags or names, the levels and rates of a new
// government, no tech, and no relations. unknown_18 and unknown_1c4 are left
// as they are.
CIV3_THISCALL(biq_government_construct, 0) {
	const Government g(c, c.ecx);
	const Holding esi(c, &Cpu::esi, g.addr), ebx(c, &Cpu::ebx, 0);
	g.vtable() = civ3::globals::government_vtable;
	g.relations_borrowed() = 0;
	g.unread() = 0;
	g.is_default() = 0;
	g.is_transition() = 0;
	g.requires_maintenance() = 0;
	g.tile_penalty() = 0;
	g.trade_bonus() = 0;
	g.xenophobic() = 0;
	g.force_resettlement() = 0;
	// The calls' arguments pile up on the stack.
	civ3::biq::copy_text(c, 8, g.name().addr, civ3::globals::ansi_empty, 0x3f);
	g.name().bytes()[0x3f] = 0;
	civ3::biq::copy_text(c, 0x14, g.civilopedia().addr, civ3::globals::ansi_empty, 0x1f);
	g.civilopedia().bytes()[0x1f] = 0;
	g.ruler_title_pairs() = 0;
	for (uint32_t k = 0; k < 4; ++k) {
		g.ruler_titles()[k][0].bytes()[0] = 0;
		g.ruler_titles()[k][1].bytes()[0] = 0;
	}
	g.corruption() = 0;
	g.immune_to() = -1;
	g.diplomat_level() = 1;
	g.spy_level() = 1;
	g.relations() = nullptr;
	g.hurrying() = 0;
	g.war_weariness() = 0;
	g.assimilation() = 0;
	g.draft_limit() = 0;
	civ3::method_at(c, 8, civ3_biq_government_set_relations, g.addr, {0, 1});
	g.military_police_limit() = 0;
	g.required_tech() = -1;
	g.rate_cap() = 5;
	g.worker_rate() = 2;
	g.free_units() = 0;
	g.unit_cost() = 0;
	g.free_units_per_town() = 0;
	g.free_units_per_city() = 0;
	g.free_units_per_metropolis() = 0;
	c.edx = 0;
	return g.addr;
}

// The destructor: the vtable, and the relations freed.
CIV3_THISCALL(biq_government_destruct, 0) {
	const Government g(c, c.ecx);
	g.vtable() = civ3::globals::government_vtable;
	return civ3::method_at(c, 0, civ3_biq_government_set_relations, g.addr, {0, 1});
}

// set_relations(count, allocate): the relations freed (unless borrowed) and
// `count` of them, allocated with their modifiers 0; without `allocate`
// none, and the record borrows them. Returns the count, or for allocated
// ones (a positive count) their bytes, which the original's loop leaves.
CIV3_THISCALL(biq_government_set_relations, 2) {
	const Government g(c, c.ecx);
	const uint32_t count = A(0);
	const bool allocate = static_cast<uint8_t>(A(1)) != 0;
	const Holding esi(c, &Cpu::esi, g.addr), ebx(c, &Cpu::ebx, 0);
	g.relation_count() = static_cast<int32_t>(count);
	if (const uint32_t old = g.relations().get(); old && !g.relations_borrowed())
		civ3::direct<civ3::crt::operator_delete>(c, 8, old);
	g.relations() = nullptr;
	if (count) {
		if (!allocate) {
			g.relations_borrowed() = 1;
			return count;
		}
		g.relations().set(civ3::direct<civ3::crt::operator_new>(c, 8, count * relation_size).addr);
		g.relations_borrowed() = 0;
	}
	uint32_t result = static_cast<uint32_t>(g.relation_count().get());
	if (allocate) c.ecx = 0;
	if (allocate && g.relation_count() > 0) {
		int32_t k = 0;
		for (; k < g.relation_count(); ++k) {
			const GovernmentRelation r = g.relations()[static_cast<uint32_t>(k)];
			r.bribery_modifier() = 0;
			r.resistance_modifier() = 0;
		}
		result = static_cast<uint32_t>(k) * relation_size;
		c.ecx = static_cast<uint32_t>(k);
		c.edx = static_cast<uint32_t>(g.relation_count().get());
	}
	return result;
}

// read(file): the record, whose relations, one per government, it allocates
// when it reads their count. They are read only if all of them fit; what is
// left otherwise is read as the fields after them, as in the original.
// Returns fseek's result.
CIV3_THISCALL(biq_government_read, 1) {
	const Government g(c, c.ecx);
	const uint32_t file = A(0);
	const Holding ebx(c, &Cpu::ebx, file), edi(c, &Cpu::edi, g.addr), esi(c, &Cpu::esi, g.unread().addr);
	civ3::biq::RecordReader r(c, 0xc, file, g.unread().addr);
	r.read_length();
	r.field(g.is_default().addr, 4) && r.field(g.is_transition().addr, 4) &&
		r.field(g.requires_maintenance().addr, 4) && r.field(g.unknown_18().addr, 4) &&
		r.field(g.tile_penalty().addr, 4) && r.field(g.trade_bonus().addr, 4);
	r.field(g.name().addr, 0x40);
	r.field(g.civilopedia().addr, 0x20);
	r.field(g.ruler_titles().addr, 0x100);
	if (r.field(g.corruption().addr, 4) && r.field(g.immune_to().addr, 4) && r.field(g.diplomat_level().addr, 4) &&
	    r.field(g.spy_level().addr, 4) && r.left() >= 4) {
		// The original pushes ebp around the count's read and keeps the
		// count's address in it.
		const Holding ebp(c, &Cpu::ebp, g.relation_count().addr);
		r.set_depth(0x10);
		r.read(g.relation_count().addr, 4);
		civ3::method_at(c, 0x10, civ3_biq_government_set_relations, g.addr,
		                {static_cast<uint32_t>(g.relation_count().get()), 1});
		r.set_depth(0xc);
	}
	const uint32_t bytes = static_cast<uint32_t>(g.relation_count().get()) * relation_size;
	if (g.relation_count() && g.relations() && r.left() >= bytes) r.read(g.relations().get(), bytes);
	r.field(g.hurrying().addr, 4) && r.field(g.assimilation().addr, 4) && r.field(g.draft_limit().addr, 4) &&
		r.field(g.military_police_limit().addr, 4) && r.field(g.ruler_title_pairs().addr, 4) &&
		r.field(g.required_tech().addr, 4) && r.field(g.rate_cap().addr, 4) && r.field(g.worker_rate().addr, 4);
	r.field(g.unknown_1c4().addr, 0xc);
	r.field(g.free_units().addr, 0x14);
	if (r.field(g.war_weariness().addr, 4) && r.field(g.xenophobic().addr, 4) && r.left() >= 4) {
		c.edi = g.force_resettlement().addr;
		r.read(g.force_resettlement().addr, 4);
	}
	return r.finish();
}

// resize(count): the array destroyed through its vtable and a new one of
// `count` constructed records, after their count; none for a count of 0 or
// less, or if the allocation fails. The count is stored anyway. Returns what
// the original's path leaves in eax.
CIV3_THISCALL(scenario_resize_governments, 1) {
	constexpr uint32_t depth = 0x18;
	const Scenario s(c, c.ecx);
	const int32_t count = static_cast<int32_t>(A(0));
	// The original's eax from its first instruction, fs:[0].
	uint32_t result = rc::rd32(c.mem, c.fs_base);
	const civ3::Registration registration(c, c.esp - 0xc, civ3::entries::scenario_resize_governments_unwind);
	const Holding ebx(c, &Cpu::ebx, s.addr), edi(c, &Cpu::edi, 0);
	if (s.governments())
		result = civ3::virtual_at(c, depth, s.governments().get(), Government::deleting_destructor,
		                          {Government::delete_array});
	s.governments() = nullptr;
	const Holding esi(c, &Cpu::esi, static_cast<uint32_t>(count));
	if (count > 0) {
		const uint32_t n = static_cast<uint32_t>(count);
		const uint32_t block = civ3::direct<civ3::crt::operator_new>(c, depth, n * record_size + 4).addr;
		// The original keeps the block in its argument's slot, for its unwind.
		rc::wr32(c.mem, c.esp + 4, block);
		registration.state(0);
		result = block;
		uint32_t array = 0;
		if (block) {
			rc::wr32(c.mem, block, n);
			array = block + 4;
			c.edi = array;
			result = civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, depth, array, record_size, n,
			                                                                 civ3::entries::biq_government_construct,
			                                                                 civ3::entries::biq_government_destruct);
		}
		s.governments().set(array);
	}
	s.government_count() = count;
	// What the original's unlinking of its registration leaves in ecx.
	c.ecx = rc::rd32(c.mem, c.esp - 0xc);
	return result;
}

// The section's reader(file): the tag and count, the array resized, each
// record read, and the last default and transition governments noted (-1
// for no transition one). Returns the array, or the count where there are
// no records.
CIV3_THISCALL(scenario_read_governments, 1) {
	constexpr uint32_t depth = 0x14;
	const Scenario s(c, c.ecx);
	const uint32_t file = A(0), tag = c.esp - 4, count = c.esp + 4;
	const Holding ebp(c, &Cpu::ebp, file), esi(c, &Cpu::esi, s.addr), ebx(c, &Cpu::ebx, c.ebx),
		edi(c, &Cpu::edi, c.edi);
	// The two reads' arguments pile up; the count goes to the argument's
	// slot, as the original's file is in ebp.
	civ3::direct<civ3::crt::fread>(c, depth, tag, 4, 1, file);
	civ3::direct<civ3::crt::fread>(c, depth + 0x10, count, 4, 1, file);
	civ3::method_at(c, depth, civ3_scenario_resize_governments, s.addr, {rc::rd32(c.mem, count)});
	c.edi = 0;
	c.ebx = 0;
	s.default_government() = 0;
	s.transition_government() = -1;
	uint32_t result = static_cast<uint32_t>(s.government_count().get());
	for (int32_t k = 0; k < s.government_count(); ++k) {
		c.ebx = static_cast<uint32_t>(k);
		c.edi = static_cast<uint32_t>(k) * record_size;
		civ3::method_at(c, depth, civ3_biq_government_read, s.governments()[c.ebx].addr, {file});
		const Government g = s.governments()[c.ebx];
		if (g.is_default()) s.default_government() = k;
		if (g.is_transition()) s.transition_government() = k;
		result = s.governments().get();
	}
	return result;
}
