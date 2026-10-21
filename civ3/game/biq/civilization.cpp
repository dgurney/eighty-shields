// The scenario's civilizations, its RACE section (docs/re/bic.md, "BLDG,
// TECH, GOVT, RACE and CTZN"): the record's constructors (its base's and the
// scenario's class), destructor, lists of names, reader and assignment, the
// array's resize and the section's reader, which reads each record into a
// local one and assigns it to the scenario's at the index it names. The code
// is the same in both releases but for the base constructor's scheduling.

#include "civ3/game/scenario.h"
#include "reader.h"

CIV3_HAND_WRITTEN(biq_civilization_base_construct);
CIV3_HAND_WRITTEN(biq_civilization_construct);
CIV3_HAND_WRITTEN(biq_civilization_destruct);
CIV3_HAND_WRITTEN(biq_civilization_set_city_names);
CIV3_HAND_WRITTEN(biq_civilization_set_military_leaders);
CIV3_HAND_WRITTEN(biq_civilization_set_scientific_leaders);
CIV3_HAND_WRITTEN(biq_civilization_read);
CIV3_HAND_WRITTEN(biq_civilization_assign);
CIV3_HAND_WRITTEN(scenario_resize_civilizations);
CIV3_HAND_WRITTEN(eh_vector_constructor_iterator);
CIV3_HAND_WRITTEN(eh_vector_destructor_iterator);

namespace {

using civ3::Holding;
using civ3::Scenario;
using civ3::biq::Civilization;
using rc::Cpu;

constexpr uint32_t record_size = sizeof(civ3::biq::CivilizationLayout);
constexpr uint32_t city_name_size = sizeof(civ3::biq::CityNameLayout);
constexpr uint32_t leader_name_size = sizeof(civ3::biq::LeaderNameLayout);
constexpr uint32_t animation_size = 260;

// A list of names: where its pointer, borrowed flag and count are, and the
// size of a name.
struct List {
	uint32_t names, borrowed, count, name_size;
};
constexpr List city_names{offsetof(civ3::biq::CivilizationLayout, city_names),
                          offsetof(civ3::biq::CivilizationLayout, city_names_borrowed),
                          offsetof(civ3::biq::CivilizationLayout, city_name_count), city_name_size};
constexpr List military_leaders{offsetof(civ3::biq::CivilizationLayout, military_leaders),
                                offsetof(civ3::biq::CivilizationLayout, military_leaders_borrowed),
                                offsetof(civ3::biq::CivilizationLayout, military_leader_count), leader_name_size};
constexpr List scientific_leaders{offsetof(civ3::biq::CivilizationLayout, scientific_leaders),
                                  offsetof(civ3::biq::CivilizationLayout, scientific_leaders_borrowed),
                                  offsetof(civ3::biq::CivilizationLayout, scientific_leader_count), leader_name_size};

uint32_t rd(const Cpu& c, uint32_t self, uint32_t field) { return rc::rd32(c.mem, self + field); }
void wr(Cpu& c, uint32_t self, uint32_t field, uint32_t v) { rc::wr32(c.mem, self + field, v); }

// set_<list>(count, allocate): the list freed (unless borrowed) and one of
// `count` names allocated, uninitialised; without `allocate` none, and the
// record borrows it. Returns the new list, or the count.
uint32_t set_list(Cpu& c, const List& l) {
	const uint32_t self = c.ecx, count = A(0), allocate = A(1) & 0xFF;
	const Holding esi(c, &Cpu::esi, self);
	if (const uint32_t old = rd(c, self, l.names)) {
		c.ecx = rd(c, self, l.borrowed);
		if (!c.ecx) civ3::call_at(c, 4, civ3_operator_delete, {old});
	}
	wr(c, self, l.names, 0);
	wr(c, self, l.count, count);
	if (!count) return count;
	c.ecx = (c.ecx & ~0xFFu) | allocate;
	if (!allocate) {
		wr(c, self, l.borrowed, 1);
		return count;
	}
	const uint32_t names = civ3::call_at(c, 4, civ3_operator_new, {count * l.name_size});
	wr(c, self, l.names, names);
	wr(c, self, l.borrowed, 0);
	return names;
}

// The reader's list: its count, the old list freed and a new one allocated
// for it, as the setter's inline copy does, with ebp at the count. The count
// is kept at `kept` too, where the original keeps it.
void read_list_count(Cpu& c, const civ3::biq::FieldReader& r, uint32_t self, const List& l, uint32_t kept) {
	c.ebp = self + l.count;
	r.read(c.ebp, 4);
	const uint32_t count = rd(c, self, l.count);
	rc::wr32(c.mem, kept, count);
	if (const uint32_t old = rd(c, self, l.names); old && !rd(c, self, l.borrowed))
		civ3::call_at(c, 0x14, civ3_operator_delete, {old});
	wr(c, self, l.names, 0);
	wr(c, self, l.count, rc::rd32(c.mem, kept));
	if (const uint32_t n = rc::rd32(c.mem, kept)) {
		wr(c, self, l.names, civ3::call_at(c, 0x14, civ3_operator_new, {n * l.name_size}));
		wr(c, self, l.borrowed, 0);
	}
}

// The list's names, if they are allocated and all fit.
void read_list(const civ3::biq::FieldReader& r, const Cpu& c, uint32_t self, const List& l) {
	const uint32_t count = rd(c, self, l.count), names = rd(c, self, l.names), bytes = count * l.name_size;
	if (count && names && r.left() >= bytes) r.read(names, bytes);
}

// The assignment's list: the source's shared if the source borrows it,
// otherwise copied into one of the record's own. esi and edi are left as
// the original's copy leaves them.
void assign_list(Cpu& c, uint32_t self, uint32_t src, const List& l, bool last) {
	const uint32_t count = rd(c, src, l.count);
	c.esi = count;
	const uint32_t old = rd(c, self, l.names);
	if (old && !rd(c, self, l.borrowed)) civ3::call_at(c, 0x14, civ3_operator_delete, {old});
	wr(c, self, l.names, 0);
	wr(c, self, l.count, count);
	if (rd(c, src, l.borrowed)) {
		if (count) wr(c, self, l.borrowed, 1);
		wr(c, self, l.names, rd(c, src, l.names));
		return;
	}
	if (count) {
		wr(c, self, l.names, civ3::call_at(c, 0x14, civ3_operator_new, {count * l.name_size}));
		wr(c, self, l.borrowed, 0);
	}
	if (const uint32_t n = rd(c, self, l.count)) {
		const uint32_t from = rd(c, src, l.names), to = rd(c, self, l.names);
		civ3::copy_forward(c, to, from, n * l.name_size);
		c.esi = from + n * l.name_size;
		// The last copy leaves edi past it; the others clear it.
		c.edi = last ? to + n * l.name_size : 0;
	}
}

} // namespace

// The base class's constructor: no names or lists, no culture group,
// governments, techs or king unit, a neutral aggression through clamp_int,
// and the governor's default settings. The flavours and format are left as
// they are.
CIV3_THISCALL(biq_civilization_base_construct, 0) {
	const Civilization r(c, c.ecx);
	const Holding esi(c, &Cpu::esi, r.addr), ebx(c, &Cpu::ebx, 0), ebp(c, &Cpu::ebp, c.ebp),
		edi(c, &Cpu::edi, c.edi);
	r.vtable() = civ3::globals::civilization_base_vtable;
	r.city_names_borrowed() = 0;
	r.military_leaders_borrowed() = 0;
	r.scientific_leaders_borrowed() = 0;
	r.unread() = 0;
	r.diplomacy_text() = -1;
	r.city_names() = nullptr;
	r.military_leaders() = nullptr;
	r.scientific_leaders() = nullptr;
	// The calls' arguments pile up on the stack, six of them.
	const uint32_t empty = civ3::globals::ansi_empty;
	civ3::biq::copy_text(c, 0x10, r.leader_name().addr, empty, 0x1f);
	r.leader_name().bytes()[0x1f] = 0;
	civ3::biq::copy_text(c, 0x1c, r.leader_title().addr, empty, 0x17);
	r.leader_title().bytes()[0x17] = 0;
	civ3::biq::copy_text(c, 0x28, r.civilopedia().addr, empty, 0x1f);
	r.civilopedia().bytes()[0x1f] = 0;
	civ3::biq::copy_text(c, 0x34, r.adjective().addr, empty, 0x27);
	r.adjective().bytes()[0x27] = 0;
	civ3::biq::copy_text(c, 0x40, r.name().addr, empty, 0x27);
	r.name().bytes()[0x27] = 0;
	civ3::biq::copy_text(c, 0x4c, r.noun().addr, empty, 0x27);
	r.noun().bytes()[0x27] = 0;
	for (uint32_t k = 0; k < 4; ++k) {
		// ebp counts the eras down; edi points at the forward one's NUL.
		c.ebp = 4 - k;
		c.edi = r.forward_animations()[k].addr + animation_size - 1;
		civ3::biq::copy_text(c, 0x10, r.forward_animations()[k].addr, empty, animation_size - 1);
		civ3::biq::copy_text(c, 0x1c, r.reverse_animations()[k].addr, empty, animation_size - 1);
		r.forward_animations()[k].bytes()[animation_size - 1] = 0;
		r.reverse_animations()[k].bytes()[animation_size - 1] = 0;
	}
	c.ebp = 0;
	c.edi = 0xFFFFFFFFu;
	r.culture_group() = -1;
	r.leader_gender() = 0;
	r.gender() = 0;
	r.aggression() = static_cast<int32_t>(civ3::call_at(c, 0x10, civ3_clamp_int, {0, static_cast<uint32_t>(-2), 2}));
	r.id() = 0;
	r.shunned_government() = -1;
	r.favourite_government() = -1;
	// The lists' setters, inline, with nothing to free: the lists are null.
	r.city_names() = nullptr;
	r.city_name_count() = 0;
	r.military_leaders() = nullptr;
	r.military_leader_count() = 0;
	r.scientific_leaders() = nullptr;
	r.scientific_leader_count() = 0;
	r.default_colour() = 0;
	r.unique_colour() = 0;
	for (uint32_t k = 0; k < 4; ++k) r.free_techs()[k] = -1;
	r.king_unit() = -1;
	r.traits() = 0;
	r.governor_settings() = 0x11;
	r.build_never() = 0;
	r.build_often() = 0;
	r.plurality() = 0;
	c.edx = 0xFFFFFFFFu;
	return r.addr;
}

// The constructor of the scenario's class: the base's, then its vtable.
CIV3_THISCALL(biq_civilization_construct, 0) {
	const Civilization r(c, c.ecx);
	const Holding esi(c, &Cpu::esi, r.addr);
	civ3::method_at(c, 4, civ3_biq_civilization_base_construct, r.addr);
	r.vtable() = civ3::globals::civilization_vtable;
	return r.addr;
}

// The destructor, the base's: its vtable, and the lists freed.
CIV3_THISCALL(biq_civilization_destruct, 0) {
	const Civilization r(c, c.ecx);
	const Holding esi(c, &Cpu::esi, r.addr);
	r.vtable() = civ3::globals::civilization_base_vtable;
	civ3::method_at(c, 4, civ3_biq_civilization_set_city_names, r.addr, {0, 1});
	civ3::method_at(c, 4, civ3_biq_civilization_set_military_leaders, r.addr, {0, 1});
	return civ3::method_at(c, 4, civ3_biq_civilization_set_scientific_leaders, r.addr, {0, 1});
}

CIV3_THISCALL(biq_civilization_set_city_names, 2) { return set_list(c, city_names); }
CIV3_THISCALL(biq_civilization_set_military_leaders, 2) { return set_list(c, military_leaders); }
CIV3_THISCALL(biq_civilization_set_scientific_leaders, 2) { return set_list(c, scientific_leaders); }

// read(file): the record, whose lists it allocates as it reads their counts
// (a list that does not fit whole is not read, and what is left is read as
// the fields after it, as in the original), a format of 0 converted (its
// flavours were in bits 8 to 14 of the traits), and the rest skipped. A
// format that is not read is 0. Returns fseek's result.
CIV3_THISCALL(biq_civilization_read, 1) {
	const Civilization r(c, c.ecx);
	const uint32_t file = A(0), arg = c.esp + 4, local = c.esp - 4;
	const Holding ebx(c, &Cpu::ebx, file), edi(c, &Cpu::edi, r.addr), esi(c, &Cpu::esi, r.unread().addr),
		ebp(c, &Cpu::ebp, c.ebp);
	const civ3::biq::FieldReader f(c, 0x14, file, r.unread().addr);
	f.length();
	// The original keeps the lists' counts in its argument's slot, and the
	// last's in the slot its `push ecx` reserves.
	if (f.left() >= 4) read_list_count(c, f, r.addr, city_names, arg);
	read_list(f, c, r.addr, city_names);
	if (f.left() >= 4) read_list_count(c, f, r.addr, military_leaders, arg);
	read_list(f, c, r.addr, military_leaders);
	f.field(r.leader_name().addr, 0x20);
	f.field(r.leader_title().addr, 0x18);
	f.field(r.civilopedia().addr, 0x20);
	f.field(r.adjective().addr, 0x28) && f.field(r.name().addr, 0x28) && f.field(r.noun().addr, 0x28);
	f.field(r.forward_animations().addr, 4 * animation_size) &&
		f.field(r.reverse_animations().addr, 4 * animation_size);
	f.field(r.culture_group().addr, 4) && f.field(r.leader_gender().addr, 4) && f.field(r.gender().addr, 4) &&
		f.field(r.aggression().addr, 4) && f.field(r.id().addr, 4) && f.field(r.shunned_government().addr, 4) &&
		f.field(r.favourite_government().addr, 4) && f.field(r.default_colour().addr, 4) &&
		f.field(r.unique_colour().addr, 4);
	f.field(r.free_techs().addr, 0x10);
	const bool format = f.field(r.traits().addr, 4) && f.field(r.governor_settings().addr, 4) &&
		f.field(r.build_never().addr, 4) && f.field(r.build_often().addr, 4) && f.field(r.plurality().addr, 4) &&
		f.field(r.king_unit().addr, 4) && f.field(r.flavours().addr, 4) && f.left() >= 4;
	rc::wr32(c.mem, arg, r.format().addr);
	if (format) f.read(r.format().addr, 4);
	else r.format() = 0;
	if (f.field(r.diplomacy_text().addr, 4) && f.left() >= 4)
		read_list_count(c, f, r.addr, scientific_leaders, local);
	read_list(f, c, r.addr, scientific_leaders);
	if (r.format() == 0) {
		const uint32_t traits = r.traits();
		if (traits & Civilization::old_flavours) {
			// The original's loop leaves the last bit it made in ebp.
			for (uint32_t bit = 8; bit <= 14; ++bit) {
				c.ebp = 1u << bit;
				if (traits & c.ebp) {
					c.ebp = 1u << (bit - 8);
					r.flavours() |= c.ebp;
				}
			}
			r.traits() = traits & ~Civilization::old_flavours;
		}
		r.format() = Civilization::current_format;
	}
	return f.skip();
}

// assign(src): src's fields, its texts through its name getters (virtual), its
// free techs through get_free_tech, its aggression clamped; each list
// shared if src borrows it, else copied. Returns the record.
CIV3_THISCALL(biq_civilization_assign, 1) {
	constexpr uint32_t depth = 0x14;
	const Civilization r(c, c.ecx);
	const Civilization src(c, A(0));
	const uint32_t arg = c.esp + 4, local = c.esp - 4;
	const Holding ebx(c, &Cpu::ebx, src.addr), ebp(c, &Cpu::ebp, r.addr), esi(c, &Cpu::esi, c.esi),
		edi(c, &Cpu::edi, 0);
	r.unread() = src.unread().get();
	assign_list(c, r.addr, src.addr, city_names, false);
	assign_list(c, r.addr, src.addr, military_leaders, false);
	assign_list(c, r.addr, src.addr, scientific_leaders, true);
	const auto text = [&](uint32_t slot, uint32_t field, uint32_t n) {
		const uint32_t from = civ3::virtual_at(c, depth, src.addr, slot);
		civ3::biq::copy_text(c, depth, field, from, n);
	};
	text(Civilization::get_leader_name, r.leader_name().addr, 0x1f);
	r.leader_name().bytes()[0x1f] = 0;
	text(Civilization::get_leader_title, r.leader_title().addr, 0x17);
	r.leader_title().bytes()[0x17] = 0;
	// The civilopedia's key is copied directly, its arguments on top of the
	// title's.
	civ3::biq::copy_text(c, depth + 0xc, r.civilopedia().addr, src.civilopedia().addr, 0x1f);
	r.civilopedia().bytes()[0x1f] = 0;
	text(Civilization::get_adjective, r.adjective().addr, 0x27);
	r.adjective().bytes()[0x27] = 0;
	text(Civilization::get_name, r.name().addr, 0x27);
	r.name().bytes()[0x27] = 0;
	text(Civilization::get_noun, r.noun().addr, 0x27);
	r.noun().bytes()[0x27] = 0;
	// The animations: edi is src's distance from the record, esi the
	// forward one; the reverse one's source is in the argument's slot and
	// the count down in the `push ecx` slot.
	c.edi = src.addr - r.addr;
	for (uint32_t k = 0; k < 4; ++k) {
		rc::wr32(c.mem, arg, src.reverse_animations()[k].addr);
		rc::wr32(c.mem, local, 4 - k);
		c.esi = r.forward_animations()[k].addr;
		civ3::biq::copy_text(c, depth, c.esi, src.forward_animations()[k].addr, animation_size - 1);
		r.forward_animations()[k].bytes()[animation_size - 1] = 0;
		civ3::biq::copy_text(c, depth + 0xc, r.reverse_animations()[k].addr, src.reverse_animations()[k].addr,
		                     animation_size - 1);
		r.reverse_animations()[k].bytes()[animation_size - 1] = 0;
	}
	rc::wr32(c.mem, arg, src.reverse_animations()[3].addr + animation_size);
	rc::wr32(c.mem, local, 0);
	c.esi = r.reverse_animations().addr;
	r.culture_group() = src.culture_group().get();
	r.leader_gender() = src.leader_gender().get();
	r.gender() = src.gender().get();
	r.aggression() = static_cast<int32_t>(civ3::call_at(c, depth, civ3_clamp_int,
	                                                    {static_cast<uint32_t>(src.aggression().get()),
	                                                     static_cast<uint32_t>(-2), 2}));
	r.id() = src.id().get();
	r.shunned_government() = src.shunned_government().get();
	r.favourite_government() = src.favourite_government().get();
	r.default_colour() = src.default_colour().get();
	r.unique_colour() = src.unique_colour().get();
	for (uint32_t k = 0; k < 4; ++k) {
		c.esi = k;
		c.edi = r.free_techs()[k].addr;
		r.free_techs()[k] = static_cast<int32_t>(civ3::virtual_at(c, depth, src.addr, Civilization::get_free_tech, {k}));
	}
	r.traits() = src.traits().get();
	r.governor_settings() = src.governor_settings().get();
	r.build_never() = src.build_never().get();
	r.build_often() = src.build_often().get();
	r.plurality() = src.plurality().get();
	r.king_unit() = src.king_unit().get();
	r.flavours() = src.flavours().get();
	r.format() = src.format().get();
	r.diplomacy_text() = src.diplomacy_text().get();
	c.ecx = static_cast<uint32_t>(src.format().get());
	c.edx = static_cast<uint32_t>(src.diplomacy_text().get());
	return r.addr;
}

// resize(count): the array destroyed and a new one of `count` constructed
// records, after their count; none for a count of 0 or less, or if the
// allocation fails. The count is stored anyway. Returns what the original's
// path leaves in eax.
CIV3_THISCALL(scenario_resize_civilizations, 1) {
	constexpr uint32_t depth = 0x18;
	const Scenario s(c, c.ecx);
	const int32_t count = static_cast<int32_t>(A(0));
	const civ3::Registration registration(c, c.esp - 0xc, civ3::entries::scenario_resize_civilizations_unwind);
	const Holding ebx(c, &Cpu::ebx, s.addr), edi(c, &Cpu::edi, 0), esi(c, &Cpu::esi, c.esi);
	uint32_t result = s.civilizations().get();
	if (const uint32_t array = result) {
		c.esi = array - 4;
		civ3::call_at(c, depth, civ3_eh_vector_destructor_iterator,
		              {array, record_size, rc::rd32(c.mem, array - 4), civ3::entries::biq_civilization_destruct});
		result = civ3::call_at(c, depth, civ3_operator_delete, {array - 4});
	}
	c.esi = static_cast<uint32_t>(count);
	s.civilizations() = nullptr;
	if (count > 0) {
		const uint32_t n = static_cast<uint32_t>(count);
		const uint32_t block = civ3::call_at(c, depth, civ3_operator_new, {n * record_size + 4});
		// The original keeps the block in its argument's slot, for its unwind.
		rc::wr32(c.mem, c.esp + 4, block);
		registration.state(0);
		result = block;
		uint32_t array = 0;
		if (block) {
			rc::wr32(c.mem, block, n);
			array = block + 4;
			c.edi = array;
			result = civ3::call_at(c, depth, civ3_eh_vector_constructor_iterator,
			                       {array, record_size, n, civ3::entries::biq_civilization_construct,
			                        civ3::entries::biq_civilization_destruct});
		}
		s.civilizations().set(array);
	}
	s.civilization_count() = count;
	// What the original's unlinking of its registration leaves in ecx.
	c.ecx = rc::rd32(c.mem, c.esp - 0xc);
	return result;
}

// The section's reader(file): a local record of the base class, the tag and
// count, the array resized to at most 32 records (inline, as the resize
// does), and each of the file's records read into the local one, which
// keeps what a record lacks from the one before. Each of the first 32 is
// assigned to the scenario's record at its id, or 0 for an id above the
// count (one equal to it is past the array, as in the original). Then the
// local one's lists freed. Returns the last setter's result.
CIV3_THISCALL(scenario_read_civilizations, 1) {
	constexpr uint32_t depth = 0x998;
	const Scenario s(c, c.ecx);
	const uint32_t file = A(0), local = c.esp - 0x980, tag = c.esp - 0x988, count_at = c.esp - 0x98c,
		block_at = c.esp - 0x984;
	const civ3::Registration registration(c, c.esp - 0xc, civ3::entries::scenario_read_civilizations_unwind);
	const Holding edi(c, &Cpu::edi, s.addr), ebx(c, &Cpu::ebx, c.ebx), esi(c, &Cpu::esi, c.esi);
	const Civilization temp(c, local);
	civ3::method_at(c, depth, civ3_biq_civilization_base_construct, local);
	c.ebx = file;
	registration.state(0);
	// The two reads' arguments pile up.
	civ3::call_at(c, depth, civ3_fread, {tag, 4, 1, file});
	civ3::call_at(c, depth + 0x10, civ3_fread, {count_at, 4, 1, file});
	const int32_t count = static_cast<int32_t>(rc::rd32(c.mem, count_at));
	const int32_t n = count < Civilization::most ? count : Civilization::most;
	c.esi = static_cast<uint32_t>(n);
	{
		// The resize, inline, with ebp saved.
		const Holding ebp(c, &Cpu::ebp, c.ebp);
		if (const uint32_t array = s.civilizations().get()) {
			c.ebp = array - 4;
			civ3::call_at(c, depth + 4, civ3_eh_vector_destructor_iterator,
			              {array, record_size, rc::rd32(c.mem, array - 4), civ3::entries::biq_civilization_destruct});
			civ3::call_at(c, depth + 4, civ3_operator_delete, {array - 4});
		}
		c.ebp = 0;
		s.civilizations() = nullptr;
		if (n > 0) {
			const uint32_t size = static_cast<uint32_t>(n) * record_size + 4;
			const uint32_t block = civ3::call_at(c, depth + 4, civ3_operator_new, {size});
			rc::wr32(c.mem, block_at, block);
			rc::wr8(c.mem, c.esp - 4, 1);
			if (block) {
				rc::wr32(c.mem, block, static_cast<uint32_t>(n));
				c.ebp = block + 4;
				civ3::call_at(c, depth + 4, civ3_eh_vector_constructor_iterator,
				              {c.ebp, record_size, static_cast<uint32_t>(n),
				               civ3::entries::biq_civilization_construct, civ3::entries::biq_civilization_destruct});
			}
			rc::wr8(c.mem, c.esp - 4, 0);
			s.civilizations().set(c.ebp);
		}
		s.civilization_count() = n;
	}
	for (int32_t k = 0; k < count; ++k) {
		c.esi = static_cast<uint32_t>(k);
		civ3::method_at(c, depth, civ3_biq_civilization_read, local, {file});
		if (k >= Civilization::most) continue;
		const int32_t id = temp.id();
		const uint32_t index = id > s.civilization_count() ? 0 : static_cast<uint32_t>(id);
		civ3::method_at(c, depth, civ3_biq_civilization_assign, s.civilizations()[index].addr, {local});
	}
	registration.state(0xFFFFFFFFu);
	temp.vtable() = civ3::globals::civilization_base_vtable;
	civ3::method_at(c, depth, civ3_biq_civilization_set_city_names, local, {0, 1});
	civ3::method_at(c, depth, civ3_biq_civilization_set_military_leaders, local, {0, 1});
	const uint32_t result = civ3::method_at(c, depth, civ3_biq_civilization_set_scientific_leaders, local, {0, 1});
	// What the original's unlinking of its registration leaves in ecx.
	c.ecx = rc::rd32(c.mem, c.esp - 0xc);
	return result;
}
