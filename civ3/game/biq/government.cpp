// The scenario's governments, its GOVT section: a record's constructor,
// destructor, relations, reader and write, the array's resize and the
// section's reader.

#include "civ3/guest/code.h"
#include "civ3/game/biq/native/government.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/scenario.h"
#include "records.h"
#include "civ3/game/biq/section_readers.h"
#include "civ3/game/biq/writer.h"


namespace {

using civ3::Scenario;
using civ3::biq::Government;
using civ3::biq::GovernmentRelation;

constexpr uint32_t array_header = std::max(alignof(civ3::biq::GovernmentLayout), sizeof(uint32_t));
constexpr uint32_t relation_size = sizeof(civ3::biq::GovernmentRelationLayout);
constexpr uint32_t government_record_size = sizeof(civ3::biq::GovernmentLayout);

} // namespace

// The constructor: no flags or names, the levels and rates of a new
// government, no tech, and no relations. unknown_18 and unknown_1c4 are left
// as they are.
civ3::biq::Government civ3::game::biq_government_construct(rc::Cpu& c, const civ3::biq::Government g) {
	g.vtable() = CIV3_VTABLE(government_vtable);
	g.relations_borrowed() = 0;
	g.unread() = 0;
	g.is_default() = 0;
	g.is_transition() = 0;
	g.requires_maintenance() = 0;
	g.tile_penalty() = 0;
	g.trade_bonus() = 0;
	g.xenophobic() = 0;
	g.force_resettlement() = 0;
	g.name() = "";
	g.civilopedia() = "";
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
	civ3::direct<civ3::game::biq_government_set_relations>(c, g, 0, 1);
	g.military_police_limit() = 0;
	g.required_tech() = -1;
	g.rate_cap() = 5;
	g.worker_rate() = 2;
	g.free_units() = 0;
	g.unit_cost() = 0;
	g.free_units_per_town() = 0;
	g.free_units_per_city() = 0;
	g.free_units_per_metropolis() = 0;
	return g;
}
CIV3_ADAPTER(biq_government_construct, civ3::game::biq_government_construct);

// The destructor: the vtable, and the relations freed.
uint32_t civ3::game::biq_government_destruct(rc::Cpu& c, const civ3::biq::Government g) {
	g.vtable() = CIV3_VTABLE(government_vtable);
	return civ3::direct<civ3::game::biq_government_set_relations>(c, g, 0, 1);
}
CIV3_ADAPTER(biq_government_destruct, civ3::game::biq_government_destruct);

// The deleting destructor (0x00403460, the vtable's slot 0): with flag 2 the
// array whose count is before `this`, each record destructed, last first;
// else this record's destructor, inlined. With flag 1 the block freed too.
// Returns the block.
civ3::gaddr<void> civ3::game::biq_government_delete(rc::Cpu& c, civ3::biq::Government g, uint32_t flags) {
	civ3::gaddr<uint8_t> block = g.ptr().as<uint8_t>();
	if (flags & 2) {
		block = block - array_header;
		civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, g.ptr(), government_record_size,
		                                                     static_cast<int32_t>(civ3::Bytes(c, block).at<uint32_t>(0).get()),
		                                                     civ3::code_of<&civ3::game::biq_government_destruct>());
	} else {
		g.vtable() = CIV3_VTABLE(government_vtable);
		civ3::direct<civ3::game::biq_government_set_relations>(c, g, 0, 1);
	}
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, block);
	return block;
}
CIV3_ADAPTER(biq_government_delete, civ3::game::biq_government_delete);

// set_relations(count, allocate): the relations freed (unless borrowed) and
// `count` of them, allocated with their modifiers 0; without `allocate`
// none, and the record borrows them. Returns the count, or for allocated
// ones (a positive count) their bytes, which the original's loop leaves.
uint32_t civ3::game::biq_government_set_relations(rc::Cpu& c, civ3::biq::Government g, uint32_t count, uint32_t allocate_flag) {
	const bool allocate = static_cast<uint8_t>(allocate_flag) != 0;
	g.relation_count() = static_cast<int32_t>(count);
	if (const gaddr<civ3::biq::GovernmentRelation> old = g.relations().get(); old && !g.relations_borrowed())
		civ3::direct<civ3::crt::operator_delete>(c, old);
	g.relations() = nullptr;
	if (count) {
		if (!allocate) {
			g.relations_borrowed() = 1;
			return count;
		}
		g.relations().set(civ3::direct<civ3::crt::operator_new>(c, count * relation_size).as<civ3::biq::GovernmentRelation>());
		g.relations_borrowed() = 0;
	}
	uint32_t result = static_cast<uint32_t>(g.relation_count().get());
	if (allocate && g.relation_count() > 0) {
		int32_t k = 0;
		for (; k < g.relation_count(); ++k) {
			const GovernmentRelation r = g.relations()[static_cast<uint32_t>(k)];
			r.bribery_modifier() = 0;
			r.resistance_modifier() = 0;
		}
		result = static_cast<uint32_t>(k) * relation_size;
	}
	return result;
}
CIV3_ADAPTER(biq_government_set_relations, civ3::game::biq_government_set_relations);

// read(file): the record, whose relations, one per government, it allocates
// when it reads their count. They are read only if all of them fit; what is
// left otherwise is read as the fields after them, as in the original.
// Returns fseek's result.
int32_t civ3::biq::government::read(rc::Cpu& c, Government g, gaddr<CrtFile> file) {
	civ3::biq::RecordReader r(c, file, g.unread().ptr());
	r.read_length();
	r.field(g.is_default().ptr(), 4) && r.field(g.is_transition().ptr(), 4) &&
		r.field(g.requires_maintenance().ptr(), 4) && r.field(g.unknown_18().ptr(), 4) &&
		r.field(g.tile_penalty().ptr(), 4) && r.field(g.trade_bonus().ptr(), 4);
	r.field(g.name().ptr(), 0x40);
	r.field(g.civilopedia().ptr(), 0x20);
	r.field(g.ruler_titles().ptr(), 0x100);
	if (r.field(g.corruption().ptr(), 4) && r.field(g.immune_to().ptr(), 4) && r.field(g.diplomat_level().ptr(), 4) &&
	    r.field(g.spy_level().ptr(), 4) && r.left() >= 4) {
		r.read(g.relation_count().ptr(), 4);
		civ3::direct<civ3::game::biq_government_set_relations>(c, g,
			static_cast<uint32_t>(g.relation_count().get()), 1);
	}
	const uint32_t bytes = static_cast<uint32_t>(g.relation_count().get()) * relation_size;
	if (g.relation_count() && g.relations() && r.left() >= bytes) r.read(g.relations().get(), bytes);
	r.field(g.hurrying().ptr(), 4) && r.field(g.assimilation().ptr(), 4) && r.field(g.draft_limit().ptr(), 4) &&
		r.field(g.military_police_limit().ptr(), 4) && r.field(g.ruler_title_pairs().ptr(), 4) &&
		r.field(g.required_tech().ptr(), 4) && r.field(g.rate_cap().ptr(), 4) && r.field(g.worker_rate().ptr(), 4);
	r.field(g.unknown_1c4().ptr(), 0xc);
	r.field(g.free_units().ptr(), 0x14);
	if (r.field(g.war_weariness().ptr(), 4) && r.field(g.xenophobic().ptr(), 4) && r.left() >= 4)
		r.read(g.force_resettlement().ptr(), 4);
	return r.finish();
}

// resize(count): the array destroyed through its vtable and a new one of
// `count` constructed records, after their count; none for a count of 0 or
// less, or if the allocation fails. The count is stored anyway. Returns what
// the original's path leaves in eax.
civ3::Word civ3::biq::resize_governments(rc::Cpu& c, Scenario s, int32_t count) {
	// The original's eax from its first instruction, fs:[0].
	civ3::Word result = 0xffffffffu;
	if (s.governments())
		result = (*s.governments()).delete_records(c, Government::delete_array);
	s.governments() = nullptr;
	if (count > 0) {
		const uint32_t n = static_cast<uint32_t>(count);
		const civ3::gaddr<uint8_t> block =
			civ3::direct<civ3::crt::operator_new>(c, n * government_record_size + array_header).as<uint8_t>();
		// The original keeps the block in its argument's slot, for its unwind.
		result = block;
		civ3::gaddr<uint8_t> array = nullptr;
		if (block) {
			Bytes(c, block).at<uint32_t>(0) = n;
			array = block + array_header;
			result = civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, array, government_record_size,
			                                                                 static_cast<int32_t>(n),
			                                                                 civ3::code_of<&civ3::game::biq_government_construct>(),
			                                                                 civ3::code_of<&civ3::game::biq_government_destruct>());
		}
		s.governments().set(array.as<Government>());
	}
	s.government_count() = count;
	return result;
}

CIV3_ADAPTER(scenario_resize_governments, civ3::biq::resize_governments);

// The section's reader: the tag and count, the array resized, each record
// read, and the last default and transition governments noted (-1 for no
// transition one).
void civ3::biq::read_governments(rc::Cpu& c, Scenario s, gaddr<CrtFile> file) {
	civ3::storage_t<int32_t> count_storage{};
	// The tag is read into the frame, and the calls are below it; the count
	// goes to the argument's slot.
	constexpr uint32_t depth = 4;

	civ3::storage_t<uint32_t> tag_storage{};
	const civ3::Local<uint32_t> tag = civ3::local_view<uint32_t>(tag_storage);
	const civ3::Local<int32_t> count = civ3::local_view<int32_t>(count_storage);
	direct_at<crt::fread>(c, depth, tag.ptr(), 4u, 1u, file);
	direct_at<crt::fread>(c, depth, count.ptr(), 4u, 1u, file);
	civ3::direct_at<civ3::biq::resize_governments>(c, depth, s,
		count.get());
	s.default_government() = 0;
	s.transition_government() = -1;
	for (int32_t k = 0; k < s.government_count(); ++k) {
		const Government g = s.governments()[static_cast<uint32_t>(k)];
		civ3::direct_at<civ3::biq::government::read>(c, depth, g, file);
		if (g.is_default()) s.default_government() = k;
		if (g.is_transition()) s.transition_government() = k;
	}
}

CIV3_ADAPTER(scenario_read_governments, civ3::biq::read_governments);

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order: the relations' count, then the relations as one
// where the record has both a count and an array, whatever their count. A
// count without an array is written without relations, which the reader
// would then read from the fields after it. Returns fseek's result.
int32_t civ3::biq::government::write(rc::Cpu& c, Government g, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(g.is_default(), g.is_transition(), g.requires_maintenance(), g.unknown_18(), g.tile_penalty(),
	         g.trade_bonus(), g.name(), g.civilopedia(), g.ruler_titles(), g.corruption(), g.immune_to(),
	         g.diplomat_level(), g.spy_level(), g.relation_count());
	if (const uint32_t n = static_cast<uint32_t>(g.relation_count().get()); n && g.relations())
		w.field(g.relations().get().as<int32_t>(), n * relation_size);
	w.fields(g.hurrying(), g.assimilation(), g.draft_limit(), g.military_police_limit(), g.ruler_title_pairs(),
	         g.required_tech(), g.rate_cap(), g.worker_rate(), g.unknown_1c4());
	w.field(g.free_units().ptr(), 0x14);
	w.fields(g.war_weariness(), g.xenophobic(), g.force_resettlement());
	return w.finish();
}

CIV3_ADAPTER(biq_government_write, civ3::biq::government::write);

CIV3_ADAPTER(biq_government_read, civ3::biq::government::read);
