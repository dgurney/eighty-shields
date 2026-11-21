// The scenario's civilizations, its RACE section: the record's constructors
// (its base's and the scenario's class), destructor, lists of names, reader,
// assignment and write, the array's resize and the section's reader, which
// reads each record into a local one and assigns it to the scenario's at the
// index it names.

#include "civ3/crt/runtime.h"
#include "civ3/game/scenario.h"
#include "records.h"
#include "civ3/game/biq/section_readers.h"
#include "civ3/game/biq/writer.h"

CIV3_HAND_WRITTEN(biq_civilization_base_construct);
CIV3_HAND_WRITTEN(biq_civilization_construct);
CIV3_HAND_WRITTEN(biq_civilization_destruct);
CIV3_HAND_WRITTEN(biq_civilization_set_city_names);
CIV3_HAND_WRITTEN(biq_civilization_set_military_leaders);
CIV3_HAND_WRITTEN(biq_civilization_set_scientific_leaders);
CIV3_HAND_WRITTEN(biq_civilization_read);
CIV3_HAND_WRITTEN(biq_civilization_assign);
CIV3_HAND_WRITTEN(scenario_resize_civilizations);

namespace {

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
	if (const uint32_t old = rd(c, self, l.names); old && !rd(c, self, l.borrowed))
		civ3::direct<civ3::crt::operator_delete>(c, old);
	wr(c, self, l.names, 0);
	wr(c, self, l.count, count);
	if (!count) return count;
	if (!allocate) {
		wr(c, self, l.borrowed, 1);
		return count;
	}
	const uint32_t names = civ3::direct<civ3::crt::operator_new>(c, count * l.name_size).addr;
	wr(c, self, l.names, names);
	wr(c, self, l.borrowed, 0);
	return names;
}

// The reader's list: its count, the old list freed and a new one allocated
// for it, as the setter's inline copy does. The count is kept at `kept` too
// (with `kept` not 0), the argument's slot, where the original keeps it.
void read_list_count(Cpu& c, civ3::biq::RecordReader& r, uint32_t self, const List& l, uint32_t kept) {
	r.read(self + l.count, 4);
	const uint32_t count = rd(c, self, l.count);
	if (kept) rc::wr32(c.mem, kept, count);
	if (const uint32_t old = rd(c, self, l.names); old && !rd(c, self, l.borrowed))
		civ3::direct<civ3::crt::operator_delete>(c, old);
	wr(c, self, l.names, 0);
	wr(c, self, l.count, count);
	if (const uint32_t n = count) {
		wr(c, self, l.names, civ3::direct<civ3::crt::operator_new>(c, n * l.name_size).addr);
		wr(c, self, l.borrowed, 0);
	}
}

// The list's names, if they are allocated and all fit.
void read_list(civ3::biq::RecordReader& r, const Cpu& c, uint32_t self, const List& l) {
	const uint32_t count = rd(c, self, l.count), names = rd(c, self, l.names), bytes = count * l.name_size;
	if (count && names && r.left() >= bytes) r.read(names, bytes);
}

// The write's list: its count, then its names as one where the record has
// both a count and names, whatever the count. A count without names is
// written without them, which the reader would then read from the fields
// after it.
void write_list(civ3::biq::RecordWriter& w, const Cpu& c, uint32_t self, const List& l) {
	w.field(self + l.count, 4);
	const uint32_t count = rd(c, self, l.count), names = rd(c, self, l.names);
	if (count && names) w.field(names, count * l.name_size);
}

// The assignment's list: the source's shared if the source borrows it,
// otherwise copied into one of the record's own.
void assign_list(Cpu& c, uint32_t self, uint32_t src, const List& l) {
	const uint32_t count = rd(c, src, l.count);
	const uint32_t old = rd(c, self, l.names);
	if (old && !rd(c, self, l.borrowed)) civ3::direct<civ3::crt::operator_delete>(c, old);
	wr(c, self, l.names, 0);
	wr(c, self, l.count, count);
	if (rd(c, src, l.borrowed)) {
		if (count) wr(c, self, l.borrowed, 1);
		wr(c, self, l.names, rd(c, src, l.names));
		return;
	}
	if (count) {
		wr(c, self, l.names, civ3::direct<civ3::crt::operator_new>(c, count * l.name_size).addr);
		wr(c, self, l.borrowed, 0);
	}
	if (const uint32_t n = rd(c, self, l.count))
		civ3::copy_forward(c, rd(c, self, l.names), rd(c, src, l.names), n * l.name_size);
}

} // namespace

// The base class's constructor: no names or lists, no culture group,
// governments, techs or king unit, a neutral aggression through clamp_int,
// and the governor's default settings. The flavours and format are left as
// they are.
CIV3_THISCALL(biq_civilization_base_construct, 0) {
	const Civilization r(c, c.ecx);
	r.vtable() = civ3::globals::civilization_base_vtable;
	r.city_names_borrowed() = 0;
	r.military_leaders_borrowed() = 0;
	r.scientific_leaders_borrowed() = 0;
	r.unread() = 0;
	r.diplomacy_text() = -1;
	r.city_names() = nullptr;
	r.military_leaders() = nullptr;
	r.scientific_leaders() = nullptr;
	const uint32_t empty = civ3::globals::ansi_empty;
	r.leader_name() = civ3::ptr(c, empty);
	r.leader_title() = civ3::ptr(c, empty);
	r.civilopedia() = civ3::ptr(c, empty);
	r.adjective() = civ3::ptr(c, empty);
	r.name() = civ3::ptr(c, empty);
	r.noun() = civ3::ptr(c, empty);
	for (uint32_t k = 0; k < 4; ++k) {
		r.forward_animations()[k] = civ3::ptr(c, empty);
		r.reverse_animations()[k] = civ3::ptr(c, empty);
	}
	r.culture_group() = -1;
	r.leader_gender() = 0;
	r.gender() = 0;
	r.aggression() = static_cast<int32_t>(civ3::call(c, civ3_clamp_int, {0, static_cast<uint32_t>(-2), 2}));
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
	return r.addr;
}

// The constructor of the scenario's class: the base's, then its vtable.
CIV3_THISCALL(biq_civilization_construct, 0) {
	const Civilization r(c, c.ecx);
	civ3::call_method(c, civ3_biq_civilization_base_construct, r.addr);
	r.vtable() = civ3::globals::civilization_vtable;
	return r.addr;
}

// The destructor, the base's: its vtable, and the lists freed.
CIV3_THISCALL(biq_civilization_destruct, 0) {
	const Civilization r(c, c.ecx);
	r.vtable() = civ3::globals::civilization_base_vtable;
	civ3::call_method(c, civ3_biq_civilization_set_city_names, r.addr, {0, 1});
	civ3::call_method(c, civ3_biq_civilization_set_military_leaders, r.addr, {0, 1});
	return civ3::call_method(c, civ3_biq_civilization_set_scientific_leaders, r.addr, {0, 1});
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
	const uint32_t file = A(0), arg = c.esp + 4;
	civ3::biq::RecordReader f(c, file, r.unread().addr);
	f.read_length();
	// The original keeps the first lists' counts in its argument's slot.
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
		read_list_count(c, f, r.addr, scientific_leaders, 0);
	read_list(f, c, r.addr, scientific_leaders);
	if (r.format() == 0) {
		const uint32_t traits = r.traits();
		if (traits & Civilization::old_flavours) {
			for (uint32_t bit = 8; bit <= 14; ++bit)
				if (traits & 1u << bit) r.flavours() |= 1u << (bit - 8);
			r.traits() = traits & ~Civilization::old_flavours;
		}
		r.format() = Civilization::current_format;
	}
	return f.finish();
}

// assign(src): src's fields, its texts through its name getters (virtual), its
// free techs through get_free_tech, its aggression clamped; each list
// shared if src borrows it, else copied. Returns the record.
CIV3_THISCALL(biq_civilization_assign, 1) {
	const Civilization r(c, c.ecx);
	const Civilization src(c, A(0));
	const uint32_t arg = c.esp + 4;
	r.unread() = src.unread().get();
	assign_list(c, r.addr, src.addr, city_names);
	assign_list(c, r.addr, src.addr, military_leaders);
	assign_list(c, r.addr, src.addr, scientific_leaders);
	// The texts from src's getters, but for the civilopedia's key, which is
	// copied directly.
	const auto text = [&](uint32_t slot) { return civ3::ptr(c, civ3::call_virtual(c, src.addr, slot)); };
	r.leader_name() = text(Civilization::get_leader_name);
	r.leader_title() = text(Civilization::get_leader_title);
	r.civilopedia() = civ3::ptr(c, src.civilopedia().addr);
	r.adjective() = text(Civilization::get_adjective);
	r.name() = text(Civilization::get_name);
	r.noun() = text(Civilization::get_noun);
	// The animations; the original keeps the reverse ones' source in its
	// argument's slot, which it leaves past the last.
	for (uint32_t k = 0; k < 4; ++k) {
		r.forward_animations()[k] = civ3::ptr(c, src.forward_animations()[k].addr);
		r.reverse_animations()[k] = civ3::ptr(c, src.reverse_animations()[k].addr);
	}
	rc::wr32(c.mem, arg, src.reverse_animations()[3].addr + animation_size);
	r.culture_group() = src.culture_group().get();
	r.leader_gender() = src.leader_gender().get();
	r.gender() = src.gender().get();
	r.aggression() = civ3::biq::clamped(c, src.aggression(), -2, 2);
	r.id() = src.id().get();
	r.shunned_government() = src.shunned_government().get();
	r.favourite_government() = src.favourite_government().get();
	r.default_colour() = src.default_colour().get();
	r.unique_colour() = src.unique_colour().get();
	for (uint32_t k = 0; k < 4; ++k)
		r.free_techs()[k] = static_cast<int32_t>(civ3::call_virtual(c, src.addr, Civilization::get_free_tech, {k}));
	r.traits() = src.traits().get();
	r.governor_settings() = src.governor_settings().get();
	r.build_never() = src.build_never().get();
	r.build_often() = src.build_often().get();
	r.plurality() = src.plurality().get();
	r.king_unit() = src.king_unit().get();
	r.flavours() = src.flavours().get();
	r.format() = src.format().get();
	r.diplomacy_text() = src.diplomacy_text().get();
	return r.addr;
}

// resize(count): the array destroyed and a new one of `count` constructed
// records, after their count; none for a count of 0 or less, or if the
// allocation fails. The count is stored anyway. Returns what the original's
// path leaves in eax.
CIV3_THISCALL(scenario_resize_civilizations, 1) {
	const Scenario s(c, c.ecx);
	return civ3::biq::resize_array(c, s.civilizations().addr, s.civilization_count().addr,
	                               static_cast<int32_t>(A(0)), record_size, civ3::entries::biq_civilization_construct,
	                               civ3::entries::biq_civilization_destruct);
}

// The section's reader: a local record of the base class, the tag and
// count, the array resized to at most 32 records (inline, as the resize
// does), and each of the file's records read into the local one, which keeps
// what a record lacks from the one before. Each of the first 32 is assigned
// to the scenario's record at its id, or 0 for an id above the count (one
// equal to it is past the array, as in the original). Then the local one's
// lists freed.
void civ3::biq::read_civilizations(rc::Cpu& c, Scenario s, gaddr<CrtFile> file) {
	// The local record, the tag and the count, which fread fills, are in the
	// frame, and the calls are below them.
	constexpr uint32_t depth = 0x98c;
	const uint32_t local = c.esp - 0x980, tag = c.esp - 0x988, count_at = c.esp - depth;
	const Civilization temp(c, local);
	method_at(c, depth, civ3_biq_civilization_base_construct, local);
	direct_at<crt::fread>(c, depth, tag, 4u, 1u, file);
	direct_at<crt::fread>(c, depth, count_at, 4u, 1u, file);
	const int32_t count = static_cast<int32_t>(rc::rd32(c.mem, count_at));
	const int32_t n = count < Civilization::most ? count : Civilization::most;
	// The resize, inline.
	if (const uint32_t array = s.civilizations().get()) {
		direct_at<crt::eh_vector_destructor_iterator>(c, depth, array, record_size, rc::rd32(c.mem, array - 4),
		                                              entries::biq_civilization_destruct);
		direct_at<crt::operator_delete>(c, depth, array - 4);
	}
	s.civilizations() = nullptr;
	if (n > 0) {
		const uint32_t size = static_cast<uint32_t>(n) * record_size + 4;
		const uint32_t block = direct_at<crt::operator_new>(c, depth, size).addr;
		uint32_t array = 0;
		if (block) {
			rc::wr32(c.mem, block, static_cast<uint32_t>(n));
			array = block + 4;
			direct_at<crt::eh_vector_constructor_iterator>(c, depth, array, record_size, static_cast<uint32_t>(n),
			                                               entries::biq_civilization_construct,
			                                               entries::biq_civilization_destruct);
		}
		s.civilizations().set(array);
	}
	s.civilization_count() = n;
	for (int32_t k = 0; k < count; ++k) {
		method_at(c, depth, civ3_biq_civilization_read, local, {file.addr});
		if (k >= Civilization::most) continue;
		const int32_t id = temp.id();
		const uint32_t index = id > s.civilization_count() ? 0 : static_cast<uint32_t>(id);
		method_at(c, depth, civ3_biq_civilization_assign, s.civilizations()[index].addr, {local});
	}
	temp.vtable() = globals::civilization_base_vtable;
	method_at(c, depth, civ3_biq_civilization_set_city_names, local, {0, 1});
	method_at(c, depth, civ3_biq_civilization_set_military_leaders, local, {0, 1});
	method_at(c, depth, civ3_biq_civilization_set_scientific_leaders, local, {0, 1});
}

CIV3_ADAPTER(scenario_read_civilizations, civ3::biq::read_civilizations);

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order, each list's names after its count. Returns fseek's
// result.
int32_t civ3::biq::civilization::write(rc::Cpu& c, Civilization r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	write_list(w, c, r.addr, city_names);
	write_list(w, c, r.addr, military_leaders);
	w.fields(r.leader_name(), r.leader_title(), r.civilopedia(), r.adjective(), r.name(), r.noun(),
	         r.forward_animations(), r.reverse_animations(), r.culture_group(), r.leader_gender(), r.gender(),
	         r.aggression(), r.id(), r.shunned_government(), r.favourite_government(), r.default_colour(),
	         r.unique_colour(), r.free_techs(), r.traits(), r.governor_settings(), r.build_never(), r.build_often(),
	         r.plurality(), r.king_unit(), r.flavours(), r.format(), r.diplomacy_text());
	write_list(w, c, r.addr, scientific_leaders);
	return w.finish();
}

CIV3_ADAPTER(biq_civilization_write, civ3::biq::civilization::write);

// The vtables' name getters (Civilization::Slot). The base class's
// adjective is the scenario's class's too; the scenario's class's others
// set the text's gender and plurality for the name they give: the
// civilization's for its name and noun, the leader's, singular, for the
// leader's name and title.
namespace {

uint32_t grammar(rc::Cpu& c, int32_t gender, int32_t plural, uint32_t text) {
	rc::wr32(c.mem, civ3::globals::text_param_default_plural, static_cast<uint32_t>(plural));
	rc::wr32(c.mem, civ3::globals::text_param_default_gender, static_cast<uint32_t>(gender));
	return text;
}

} // namespace

CIV3_THISCALL(civilization_get_name, 0) {
	const civ3::biq::Civilization r(c, c.ecx);
	return grammar(c, r.gender(), r.plurality(), r.name().addr);
}
CIV3_THISCALL(civilization_get_leader_name, 0) {
	const civ3::biq::Civilization r(c, c.ecx);
	return grammar(c, r.leader_gender(), 0, r.leader_name().addr);
}
CIV3_THISCALL(civilization_get_leader_title, 0) {
	const civ3::biq::Civilization r(c, c.ecx);
	return grammar(c, r.leader_gender(), 0, r.leader_title().addr);
}
CIV3_THISCALL(civilization_get_noun, 0) {
	const civ3::biq::Civilization r(c, c.ecx);
	return grammar(c, r.gender(), r.plurality(), r.noun().addr);
}

// Its slots has_trait (the trait's bit of `traits`, the shift's count taken
// mod 32) and get_free_tech (the free tech at `i`, unchecked).
CIV3_THISCALL(civilization_has_trait, 1) {
	return (civ3::biq::Civilization(c, c.ecx).traits() & (1u << (A(0) & 31))) != 0 ? 1u : 0u;
}
// Its slot effective_aggression (0x0053a0b0): its aggression, plus half the
// game's difficulty, less a sixth of the scenario's count of difficulties
// (both divisions toward 0), then by the game's aggression setting: -2 for
// 0, one less for 1, one more for 3, 2 for 4, as it is otherwise; clamped
// to -2 to 2.
CIV3_THISCALL(civilization_effective_aggression, 0) {
	const civ3::Game game = civ3::the_game(c);
	const int32_t difficulties = static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::scenario_difficulty_count));
	int32_t v = civ3::biq::Civilization(c, c.ecx).aggression() + game.difficulty() / 2 - difficulties / 6;
	switch (game.aggression()) {
	case 0: return static_cast<uint32_t>(-2);
	case 1: --v; break;
	case 3: ++v; break;
	case 4: return 2;
	default: break;
	}
	return static_cast<uint32_t>(v < -2 ? -2 : v > 2 ? 2 : v);
}
CIV3_THISCALL(civilization_get_free_tech, 1) {
	return rc::rd32(c.mem, civ3::biq::Civilization(c, c.ecx).free_techs().addr + 4 * A(0));
}

// The base class's slots (civilization_base_vtable, which a record has
// while it is read): the trait's bit and the free tech as the scenario's
// class's, and its names' addresses without the grammar's gender and
// plurality. Its traits' slot is civilization_get_traits, both classes',
// and its adjective's a folded method (method_address_of_0x74).
CIV3_THISCALL(civilization_get_traits, 0) { return civ3::biq::Civilization(c, c.ecx).traits(); }
CIV3_THISCALL(civilization_base_has_trait, 1) {
	return (civ3::biq::Civilization(c, c.ecx).traits() & (1u << (A(0) & 31))) != 0 ? 1u : 0u;
}
CIV3_THISCALL(civilization_base_get_name, 0) { return civ3::biq::Civilization(c, c.ecx).name().addr; }
CIV3_THISCALL(civilization_base_get_leader_name, 0) { return civ3::biq::Civilization(c, c.ecx).leader_name().addr; }
CIV3_THISCALL(civilization_base_get_leader_title, 0) { return civ3::biq::Civilization(c, c.ecx).leader_title().addr; }
CIV3_THISCALL(civilization_base_get_noun, 0) { return civ3::biq::Civilization(c, c.ecx).noun().addr; }
CIV3_THISCALL(civilization_base_get_free_tech, 1) {
	return rc::rd32(c.mem, civ3::biq::Civilization(c, c.ecx).free_techs().addr + 4 * A(0));
}
