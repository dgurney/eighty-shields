// The scenario's civilizations, its RACE section: the record's constructors
// (its base's and the scenario's class), destructor, lists of names, reader,
// assignment and write, the array's resize and the section's reader, which
// reads each record into a local one and assigns it to the scenario's at the
// index it names.

#include "civ3/guest/code.h"
#include "civ3/game/biq/native/civilization.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/clamp.h"
#include "civ3/game/scenario.h"
#include "records.h"
#include "civ3/game/biq/section_readers.h"
#include "civ3/game/biq/writer.h"


namespace {

using civ3::Scenario;
using civ3::biq::Civilization;
using rc::Cpu;

constexpr uint32_t record_size = sizeof(civ3::biq::CivilizationLayout);
constexpr uint32_t animation_size = 260;

template <class T> struct NameList {
	civ3::Ptr<T> names;
	civ3::Field<uint32_t> borrowed;
	civ3::Field<int32_t> count;
};

NameList<civ3::biq::CityName> city_names(Civilization r) {
	return {r.city_names(), r.city_names_borrowed(), r.city_name_count()};
}
NameList<civ3::biq::LeaderName> military_leaders(Civilization r) {
	return {r.military_leaders(), r.military_leaders_borrowed(), r.military_leader_count()};
}
NameList<civ3::biq::LeaderName> scientific_leaders(Civilization r) {
	return {r.scientific_leaders(), r.scientific_leaders_borrowed(), r.scientific_leader_count()};
}

// Without allocation the names belong to another record.
template <class T>
uint32_t set_list(Cpu& c, NameList<T> list, uint32_t count, bool allocate) {
	if (list.names && !list.borrowed)
		civ3::direct<civ3::crt::operator_delete>(c, list.names.get());
	list.names = nullptr;
	list.count = static_cast<int32_t>(count);
	if (!count) return count;
	if (!allocate) {
		list.borrowed = 1;
		return count;
	}
	const civ3::gaddr<T> names = civ3::direct<civ3::crt::operator_new>(c, count * civ3::elem_size<T>).template as<T>();
	list.names.set(names);
	list.borrowed = 0;
	// operator new's result, the names' block, which the original leaves in
	// eax.
	return civ3::previous_result(c);
}

// The reader keeps the first two counts in the file argument's slot too.
template <class T>
void read_list_count(Cpu& c, civ3::biq::RecordReader& reader, NameList<T> list,
                     civ3::gaddr<uint32_t> saved_count) {
	reader.read(list.count.ptr(), 4);
	const uint32_t count = static_cast<uint32_t>(list.count.get());
	if (saved_count) civ3::deref(c, saved_count) = count;
	set_list(c, list, count, true);
}

template <class T>
void read_list(civ3::biq::RecordReader& reader, const NameList<T>& list) {
	const uint32_t count = static_cast<uint32_t>(list.count.get());
	const civ3::gaddr<T> names = list.names.get();
	const uint32_t bytes = count * civ3::elem_size<T>;
	if (count && names && reader.left() >= bytes) reader.read(names, bytes);
}

template <class T>
void write_list(civ3::biq::RecordWriter& writer, const NameList<T>& list) {
	writer.fields(list.count);
	const uint32_t count = static_cast<uint32_t>(list.count.get());
	const civ3::gaddr<T> names = list.names.get();
	if (count && names) writer.field(names, count * civ3::elem_size<T>);
}

// The source's borrowed list is shared. Its owned list is copied.
template <class T>
void assign_list(Cpu& c, NameList<T> dst, const NameList<T>& src) {
	const int32_t count = src.count.get();
	if (dst.names && !dst.borrowed)
		civ3::direct<civ3::crt::operator_delete>(c, dst.names.get());
	dst.names = nullptr;
	dst.count = count;
	if (src.borrowed) {
		if (count) dst.borrowed = 1;
		dst.names.set(src.names.get());
		return;
	}
	if (count) {
		dst.names.set(civ3::direct<civ3::crt::operator_new>(c, static_cast<uint32_t>(count) * civ3::elem_size<T>).template as<T>());
		dst.borrowed = 0;
	}
	if (const uint32_t n = static_cast<uint32_t>(dst.count.get()))
		civ3::Bytes(dst.names).copy_forward(c, civ3::Bytes(src.names), n * civ3::elem_size<T>);
}

} // namespace

// The base class's constructor: no names or lists, no culture group,
// governments, techs or king unit, a neutral aggression through clamp_int,
// and the governor's default settings. The flavours and format are left as
// they are.
civ3::biq::Civilization civ3::game::biq_civilization_base_construct(rc::Cpu& c, const civ3::biq::Civilization r) {
	r.vtable() = CIV3_VTABLE(civilization_base_vtable);
	r.city_names_borrowed() = 0;
	r.military_leaders_borrowed() = 0;
	r.scientific_leaders_borrowed() = 0;
	r.unread() = 0;
	r.diplomacy_text() = -1;
	r.city_names() = nullptr;
	r.military_leaders() = nullptr;
	r.scientific_leaders() = nullptr;
	r.leader_name() = "";
	r.leader_title() = "";
	r.civilopedia() = "";
	r.adjective() = "";
	r.name() = "";
	r.noun() = "";
	for (uint32_t k = 0; k < 4; ++k) {
		r.forward_animations()[k] = "";
		r.reverse_animations()[k] = "";
	}
	r.culture_group() = -1;
	r.leader_gender() = 0;
	r.gender() = 0;
	r.aggression() = civ3::direct<civ3::clamp_int>(c, 0, -2, 2);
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
	return r;
}
CIV3_ADAPTER(biq_civilization_base_construct, civ3::game::biq_civilization_base_construct);

// The constructor of the scenario's class: the base's, then its vtable.
civ3::biq::Civilization civ3::game::biq_civilization_construct(rc::Cpu& c, const civ3::biq::Civilization r) {
	civ3::direct<civ3::game::biq_civilization_base_construct>(c, r);
	r.vtable() = CIV3_VTABLE(civilization_vtable);
	return r;
}
CIV3_ADAPTER(biq_civilization_construct, civ3::game::biq_civilization_construct);

// The destructor, the base's: its vtable, and the lists freed.
uint32_t civ3::game::biq_civilization_destruct(rc::Cpu& c, const civ3::biq::Civilization r) {
	r.vtable() = CIV3_VTABLE(civilization_base_vtable);
	civ3::direct<civ3::game::biq_civilization_set_city_names>(c, r, 0, 1);
	civ3::direct<civ3::game::biq_civilization_set_military_leaders>(c, r, 0, 1);
	return civ3::direct<civ3::game::biq_civilization_set_scientific_leaders>(c, r,
		0, 1);
}
CIV3_ADAPTER(biq_civilization_destruct, civ3::game::biq_civilization_destruct);

uint32_t civ3::game::biq_civilization_set_city_names(rc::Cpu& c, civ3::biq::Civilization r, uint32_t count, uint32_t allocate) {
	return set_list(c, city_names(r), count, (allocate & 0xff) != 0);
}
CIV3_ADAPTER(biq_civilization_set_city_names, civ3::game::biq_civilization_set_city_names);
uint32_t civ3::game::biq_civilization_set_military_leaders(rc::Cpu& c, civ3::biq::Civilization r, uint32_t count, uint32_t allocate) {
	return set_list(c, military_leaders(r), count, (allocate & 0xff) != 0);
}
CIV3_ADAPTER(biq_civilization_set_military_leaders, civ3::game::biq_civilization_set_military_leaders);
uint32_t civ3::game::biq_civilization_set_scientific_leaders(rc::Cpu& c, civ3::biq::Civilization r, uint32_t count, uint32_t allocate) {
	return set_list(c, scientific_leaders(r), count, (allocate & 0xff) != 0);
}
CIV3_ADAPTER(biq_civilization_set_scientific_leaders, civ3::game::biq_civilization_set_scientific_leaders);

// read(file): the record, whose lists it allocates as it reads their counts
// (a list that does not fit whole is not read, and what is left is read as
// the fields after it, as in the original), a format of 0 converted (its
// flavours were in bits 8 to 14 of the traits), and the rest skipped. A
// format that is not read is 0. Returns fseek's result.
int32_t civ3::biq::civilization::read(rc::Cpu& c, Civilization r, gaddr<CrtFile> file) {
	Local<uint32_t> arg = Frame(c).arg<uint32_t>(0);
	civ3::biq::RecordReader f(c, file, r.unread().ptr());
	f.read_length();
	// The original keeps the first lists' counts in its argument's slot.
	if (f.left() >= 4) read_list_count(c, f, city_names(r), arg.ptr());
	read_list(f, city_names(r));
	if (f.left() >= 4) read_list_count(c, f, military_leaders(r), arg.ptr());
	read_list(f, military_leaders(r));
	f.field(r.leader_name().ptr(), 0x20);
	f.field(r.leader_title().ptr(), 0x18);
	f.field(r.civilopedia().ptr(), 0x20);
	f.field(r.adjective().ptr(), 0x28) && f.field(r.name().ptr(), 0x28) && f.field(r.noun().ptr(), 0x28);
	f.field(r.forward_animations().ptr(), 4 * animation_size) &&
		f.field(r.reverse_animations().ptr(), 4 * animation_size);
	f.field(r.culture_group().ptr(), 4) && f.field(r.leader_gender().ptr(), 4) && f.field(r.gender().ptr(), 4) &&
		f.field(r.aggression().ptr(), 4) && f.field(r.id().ptr(), 4) && f.field(r.shunned_government().ptr(), 4) &&
		f.field(r.favourite_government().ptr(), 4) && f.field(r.default_colour().ptr(), 4) &&
		f.field(r.unique_colour().ptr(), 4);
	f.field(r.free_techs().ptr(), 0x10);
	const bool format = f.field(r.traits().ptr(), 4) && f.field(r.governor_settings().ptr(), 4) &&
		f.field(r.build_never().ptr(), 4) && f.field(r.build_often().ptr(), 4) && f.field(r.plurality().ptr(), 4) &&
		f.field(r.king_unit().ptr(), 4) && f.field(r.flavours().ptr(), 4) && f.left() >= 4;
	// The original leaves the format's address in the slot.
	Frame(c).arg<gaddr<int32_t>>(0) = r.format().ptr();
	if (format) f.read(r.format().ptr(), 4);
	else r.format() = 0;
	if (f.field(r.diplomacy_text().ptr(), 4) && f.left() >= 4)
		read_list_count(c, f, scientific_leaders(r), {});
	read_list(f, scientific_leaders(r));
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
civ3::biq::Civilization civ3::game::biq_civilization_assign(rc::Cpu& c, civ3::biq::Civilization r, civ3::biq::Civilization src) {
	r.unread() = src.unread().get();
	assign_list(c, city_names(r), city_names(src));
	assign_list(c, military_leaders(r), military_leaders(src));
	assign_list(c, scientific_leaders(r), scientific_leaders(src));
	// The texts from src's getters, but for the civilopedia's key, which is
	// copied directly.
	const auto text = [&](gaddr<const char> name) { return Bytes(c, name).str(); };
	r.leader_name() = text(src.get_leader_name_text(c));
	r.leader_title() = text(src.get_leader_title_text(c));
	r.civilopedia() = civ3::bytes_of(src.civilopedia()).str();
	r.adjective() = text(src.get_adjective(c));
	r.name() = text(src.get_name(c));
	r.noun() = text(src.get_noun(c));
	// The animations; the original keeps the reverse ones' source in its
	// argument's slot, which it leaves past the last.
	for (uint32_t k = 0; k < 4; ++k) {
		r.forward_animations()[k] = civ3::bytes_of(src.forward_animations()[k]).str();
		r.reverse_animations()[k] = civ3::bytes_of(src.reverse_animations()[k]).str();
	}
	Frame(c).arg<gaddr<char>>(0) = src.reverse_animations()[3].ptr() + static_cast<int32_t>(animation_size);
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
		r.free_techs()[k] = src.get_free_tech(c, static_cast<int32_t>(k));
	r.traits() = src.traits().get();
	r.governor_settings() = src.governor_settings().get();
	r.build_never() = src.build_never().get();
	r.build_often() = src.build_often().get();
	r.plurality() = src.plurality().get();
	r.king_unit() = src.king_unit().get();
	r.flavours() = src.flavours().get();
	r.format() = src.format().get();
	r.diplomacy_text() = src.diplomacy_text().get();
	return r;
}
CIV3_ADAPTER(biq_civilization_assign, civ3::game::biq_civilization_assign);

// resize(count): the array destroyed and a new one of `count` constructed
// records, after their count; none for a count of 0 or less, or if the
// allocation fails. The count is stored anyway. Returns what the original's
// path leaves in eax.
uint32_t civ3::biq::resize_civilizations(rc::Cpu& c, Scenario s, int32_t count) {
	return civ3::biq::resize_array(c, s.civilizations(), s.civilization_count(), count, civ3::code_of<&civ3::game::biq_civilization_construct>(),
	                               civ3::code_of<&civ3::game::biq_civilization_destruct>());
}

CIV3_ADAPTER(scenario_resize_civilizations, civ3::biq::resize_civilizations);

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
	const Frame frame(c);
	const Civilization temp = frame.local<Civilization>(0x980);
	const Local<uint32_t> tag = frame.local<uint32_t>(0x988);
	const Local<int32_t> count_slot = frame.local<int32_t>(depth);
	civ3::direct_at<civ3::game::biq_civilization_base_construct>(c, depth, temp);
	direct_at<crt::fread>(c, depth, tag.ptr(), 4u, 1u, file);
	direct_at<crt::fread>(c, depth, count_slot.ptr(), 4u, 1u, file);
	const int32_t count = count_slot.get();
	const int32_t n = count < Civilization::most ? count : Civilization::most;
	// The resize, inline.
	if (const gaddr<uint8_t> array = s.civilizations().get().as<uint8_t>()) {
		direct_at<crt::eh_vector_destructor_iterator>(c, depth, array, record_size,
		                                              deref(c, (array - 4).as<uint32_t>()).get(),
		                                              civ3::code_of<&civ3::game::biq_civilization_destruct>());
		direct_at<crt::operator_delete>(c, depth, array - 4);
	}
	s.civilizations() = nullptr;
	if (n > 0) {
		const uint32_t size = static_cast<uint32_t>(n) * record_size + 4;
		const gaddr<uint8_t> block = direct_at<crt::operator_new>(c, depth, size).as<uint8_t>();
		gaddr<uint8_t> array = nullptr;
		if (block) {
			deref(c, block.as<int32_t>()) = n;
			array = block + 4;
			direct_at<crt::eh_vector_constructor_iterator>(c, depth, array, record_size, n,
			                                               civ3::code_of<&civ3::game::biq_civilization_construct>(),
			                                               civ3::code_of<&civ3::game::biq_civilization_destruct>());
		}
		s.civilizations().set(array.as<Civilization>());
	}
	s.civilization_count() = n;
	for (int32_t k = 0; k < count; ++k) {
		civ3::direct_at<civ3::biq::civilization::read>(c, depth, temp, file);
		if (k >= Civilization::most) continue;
		const int32_t id = temp.id();
		const uint32_t index = id > s.civilization_count() ? 0 : static_cast<uint32_t>(id);
		civ3::direct_at<civ3::game::biq_civilization_assign>(c, depth,
			s.civilizations()[index], temp);
	}
	temp.vtable() = CIV3_VTABLE(civilization_base_vtable);
	civ3::direct_at<civ3::game::biq_civilization_set_city_names>(c, depth, temp, 0, 1);
	civ3::direct_at<civ3::game::biq_civilization_set_military_leaders>(c, depth, temp,
		0, 1);
	civ3::direct_at<civ3::game::biq_civilization_set_scientific_leaders>(c, depth,
		temp, 0, 1);
}

CIV3_ADAPTER(scenario_read_civilizations, civ3::biq::read_civilizations);

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order, each list's names after its count. Returns fseek's
// result.
int32_t civ3::biq::civilization::write(rc::Cpu& c, Civilization r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	write_list(w, city_names(r));
	write_list(w, military_leaders(r));
	w.fields(r.leader_name(), r.leader_title(), r.civilopedia(), r.adjective(), r.name(), r.noun(),
	         r.forward_animations(), r.reverse_animations(), r.culture_group(), r.leader_gender(), r.gender(),
	         r.aggression(), r.id(), r.shunned_government(), r.favourite_government(), r.default_colour(),
	         r.unique_colour(), r.free_techs(), r.traits(), r.governor_settings(), r.build_never(), r.build_often(),
	         r.plurality(), r.king_unit(), r.flavours(), r.format(), r.diplomacy_text());
	write_list(w, scientific_leaders(r));
	return w.finish();
}

CIV3_ADAPTER(biq_civilization_write, civ3::biq::civilization::write);

// The vtables' name getters (Civilization::Slot). The base class's
// adjective is the scenario's class's too; the scenario's class's others
// set the text's gender and plurality for the name they give: the
// civilization's for its name and noun, the leader's, singular, for the
// leader's name and title.
namespace {

CIV3_GLOBAL(text_default_plural, text_param_default_plural, int32_t);
CIV3_GLOBAL(text_default_gender, text_param_default_gender, int32_t);

civ3::gaddr<char> grammar(rc::Cpu& c, int32_t gender, int32_t plural, civ3::gaddr<char> text) {
	text_default_plural(c) = plural;
	text_default_gender(c) = gender;
	return text;
}

} // namespace

civ3::gaddr<char> civ3::game::civilization_get_name(rc::Cpu& c, const civ3::biq::Civilization r) {
	return grammar(c, r.gender(), r.plurality(), r.name().ptr());
}
CIV3_ADAPTER(civilization_get_name, civ3::game::civilization_get_name);
civ3::gaddr<char> civ3::game::civilization_get_leader_name(rc::Cpu& c, const civ3::biq::Civilization r) {
	return grammar(c, r.leader_gender(), 0, r.leader_name().ptr());
}
CIV3_ADAPTER(civilization_get_leader_name, civ3::game::civilization_get_leader_name);
civ3::gaddr<char> civ3::game::civilization_get_leader_title(rc::Cpu& c, const civ3::biq::Civilization r) {
	return grammar(c, r.leader_gender(), 0, r.leader_title().ptr());
}
CIV3_ADAPTER(civilization_get_leader_title, civ3::game::civilization_get_leader_title);
civ3::gaddr<char> civ3::game::civilization_get_noun(rc::Cpu& c, const civ3::biq::Civilization r) {
	return grammar(c, r.gender(), r.plurality(), r.noun().ptr());
}
CIV3_ADAPTER(civilization_get_noun, civ3::game::civilization_get_noun);

// Its slots has_trait (the trait's bit of `traits`, the shift's count taken
// mod 32) and get_free_tech (the free tech at `i`, unchecked).
uint32_t civ3::game::civilization_has_trait(rc::Cpu&, civ3::biq::Civilization r, uint32_t trait) {
	return (r.traits() & (1u << (trait & 31))) != 0 ? 1u : 0u;
}
CIV3_ADAPTER(civilization_has_trait, civ3::game::civilization_has_trait);
// Its slot effective_aggression (0x0053a0b0): its aggression, plus half the
// game's difficulty, less a sixth of the scenario's count of difficulties
// (both divisions toward 0), then by the game's aggression setting: -2 for
// 0, one less for 1, one more for 3, 2 for 4, as it is otherwise; clamped
// to -2 to 2.
uint32_t civ3::game::civilization_effective_aggression(rc::Cpu& c, civ3::biq::Civilization r) {
	const civ3::Game game = civ3::the_game(c);
	const int32_t difficulties = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).difficulty_count().get()));
	int32_t v = r.aggression() + game.difficulty() / 2 - difficulties / 6;
	switch (game.aggression()) {
	case 0: return static_cast<uint32_t>(-2);
	case 1: --v; break;
	case 3: ++v; break;
	case 4: return 2;
	default: break;
	}
	return static_cast<uint32_t>(v < -2 ? -2 : v > 2 ? 2 : v);
}
CIV3_ADAPTER(civilization_effective_aggression, civ3::game::civilization_effective_aggression);
uint32_t civ3::game::civilization_get_free_tech(rc::Cpu&, civ3::biq::Civilization r, uint32_t index) {
	return static_cast<uint32_t>(r.free_techs()[index].get());
}
CIV3_ADAPTER(civilization_get_free_tech, civ3::game::civilization_get_free_tech);

// The base class's slots (civilization_base_vtable, which a record has
// while it is read): the trait's bit and the free tech as the scenario's
// class's, and its names' addresses without the grammar's gender and
// plurality. Its traits' slot is civilization_get_traits, both classes',
// and its adjective's a folded method (method_address_of_0x74).
uint32_t civ3::game::civilization_get_traits(rc::Cpu&, const civ3::biq::Civilization self) { return self.traits(); }
CIV3_ADAPTER(civilization_get_traits, civ3::game::civilization_get_traits);
uint32_t civ3::game::civilization_base_has_trait(rc::Cpu&, civ3::biq::Civilization r, uint32_t trait) {
	return (r.traits() & (1u << (trait & 31))) != 0 ? 1u : 0u;
}
CIV3_ADAPTER(civilization_base_has_trait, civ3::game::civilization_base_has_trait);
civ3::gaddr<char> civ3::game::civilization_base_get_name(rc::Cpu&, const civ3::biq::Civilization self) { return self.name().ptr(); }
CIV3_ADAPTER(civilization_base_get_name, civ3::game::civilization_base_get_name);
civ3::gaddr<char> civ3::game::civilization_base_get_leader_name(rc::Cpu&, const civ3::biq::Civilization self) { return self.leader_name().ptr(); }
CIV3_ADAPTER(civilization_base_get_leader_name, civ3::game::civilization_base_get_leader_name);
civ3::gaddr<char> civ3::game::civilization_base_get_leader_title(rc::Cpu&, const civ3::biq::Civilization self) { return self.leader_title().ptr(); }
CIV3_ADAPTER(civilization_base_get_leader_title, civ3::game::civilization_base_get_leader_title);
civ3::gaddr<char> civ3::game::civilization_base_get_noun(rc::Cpu&, const civ3::biq::Civilization self) { return self.noun().ptr(); }
CIV3_ADAPTER(civilization_base_get_noun, civ3::game::civilization_base_get_noun);
uint32_t civ3::game::civilization_base_get_free_tech(rc::Cpu&, civ3::biq::Civilization r, uint32_t index) {
	return static_cast<uint32_t>(r.free_techs()[index].get());
}
CIV3_ADAPTER(civilization_base_get_free_tech, civ3::game::civilization_base_get_free_tech);

CIV3_ADAPTER(biq_civilization_read, civ3::biq::civilization::read);
