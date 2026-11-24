// A scenario's RACE record, a civilization: a class with a vtable, laid out
// flat, whose fields are as in the BIQ file from the length on (0x10), but
// for the three lists of names, which it allocates. The scenario's array
// holds the class (globals::civilization_vtable); its section's reader reads
// each record into one of the base class (globals::civilization_base_vtable)
// and assigns it. Its functions are in civ3/game/biq/civilization.cpp.
#pragma once

#include "civ3/guest/virtual.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::biq {

// The names of the lists.
struct CityNameLayout {
	char text[24];                     // 0x00
};
static_assert(sizeof(CityNameLayout) == 24);

struct CityName : View<CityName, CityNameLayout> {
	using View::View;
	CIV3_FIELDS(text)
};

struct LeaderNameLayout {
	char text[32];                     // 0x00
};
static_assert(sizeof(LeaderNameLayout) == 32);

struct LeaderName : View<LeaderName, LeaderNameLayout> {
	using View::View;
	CIV3_FIELDS(text)
};

struct CivilizationLayout {
	vptr vtable;                   // 0x000
	uint32_t city_names_borrowed;      // 0x004, `city_names` is not this record's to free
	uint32_t military_leaders_borrowed; // 0x008, as for `military_leaders`
	uint32_t scientific_leaders_borrowed; // 0x00c, as for `scientific_leaders`
	uint32_t unread;                   // 0x010, the record's length, then what is left of it
	gaddr<CityName> city_names;        // 0x014, city_name_count of them, or null
	gaddr<LeaderName> military_leaders; // 0x018, military_leader_count of them, or null
	char leader_name[32];              // 0x01c
	char leader_title[24];             // 0x03c
	char civilopedia[32];              // 0x054, RACE_PERSIAN
	char adjective[40];                // 0x074
	char name[40];                     // 0x09c, the country's
	char noun[40];                     // 0x0c4, the people's
	char forward_animations[4][260];   // 0x0ec, the leader's, by era; read as one field
	char reverse_animations[4][260];   // 0x4fc, as one field
	int32_t culture_group;             // 0x90c, or -1
	int32_t leader_gender;             // 0x910
	int32_t gender;                    // 0x914, the civilization's
	int32_t aggression;                // 0x918, -2 to 2 (assign clamps it)
	int32_t id;                        // 0x91c, the index the section's reader stores it at
	int32_t shunned_government;        // 0x920, or -1
	int32_t favourite_government;      // 0x924, or -1
	int32_t city_name_count;           // 0x928
	int32_t military_leader_count;     // 0x92c
	int32_t default_colour;            // 0x930
	int32_t unique_colour;             // 0x934
	int32_t free_techs[4];             // 0x938, or -1; read as one field
	uint32_t traits;                   // 0x948, a bit per trait, as Civilization::has_trait_slot takes them
	uint32_t governor_settings;        // 0x94c
	uint32_t build_never;              // 0x950
	uint32_t build_often;              // 0x954
	int32_t plurality;                 // 0x958
	int32_t king_unit;                 // 0x95c, a PRTO record, or -1
	uint32_t flavours;                 // 0x960, a bit per flavour
	int32_t format;                    // 0x964, the record's: 0 is converted to 3
	int32_t diplomacy_text;            // 0x968, or -1
	int32_t scientific_leader_count;   // 0x96c
	gaddr<LeaderName> scientific_leaders; // 0x970, scientific_leader_count of them, or null
};
static_assert(offsetof(CivilizationLayout, city_names_borrowed) == 0x004);
static_assert(offsetof(CivilizationLayout, military_leaders_borrowed) == 0x008);
static_assert(offsetof(CivilizationLayout, scientific_leaders_borrowed) == 0x00c);
static_assert(offsetof(CivilizationLayout, unread) == 0x010);
static_assert(offsetof(CivilizationLayout, city_names) == 0x014);
static_assert(offsetof(CivilizationLayout, military_leaders) == 0x018);
static_assert(offsetof(CivilizationLayout, leader_name) == 0x01c);
static_assert(offsetof(CivilizationLayout, leader_title) == 0x03c);
static_assert(offsetof(CivilizationLayout, civilopedia) == 0x054);
static_assert(offsetof(CivilizationLayout, adjective) == 0x074);
static_assert(offsetof(CivilizationLayout, name) == 0x09c);
static_assert(offsetof(CivilizationLayout, noun) == 0x0c4);
static_assert(offsetof(CivilizationLayout, forward_animations) == 0x0ec);
static_assert(offsetof(CivilizationLayout, reverse_animations) == 0x4fc);
static_assert(offsetof(CivilizationLayout, culture_group) == 0x90c);
static_assert(offsetof(CivilizationLayout, leader_gender) == 0x910);
static_assert(offsetof(CivilizationLayout, gender) == 0x914);
static_assert(offsetof(CivilizationLayout, aggression) == 0x918);
static_assert(offsetof(CivilizationLayout, id) == 0x91c);
static_assert(offsetof(CivilizationLayout, shunned_government) == 0x920);
static_assert(offsetof(CivilizationLayout, favourite_government) == 0x924);
static_assert(offsetof(CivilizationLayout, city_name_count) == 0x928);
static_assert(offsetof(CivilizationLayout, military_leader_count) == 0x92c);
static_assert(offsetof(CivilizationLayout, default_colour) == 0x930);
static_assert(offsetof(CivilizationLayout, unique_colour) == 0x934);
static_assert(offsetof(CivilizationLayout, free_techs) == 0x938);
static_assert(offsetof(CivilizationLayout, traits) == 0x948);
static_assert(offsetof(CivilizationLayout, governor_settings) == 0x94c);
static_assert(offsetof(CivilizationLayout, build_never) == 0x950);
static_assert(offsetof(CivilizationLayout, build_often) == 0x954);
static_assert(offsetof(CivilizationLayout, plurality) == 0x958);
static_assert(offsetof(CivilizationLayout, king_unit) == 0x95c);
static_assert(offsetof(CivilizationLayout, flavours) == 0x960);
static_assert(offsetof(CivilizationLayout, format) == 0x964);
static_assert(offsetof(CivilizationLayout, diplomacy_text) == 0x968);
static_assert(offsetof(CivilizationLayout, scientific_leader_count) == 0x96c);
static_assert(offsetof(CivilizationLayout, scientific_leaders) == 0x970);
static_assert(sizeof(CivilizationLayout) == 0x974);

struct Civilization : View<Civilization, CivilizationLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("RACE");
	CIV3_FIELDS(vtable, city_names_borrowed, military_leaders_borrowed, scientific_leaders_borrowed, unread,
	            city_names, military_leaders, leader_name, leader_title, civilopedia, adjective, name, noun,
	            forward_animations, reverse_animations, culture_group, leader_gender, gender, aggression, id,
	            shunned_government, favourite_government, city_name_count, military_leader_count, default_colour,
	            unique_colour, free_techs, traits, governor_settings, build_never, build_often, plurality,
	            king_unit, flavours, format, diplomacy_text, scientific_leader_count, scientific_leaders)

	// The vtable's slots (thiscall). The base class has the first eight, the
	// scenario's class all nine; its name getters also set the grammar's
	// gender and plurality for the text that follows [guess].
	enum Slot : uint32_t {
		has_trait_slot = 0x00,               // (trait) -> 0 or 1, its bit of traits
		get_traits = 0x04,              // () -> traits
		get_adjective_slot = 0x08,           // () -> &adjective
		get_name_slot = 0x0c,                // () -> &name
		get_leader_name = 0x10,         // () -> &leader_name
		get_leader_title = 0x14,        // () -> &leader_title
		get_noun_slot = 0x18,                // () -> &noun
		get_free_tech_slot = 0x1c,           // (i) -> free_techs[i]
		effective_aggression_slot = 0x20,    // () -> aggression adjusted by the game's difficulty and aggression setting, -2 to 2
	};
	static constexpr uint32_t base_slot_count = 8;
	static constexpr uint32_t slot_count = 9;
	// The trait that has_trait takes for seafaring civilizations, whose sea
	// units have a move more (C3X's bit 7, RBF_Seafaring).
	static constexpr uint32_t seafaring = 7;

	// The format the reader converts a record of 0 to: such a record kept the
	// flavours in bits 8 to 14 of traits, which it moves to 0 to 6.
	static constexpr int32_t current_format = 3;
	static constexpr uint32_t old_flavours = 0x7f00;
	// The most records the section's reader keeps.
	static constexpr int32_t most = 32;
	CIV3_VIRTUAL(effective_aggression, effective_aggression_slot, int32_t())
	CIV3_VIRTUAL(get_adjective, get_adjective_slot, gaddr<const char>())
	CIV3_VIRTUAL(get_free_tech, get_free_tech_slot, int32_t(int32_t))
	CIV3_VIRTUAL(get_leader_name_text, get_leader_name, gaddr<const char>())
	CIV3_VIRTUAL(get_leader_title_text, get_leader_title, gaddr<const char>())
	CIV3_VIRTUAL(get_name, get_name_slot, gaddr<const char>())
	CIV3_VIRTUAL(get_noun, get_noun_slot, gaddr<const char>())
	CIV3_VIRTUAL(has_trait, has_trait_slot, uint32_t(int32_t))
};

namespace civilization {

int32_t read(rc::Cpu& c, Civilization r, gaddr<CrtFile> file);

// write(file): the record's length and fields (writer.h), as its reader
// reads them. Returns fseek's result.
int32_t write(rc::Cpu& c, Civilization r, gaddr<CrtFile> file);
// A colour scheme's colour, dark [guess: by its place between the
// civilization's 0x42 and the bright 0x44], bright and text colours as
// pixels of the screen's format, methods whose record is unread; the player
// that plays the civilization, or -1; and its bit of the game's races in
// play, not 0 where one does (civ3/game/player_names.cpp).
uint32_t civ_color(rc::Cpu& c, Civilization unread, int32_t scheme);
uint32_t dark_color(rc::Cpu& c, Civilization unread, int32_t scheme);
uint32_t color(rc::Cpu& c, Civilization unread, int32_t scheme);
uint32_t text_color(rc::Cpu& c, Civilization unread, int32_t scheme);
int32_t player(rc::Cpu& c, Civilization r);
uint32_t in_play(rc::Cpu& c, Civilization r);

} // namespace civilization

} // namespace civ3::biq

CIV3_NATIVE(thiscall, civ3::biq::civilization::write, biq_civilization_write);
CIV3_NATIVE(thiscall, civ3::biq::civilization::civ_color, civilization_civ_color);
CIV3_NATIVE(thiscall, civ3::biq::civilization::dark_color, civilization_dark_color);
CIV3_NATIVE(thiscall, civ3::biq::civilization::color, civilization_color);
CIV3_NATIVE(thiscall, civ3::biq::civilization::text_color, civilization_text_color);
CIV3_NATIVE(thiscall, civ3::biq::civilization::player, race_player);
CIV3_NATIVE(thiscall, civ3::biq::civilization::in_play, race_in_play);
CIV3_NATIVE(thiscall, civ3::biq::civilization::read, biq_civilization_read);
