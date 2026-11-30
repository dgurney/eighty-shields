// The scenario's civilizations, its RACE section: the record's constructors
// (its base's and the scenario's class), destructor, lists of names, reader,
// assignment and write, the array's resize and the section's reader, which
// reads each record into a local one and assigns it to the scenario's at the
// index it names.

#include "civ3/engine/state.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/clamp.h"
#include "civ3/game/scenario.h"
#include "records.h"
#include "civ3/game/biq/section_readers.h"
#include "civ3/game/biq/writer.h"
#include "civ3/game/state.h"
#include "civ3/raw.h"
#include "civ3/text.h"

namespace {

using civ3::Scenario;
using civ3::biq::Civilization;
using civ3::biq::CivilizationBase;
constexpr uint32_t array_header = std::max(alignof(civ3::biq::Civilization), sizeof(uint32_t));
constexpr uint32_t civilization_size = sizeof(civ3::biq::Civilization);
constexpr uint32_t animation_size = 260;

template <class T> struct NameList {
	T*& names;
	uint32_t& borrowed;
	int32_t& count;
};

NameList<civ3::biq::CityName> city_names(CivilizationBase* r) {
	return {r->city_names, r->city_names_borrowed, r->city_name_count};
}
NameList<civ3::biq::LeaderName> military_leaders(CivilizationBase* r) {
	return {r->military_leaders, r->military_leaders_borrowed, r->military_leader_count};
}
NameList<civ3::biq::LeaderName> scientific_leaders(CivilizationBase* r) {
	return {r->scientific_leaders, r->scientific_leaders_borrowed, r->scientific_leader_count};
}

// Without allocation the names belong to another record.
template <class T>
uint32_t set_list(NameList<T> list, uint32_t count, bool allocate) {
	if (list.names && !list.borrowed)
		civ3::crt::operator_delete(list.names);
	list.names = nullptr;
	list.count = static_cast<int32_t>(count);
	if (!count) return count;
	if (!allocate) {
		list.borrowed = 1;
		return count;
	}
	T* const names = static_cast<T*>(civ3::crt::operator_new(count * sizeof(T)));
	list.names = names;
	list.borrowed = 0;
	// operator new's result, the names' block, which the original leaves in
	// eax.
	return 0u;
}

template <class T>
void read_list_count(civ3::biq::RecordReader& reader, NameList<T> list) {
	reader.read(&list.count, 4);
	const uint32_t count = static_cast<uint32_t>(list.count);
	set_list(list, count, true);
}

template <class T>
void read_list(civ3::biq::RecordReader& reader, const NameList<T>& list) {
	const uint32_t count = static_cast<uint32_t>(list.count);
	T* const names = list.names;
	const uint32_t bytes = count * sizeof(T);
	if (count && names && reader.left() >= bytes) reader.read(names, bytes);
}

template <class T>
void write_list(civ3::biq::RecordWriter& writer, const NameList<T>& list) {
	writer.fields(list.count);
	const uint32_t count = static_cast<uint32_t>(list.count);
	T* const names = list.names;
	if (count && names) writer.field(names, count * sizeof(T));
}

// The source's borrowed list is shared. Its owned list is copied.
template <class T>
void assign_list(NameList<T> dst, const NameList<T>& src) {
	const int32_t count = src.count;
	if (dst.names && !dst.borrowed)
		civ3::crt::operator_delete(dst.names);
	dst.names = nullptr;
	dst.count = count;
	if (src.borrowed) {
		if (count) dst.borrowed = 1;
		dst.names = src.names;
		return;
	}
	if (count) {
		dst.names = static_cast<T*>(civ3::crt::operator_new(static_cast<uint32_t>(count) * sizeof(T)));
		dst.borrowed = 0;
	}
	if (const uint32_t n = static_cast<uint32_t>(dst.count))
		civ3::copy_forward(civ3::raw_bytes(dst.names), civ3::raw_bytes(src.names), n * sizeof(T));
}

} // namespace

// The base class's constructor: no names or lists, no culture group,
// governments, techs or king unit, a neutral aggression through clamp_int,
// and the governor's default settings. The flavours and format are left as
// they are.
civ3::biq::CivilizationBase::CivilizationBase() {
	CivilizationBase* r = this;
	r->city_names_borrowed = 0;
	r->military_leaders_borrowed = 0;
	r->scientific_leaders_borrowed = 0;
	r->unread = 0;
	r->diplomacy_text = -1;
	r->city_names = nullptr;
	r->military_leaders = nullptr;
	r->scientific_leaders = nullptr;
	r->leader_name.assign_padded("");
	r->leader_title.assign_padded("");
	r->civilopedia.assign_padded("");
	r->adjective.assign_padded("");
	r->name.assign_padded("");
	r->noun.assign_padded("");
	for (uint32_t k = 0; k < 4; ++k) {
		r->forward_animations[k].assign_padded("");
		r->reverse_animations[k].assign_padded("");
	}
	r->culture_group = -1;
	r->leader_gender = 0;
	r->gender = 0;
	r->aggression = civ3::clamp_int(0, -2, 2);
	r->id = 0;
	r->shunned_government = -1;
	r->favourite_government = -1;
	// The lists' setters, inline, with nothing to free: the lists are null.
	r->city_names = nullptr;
	r->city_name_count = 0;
	r->military_leaders = nullptr;
	r->military_leader_count = 0;
	r->scientific_leaders = nullptr;
	r->scientific_leader_count = 0;
	r->default_colour = 0;
	r->unique_colour = 0;
	for (uint32_t k = 0; k < 4; ++k) r->free_techs[k] = -1;
	r->king_unit = -1;
	r->traits = 0;
	r->governor_settings = 0x11;
	r->build_never = 0;
	r->build_often = 0;
	r->plurality = 0;
}
// The constructor of the scenario's class: the base's, then its vtable.
civ3::biq::Civilization::Civilization() {}
civ3::biq::Civilization* civ3::game::biq_civilization_construct(civ3::biq::Civilization* r) { return new (r) Civilization; }
// The destructor, the base's: its vtable, and the lists freed.
uint32_t civ3::game::biq_civilization_destruct(civ3::biq::Civilization* r) {
	r->set_city_names(0, 1);
	r->set_military_leaders(0, 1);
	return r->set_scientific_leaders(0, 1);
}
uint32_t civ3::biq::CivilizationBase::set_city_names(uint32_t count, uint32_t allocate) {
	civ3::biq::CivilizationBase* r = this;
	return set_list(::city_names(r), count, (allocate & 0xff) != 0);
}
uint32_t civ3::biq::CivilizationBase::set_military_leaders(uint32_t count, uint32_t allocate) {
	civ3::biq::CivilizationBase* r = this;
	return set_list(::military_leaders(r), count, (allocate & 0xff) != 0);
}
uint32_t civ3::biq::CivilizationBase::set_scientific_leaders(uint32_t count, uint32_t allocate) {
	civ3::biq::CivilizationBase* r = this;
	return set_list(::scientific_leaders(r), count, (allocate & 0xff) != 0);
}
// read(file): the record, whose lists it allocates as it reads their counts
// (a list that does not fit whole is not read, and what is left is read as
// the fields after it, as in the original), a format of 0 converted (its
// flavours were in bits 8 to 14 of the traits), and the rest skipped. A
// format that is not read is 0. Returns fseek's result.
int32_t civ3::biq::CivilizationBase::read(CrtFile* file) {
	biq::CivilizationBase* r = this;
	civ3::biq::RecordReader f(file, &r->unread);
	f.read_length();
	if (f.left() >= 4) read_list_count(f, ::city_names(r));
	read_list(f, ::city_names(r));
	if (f.left() >= 4) read_list_count(f, ::military_leaders(r));
	read_list(f, ::military_leaders(r));
	f.field(r->leader_name.ptr(), 0x20);
	f.field(r->leader_title.ptr(), 0x18);
	f.field(r->civilopedia.ptr(), 0x20);
	f.field(r->adjective.ptr(), 0x28) && f.field(r->name.ptr(), 0x28) && f.field(r->noun.ptr(), 0x28);
	f.field(&r->forward_animations, 4 * animation_size) &&
		f.field(&r->reverse_animations, 4 * animation_size);
	f.field(&r->culture_group, 4) && f.field(&r->leader_gender, 4) && f.field(&r->gender, 4) &&
		f.field(&r->aggression, 4) && f.field(&r->id, 4) && f.field(&r->shunned_government, 4) &&
		f.field(&r->favourite_government, 4) && f.field(&r->default_colour, 4) &&
		f.field(&r->unique_colour, 4);
	f.field(&r->free_techs, 0x10);
	const bool format = f.field(&r->traits, 4) && f.field(&r->governor_settings, 4) &&
		f.field(&r->build_never, 4) && f.field(&r->build_often, 4) && f.field(&r->plurality, 4) &&
		f.field(&r->king_unit, 4) && f.field(&r->flavours, 4) && f.left() >= 4;
	if (format) f.read(&r->format, 4);
	else r->format = 0;
	if (f.field(&r->diplomacy_text, 4) && f.left() >= 4)
		read_list_count(f, ::scientific_leaders(r));
	read_list(f, ::scientific_leaders(r));
	if (r->format == 0) {
		const uint32_t traits = r->traits;
		if (traits & biq::Civilization::old_flavours) {
			for (uint32_t bit = 8; bit <= 14; ++bit)
				if (traits & 1u << bit) r->flavours |= 1u << (bit - 8);
			r->traits = traits & ~biq::Civilization::old_flavours;
		}
		r->format = biq::Civilization::current_format;
	}
	return f.finish();
}

// assign(src): src's fields, its texts through its name getters (virtual), its
// free techs through get_free_tech, its aggression clamped; each list
// shared if src borrows it, else copied. Returns the record.
civ3::biq::Civilization* civ3::biq::Civilization::assign(civ3::biq::CivilizationBase* src) {
	civ3::biq::Civilization* r = this;
	r->unread = src->unread;
	assign_list(::city_names(r), ::city_names(src));
	assign_list(::military_leaders(r), ::military_leaders(src));
	assign_list(::scientific_leaders(r), ::scientific_leaders(src));
	// The texts from src's getters, but for the civilopedia's key, which is
	// copied directly.
	const auto text = [&](const char* name) { return civ3::cstr::view(name); };
	r->leader_name.assign_padded(text(src->get_leader_name_text()));
	r->leader_title.assign_padded(text(src->get_leader_title_text()));
	r->civilopedia.assign_padded(src->civilopedia.view());
	r->adjective.assign_padded(text(src->get_adjective()));
	r->name.assign_padded(text(src->get_name()));
	r->noun.assign_padded(text(src->get_noun()));
	// The animations; the original keeps the reverse ones' source in its
	// argument's slot, which it leaves past the last.
	for (uint32_t k = 0; k < 4; ++k) {
		r->forward_animations[k].assign_padded(src->forward_animations[k].view());
		r->reverse_animations[k].assign_padded(src->reverse_animations[k].view());
	}
	r->culture_group = src->culture_group;
	r->leader_gender = src->leader_gender;
	r->gender = src->gender;
	r->aggression = civ3::clamp_int(src->aggression, -2, 2);
	r->id = src->id;
	r->shunned_government = src->shunned_government;
	r->favourite_government = src->favourite_government;
	r->default_colour = src->default_colour;
	r->unique_colour = src->unique_colour;
	for (uint32_t k = 0; k < 4; ++k)
		r->free_techs[k] = src->get_free_tech(static_cast<int32_t>(k));
	r->traits = src->traits;
	r->governor_settings = src->governor_settings;
	r->build_never = src->build_never;
	r->build_often = src->build_often;
	r->plurality = src->plurality;
	r->king_unit = src->king_unit;
	r->flavours = src->flavours;
	r->format = src->format;
	r->diplomacy_text = src->diplomacy_text;
	return r;
}
// resize(count): the array destroyed and a new one of `count` constructed
// records, after their count; none for a count of 0 or less, or if the
// allocation fails. The count is stored anyway. Returns what the original's
// path leaves in eax.
uint32_t civ3::ScenarioBase::resize_civilizations(int32_t count) {
	ScenarioBase* s = this;
	return civ3::biq::resize_array(s->civilizations, s->civilization_count, count, &civ3::game::biq_civilization_construct, &civ3::game::biq_civilization_destruct);
}

// The section's reader: a local record of the base class, the tag and
// count, the array resized to at most 32 records (inline, as the resize
// does), and each of the file's records read into the local one, which keeps
// what a record lacks from the one before. Each of the first 32 is assigned
// to the scenario's record at its id, or 0 for an id above the count (one
// equal to it is past the array, as in the original). Then the local one's
// lists freed.
void civ3::Scenario::read_civilizations(CrtFile* file) {
	Scenario* s = this;
	// The local record, the tag and the count, which fread fills, are in the
	// frame, and the calls are below them. The record's bytes are 0 before
	// its base's constructor runs: the fields it leaves (the flavours and the
	// format), which the original's frame has unset, reach the records.
	alignas(biq::CivilizationBase) uint8_t temp_bytes[sizeof(biq::CivilizationBase)]{};
	biq::CivilizationBase* temp = new (temp_bytes) biq::CivilizationBase;
	uint32_t tag{};
	int32_t count_slot{};
	crt::fread(&tag, 4u, 1u, file);
	crt::fread(&count_slot, 4u, 1u, file);
	const int32_t count = count_slot;
	const int32_t n = count < biq::Civilization::most ? count : biq::Civilization::most;
	// The resize, inline.
	if (uint8_t* const array = reinterpret_cast<uint8_t*>(s->civilizations)) {
		crt::eh_vector_destructor_iterator(array, civilization_size, (*reinterpret_cast<uint32_t*>((array - static_cast<int32_t>(array_header)))), &civ3::game::biq_civilization_destruct);
		crt::operator_delete(array - static_cast<int32_t>(array_header));
	}
	s->civilizations = nullptr;
	if (n > 0) {
		const uint32_t size = static_cast<uint32_t>(n) * civilization_size + array_header;
		uint8_t* const block = static_cast<uint8_t*>(crt::operator_new(size));
		uint8_t* array = nullptr;
		if (block) {
			(*reinterpret_cast<int32_t*>(block)) = n;
			array = block + static_cast<int32_t>(array_header);
			crt::eh_vector_constructor_iterator(array, civilization_size, n, &civ3::game::biq_civilization_construct, &civ3::game::biq_civilization_destruct);
		}
		s->civilizations = reinterpret_cast<biq::Civilization*>(array);
	}
	s->civilization_count = n;
	for (int32_t k = 0; k < count; ++k) {
		temp->read(file);
		if (k >= biq::Civilization::most) continue;
		const int32_t id = temp->id;
		const uint32_t index = id > s->civilization_count ? 0 : static_cast<uint32_t>(id);
		s->civilizations[index].assign(temp);
	}
	temp->set_city_names(0, 1);
	temp->set_military_leaders(0, 1);
	temp->set_scientific_leaders(0, 1);
}

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order, each list's names after its count. Returns fseek's
// result.
int32_t civ3::biq::Civilization::write(CrtFile* file) {
	biq::Civilization* r = this;
	biq::RecordWriter w(file);
	write_list(w, ::city_names(r));
	write_list(w, ::military_leaders(r));
	w.fields(r->leader_name, r->leader_title, r->civilopedia, r->adjective, r->name, r->noun,
	         r->forward_animations, r->reverse_animations, r->culture_group, r->leader_gender, r->gender,
	         r->aggression, r->id, r->shunned_government, r->favourite_government, r->default_colour,
	         r->unique_colour, r->free_techs, r->traits, r->governor_settings, r->build_never, r->build_often,
	         r->plurality, r->king_unit, r->flavours, r->format, r->diplomacy_text);
	write_list(w, ::scientific_leaders(r));
	return w.finish();
}

// The vtables' name getters (Civilization::Slot). The base class's
// adjective is the scenario's class's too; the scenario's class's others
// set the text's gender and plurality for the name they give: the
// civilization's for its name and noun, the leader's, singular, for the
// leader's name and title.
namespace {

char* grammar(int32_t gender, int32_t plural, char* text) {
	civ3::text_param_default_plural() = plural;
	civ3::text_param_default_gender() = gender;
	return text;
}

} // namespace

const char* civ3::biq::Civilization::get_name() {
	civ3::biq::Civilization* r = this;
	return grammar(r->gender, r->plurality, r->name.ptr());
}
const char* civ3::biq::Civilization::get_leader_name_text() {
	civ3::biq::Civilization* r = this;
	return grammar(r->leader_gender, 0, r->leader_name.ptr());
}
const char* civ3::biq::Civilization::get_leader_title_text() {
	civ3::biq::Civilization* r = this;
	return grammar(r->leader_gender, 0, r->leader_title.ptr());
}
const char* civ3::biq::Civilization::get_noun() {
	civ3::biq::Civilization* r = this;
	return grammar(r->gender, r->plurality, r->noun.ptr());
}
// Its slots has_trait (the trait's bit of `traits`, the shift's count taken
// mod 32) and get_free_tech (the free tech at `i`, unchecked).
uint32_t civ3::biq::Civilization::has_trait(int32_t a0) {
	civ3::biq::Civilization* r = this;
	uint32_t trait = static_cast<uint32_t>(a0);
	return (r->traits & (1u << (trait & 31))) != 0 ? 1u : 0u;
}
// Its slot effective_aggression (0x0053a0b0): its aggression, plus half the
// game's difficulty, less a sixth of the scenario's count of difficulties
// (both divisions toward 0), then by the game's aggression setting: -2 for
// 0, one less for 1, one more for 3, 2 for 4, as it is otherwise; clamped
// to -2 to 2.
int32_t civ3::biq::Civilization::effective_aggression() {
	civ3::biq::Civilization* r = this;
	civ3::Game* game = &civ3::the_game();
	const int32_t difficulties = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().difficulty_count));
	int32_t v = r->aggression + game->difficulty / 2 - difficulties / 6;
	switch (game->aggression) {
	case 0: return static_cast<uint32_t>(-2);
	case 1: --v; break;
	case 3: ++v; break;
	case 4: return 2;
	default: break;
	}
	return static_cast<uint32_t>(v < -2 ? -2 : v > 2 ? 2 : v);
}
int32_t civ3::biq::Civilization::get_free_tech(int32_t a0) {
	civ3::biq::Civilization* r = this;
	uint32_t index = static_cast<uint32_t>(a0);
	return static_cast<uint32_t>(r->free_techs[index]);
}
// The base class's slots (civilization_base_vtable, which a record has
// while it is read): the trait's bit and the free tech as the scenario's
// class's, and its names' addresses without the grammar's gender and
// plurality. Its traits' slot is biq::Civilization::get_traits, both classes',
// and its adjective's a folded method (method_address_of_0x74).
uint32_t civ3::biq::Civilization::get_traits() {
	Civilization* self = this;
	return self->traits;
}
uint32_t civ3::biq::CivilizationBase::has_trait(int32_t a0) {
	civ3::biq::Civilization* r = static_cast<civ3::biq::Civilization*>(this);
	uint32_t trait = static_cast<uint32_t>(a0);
	return (r->traits & (1u << (trait & 31))) != 0 ? 1u : 0u;
}
const char* civ3::biq::CivilizationBase::get_name() {
	civ3::biq::Civilization* self = static_cast<civ3::biq::Civilization*>(this);
	return self->name.ptr();
}
const char* civ3::biq::CivilizationBase::get_leader_name_text() {
	civ3::biq::Civilization* self = static_cast<civ3::biq::Civilization*>(this);
	return self->leader_name.ptr();
}
const char* civ3::biq::CivilizationBase::get_leader_title_text() {
	civ3::biq::Civilization* self = static_cast<civ3::biq::Civilization*>(this);
	return self->leader_title.ptr();
}
const char* civ3::biq::CivilizationBase::get_noun() {
	civ3::biq::Civilization* self = static_cast<civ3::biq::Civilization*>(this);
	return self->noun.ptr();
}
int32_t civ3::biq::CivilizationBase::get_free_tech(int32_t a0) {
	civ3::biq::Civilization* r = static_cast<civ3::biq::Civilization*>(this);
	uint32_t index = static_cast<uint32_t>(a0);
	return static_cast<uint32_t>(r->free_techs[index]);
}
