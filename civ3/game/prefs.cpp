// The game's preferences (civ3/include/civ3/game/prefs.h).

#include "civ3/game/prefs.h"

#include "civ3/engine/files.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/override.h"
#include "platform/ini.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <string>

CIV3_HAND_WRITTEN(text_read_field);
CIV3_HAND_WRITTEN(text_read_number);
CIV3_HAND_WRITTEN(text_read_bits);

namespace {

using civ3::gaddr;
using civ3::NewGame;
using rc::Cpu;

std::string text(const Cpu& c, uint32_t a) { return civ3::ptr(c, a); }

// strcpy's: the bytes and the NUL.
void put(Cpu& c, uint32_t to, std::string_view s) {
	std::memcpy(civ3::ptr(c, to), s.data(), s.size());
	rc::wr8(c.mem, to + static_cast<uint32_t>(s.size()), 0);
	RC_AUDIT_WRITE(to, static_cast<uint32_t>(s.size() + 1));
}

std::string file(const Cpu& c) { return text(c, rc::rd32(c.mem, civ3::globals::prefs_file)); }
std::string section(const Cpu& c) { return text(c, rc::rd32(c.mem, civ3::globals::prefs_section)); }
std::string format_key(const Cpu& c) { return text(c, civ3::globals::prefs_format_key); }
uint32_t value_buffer(const Cpu& c) { return rc::rd32(c.mem, civ3::globals::prefs_value); }

// GetPrivateProfileStringA's into the value buffer of its 0x100 bytes: the
// key's value, or the default without the spaces at its end, cut to 0xff
// bytes.
void profile_string(Cpu& c, const std::string& key, std::string def) {
	auto v = platform::ini::get(c, file(c), section(c), key);
	if (!v) {
		def.erase(def.find_last_not_of(' ') + 1);
		v = std::move(def);
	}
	put(c, value_buffer(c), std::string_view(*v).substr(0, 0xff));
}

// The reader's line, its next reset to it, as the originals leave them.
uint32_t line(Cpu& c) {
	const civ3::TextReader reader(c, civ3::globals::text_reader);
	reader.next().set(reader.line().get());
	return reader.line().get();
}

// atoi's in the C locale: white space, a sign and the digits, wrapping.
int32_t number(const Cpu& c, uint32_t s) {
	const char* p = civ3::ptr(c, s);
	while (*p == ' ' || (*p >= '\t' && *p <= '\r')) ++p;
	const char sign = *p;
	if (sign == '-' || sign == '+') ++p;
	uint32_t total = 0;
	for (; *p >= '0' && *p <= '9'; ++p) total = total * 10 + static_cast<uint32_t>(*p - '0');
	return static_cast<int32_t>(sign == '-' ? 0 - total : total);
}

// The 32 bits as "1" and "0", from the highest.
std::string bits_of(uint32_t value) {
	std::string s;
	for (int i = 31; i >= 0; --i) s += value >> i & 1 ? '1' : '0';
	return s;
}

// The functions of prefs.h by the key's text, as the setup's keys (below)
// have it; a string's default is a guest string still, which the original's
// read reads after the format's value has gone into the buffer.
int32_t read_number(Cpu& c, const std::string& key, int32_t value, int32_t flag) {
	const std::string def = std::to_string(value);
	put(c, civ3::globals::temp_str, def);
	if (flag) put(c, value_buffer(c), def);
	else profile_string(c, key, def);
	return number(c, line(c));
}

uint32_t read_text(Cpu& c, const std::string& key, uint32_t value, int32_t flag) {
	bool ask = false;
	if (!flag) {
		profile_string(c, format_key(c), "0");
		ask = number(c, value_buffer(c)) == 2;
	}
	if (ask) profile_string(c, key, text(c, value));
	else put(c, value_buffer(c), text(c, value));
	return line(c);
}

uint32_t write_number(Cpu& c, const std::string& key, uint32_t value, int32_t bits) {
	const std::string s = bits ? bits_of(value) : std::to_string(static_cast<int32_t>(value));
	put(c, civ3::globals::temp_str, s);
	return platform::ini::set(c, file(c), section(c), key, s);
}

uint32_t write_text(Cpu& c, const std::string& key, const std::string& value) {
	return platform::ini::set(c, file(c), section(c), key, value);
}

// The new-game setup's keys (game.h's NewGame, docs/re/exe-os.md, 4), which
// its reader and its writer both go through in this order, but for "Prefs
// Format": the reader reads it after the first three, the writer writes it
// before them. A number is read with read_int and a text or a dword of bits
// with read_string, which asks the file only where the format is 2; the
// value is then the text reader's field of what was read, up to a comma: a
// number by the reader's prefixes ("0x", "0b", "0d", otherwise atoi), bits
// as "0" and "1" from the highest, a text cut to its field.
enum class Kind : uint8_t { number, bits, text };

constexpr uint32_t no_world = 0xffffffff;

struct Key {
	std::string_view name;
	Kind kind;
	uint32_t field;                      // the offset in the setup
	int32_t value = 0;                   // a number's default, or the bits of a dword of bits'
	uint32_t world = no_world;           // a number whose default is the map's setting at this offset
	uint32_t count = 1;                  // the keys <name>0 to <name><count - 1>, an array of dwords
	uint32_t default_text = 0;           // a text's default, a string of the image's
	void (*set)(NewGame, std::string_view) = nullptr; // a text's copy of the field
};

using L = civ3::NewGameLayout;
using W = civ3::WorldCharacteristicsLayout;

constexpr Key int_key(std::string_view name, size_t field, int32_t value) {
	return {name, Kind::number, static_cast<uint32_t>(field), value};
}
constexpr Key ints_key(std::string_view name, size_t field, int32_t value, uint32_t count) {
	return {name, Kind::number, static_cast<uint32_t>(field), value, no_world, count};
}
constexpr Key setting_key(std::string_view name, size_t field, size_t world) {
	return {name, Kind::number, static_cast<uint32_t>(field), 0, static_cast<uint32_t>(world)};
}
constexpr Key bits_key(std::string_view name, size_t field, uint32_t value) {
	return {name, Kind::bits, static_cast<uint32_t>(field), static_cast<int32_t>(value)};
}
constexpr Key text_key(std::string_view name, size_t field, uint32_t value, void (*set)(NewGame, std::string_view)) {
	return {name, Kind::text, static_cast<uint32_t>(field), 0, no_world, 1, value, set};
}

constexpr Key head[] = {
	int_key("Difficulty", offsetof(L, difficulty), 0),
	int_key("Aggression", offsetof(L, aggression), 2),
	int_key("Top Menu", offsetof(L, top_menu), 1),
};

constexpr Key keys[] = {
	ints_key("Faction", offsetof(L, factions), -1, 31),
	int_key("num cities to eliminate", offsetof(L, cities_to_eliminate), 1),
	int_key("one city culture to win", offsetof(L, one_city_culture), 20000),
	int_key("all cities culture to win", offsetof(L, all_cities_culture), 100000),
	int_key("domination pct terrain", offsetof(L, domination_terrain), 66),
	int_key("domination % pop", offsetof(L, domination_population), 66),
	int_key("building wonders", offsetof(L, points_wonders), 10),
	int_key("killing units", offsetof(L, points_kills), 10),
	int_key("researching advances", offsetof(L, points_advances), 5),
	int_key("capture cities", offsetof(L, points_cities), 100),
	int_key("holding vp locations", offsetof(L, points_locations), 25),
	int_key("capturing princess", offsetof(L, points_princess), 1000),
	int_key("Victory Point Limit", offsetof(L, victory_point_limit), 50000),
	int_key("Turn Limit", offsetof(L, turn_limit), 540),
	bits_key("Preferences", offsetof(L, preferences), 0x0198a7fe),
	bits_key("Rules", offsetof(L, rules), 0x000481df),
	int_key("Main Volume", offsetof(L, main_volume), 127),
	int_key("Sound Volume", offsetof(L, sound_volume), 127),
	int_key("Music Volume", offsetof(L, music_volume), 127),
	bits_key("CleanMap", offsetof(L, clean_map), 0x0001ae80),
	bits_key("Governor", offsetof(L, governor), 0),
	bits_key("Gov Prod Never", offsetof(L, governor_never), 0x00000018),
	bits_key("Gov Prod Often", offsetof(L, governor_often), 0),
	text_key("CustomLeaderName", offsetof(L, leader_name), civ3::globals::ansi_empty,
	         [](NewGame g, std::string_view s) { g.leader_name().set(s); }),
	text_key("CustomLeaderTitle", offsetof(L, leader_title), civ3::globals::ansi_empty,
	         [](NewGame g, std::string_view s) { g.leader_title().set(s); }),
	text_key("CustomFormalName", offsetof(L, formal_name), civ3::globals::ansi_empty,
	         [](NewGame g, std::string_view s) { g.formal_name().set(s); }),
	text_key("CustomNoun", offsetof(L, noun), civ3::globals::ansi_empty,
	         [](NewGame g, std::string_view s) { g.noun().set(s); }),
	text_key("CustomAdjective", offsetof(L, adjective), civ3::globals::ansi_empty,
	         [](NewGame g, std::string_view s) { g.adjective().set(s); }),
	int_key("CustomGender", offsetof(L, gender), 0),
	setting_key("WorldAridity", offsetof(L, aridity), offsetof(W, aridity)),
	setting_key("BarbarianActivity", offsetof(L, barbarian_activity), offsetof(W, chosen_barbarian_activity)),
	setting_key("WorldLandmass", offsetof(L, landmass), offsetof(W, landmass)),
	setting_key("WorldOceanCoverage", offsetof(L, ocean_coverage), offsetof(W, ocean_coverage)),
	setting_key("WorldTemperature", offsetof(L, temperature), offsetof(W, temperature)),
	setting_key("WorldAge", offsetof(L, age), offsetof(W, age)),
	setting_key("WorldSize", offsetof(L, world_size), offsetof(W, world_size)),
	int_key("WorldSeed", offsetof(L, seed), 0),
	// A plain strncpy of 10 bytes: a name that long keeps no NUL, and the
	// writer's value then runs on into the bytes after it.
	text_key("WorldSeedName", offsetof(L, seed_name), civ3::globals::str_zero,
	         [](NewGame g, std::string_view s) { g.seed_name().strncpy(s); }),
	setting_key("ActualWorldAridity", offsetof(L, final_aridity), offsetof(W, final_aridity)),
	setting_key("ActualBarbarianActivity", offsetof(L, final_barbarian_activity), offsetof(W, barbarian_activity)),
	setting_key("ActualWorldLandmass", offsetof(L, final_landmass), offsetof(W, final_landmass)),
	setting_key("ActualWorldOceanCoverage", offsetof(L, final_ocean_coverage), offsetof(W, final_ocean_coverage)),
	setting_key("ActualWorldTemperature", offsetof(L, final_temperature), offsetof(W, final_temperature)),
	setting_key("ActualWorldAge", offsetof(L, final_age), offsetof(W, final_age)),
	// The size as chosen, as the map has no other.
	setting_key("ActualWorldSize", offsetof(L, final_world_size), offsetof(W, world_size)),
	ints_key("ActualCiv", offsetof(L, final_civs), -1, 31),
	int_key("Seafaring", offsetof(L, seafaring), 0),
};

std::string key_name(const Key& k, uint32_t i) {
	std::string name(k.name);
	if (k.count > 1) name += std::to_string(i);
	return name;
}

civ3::Field<uint32_t> dword(Cpu& c, NewGame setup, const Key& k, uint32_t i) {
	return {c.mem, setup.addr + k.field + 4 * i};
}

void read_key(Cpu& c, NewGame setup, const Key& k, int32_t reset) {
	for (uint32_t i = 0; i < k.count; ++i) {
		const std::string key = key_name(k, i);
		switch (k.kind) {
		case Kind::number: {
			const int32_t def = k.world == no_world
			                        ? k.value
			                        : static_cast<int32_t>(rc::rd32(c.mem, civ3::the_map(c).world().addr + k.world));
			read_number(c, key, def, reset);
			dword(c, setup, k, i) = civ3::call(c, civ3_text_read_number);
			break;
		}
		case Kind::bits:
			// The default's text is the game's temporary string.
			put(c, civ3::globals::temp_str, bits_of(static_cast<uint32_t>(k.value)));
			read_text(c, key, civ3::globals::temp_str, reset);
			dword(c, setup, k, i) = civ3::call(c, civ3_text_read_bits);
			break;
		case Kind::text:
			read_text(c, key, k.default_text, reset);
			k.set(setup, civ3::ptr(c, civ3::call(c, civ3_text_read_field)));
			break;
		}
	}
}

void write_key(Cpu& c, NewGame setup, const Key& k) {
	for (uint32_t i = 0; i < k.count; ++i) {
		const std::string key = key_name(k, i);
		if (k.kind == Kind::text) write_text(c, key, text(c, setup.addr + k.field));
		else write_number(c, key, dword(c, setup, k, i), k.kind == Kind::bits);
	}
}

} // namespace

int32_t civ3::prefs::read_int(Cpu& c, gaddr<const char> key, int32_t value, int32_t flag) {
	return read_number(c, text(c, key.addr), value, flag);
}

civ3::gaddr<char> civ3::prefs::read_string(Cpu& c, gaddr<const char> key, gaddr<const char> value, int32_t flag) {
	return read_text(c, text(c, key.addr), value.addr, flag);
}

uint32_t civ3::prefs::write_int(Cpu& c, gaddr<const char> key, uint32_t value, int32_t bits) {
	return write_number(c, text(c, key.addr), value, bits);
}

uint32_t civ3::prefs::write_string(Cpu& c, gaddr<const char> key, gaddr<const char> value) {
	return write_text(c, text(c, key.addr), text(c, value.addr));
}

int32_t civ3::prefs::read_and_write_int(Cpu& c, gaddr<const char> key, int32_t value) {
	const int32_t v = civ3::direct<read_int>(c, key, value, 0);
	civ3::direct<write_int>(c, key, static_cast<uint32_t>(v), 0);
	return v;
}

void civ3::prefs::read_setup(Cpu& c, int32_t reset) {
	const NewGame setup = the_new_game(c);
	for (const Key& k : head) read_key(c, setup, k, reset);
	// The file's format, whatever `reset`: the top menu of a file of
	// format 1 is one more.
	if (read_number(c, format_key(c), 2, 0) == 1) setup.top_menu() += 1;
	for (const Key& k : keys) read_key(c, setup, k, reset);
	the_game(c).preferences() |= setup.preferences();
}

void civ3::prefs::write_setup(Cpu& c) {
	const NewGame setup = the_new_game(c);
	setup.preferences() = the_game(c).preferences();
	write_number(c, format_key(c), 2, 0);
	for (const Key& k : head) write_key(c, setup, k);
	for (const Key& k : keys) write_key(c, setup, k);
}

CIV3_ADAPTER(prefs_read_int, civ3::prefs::read_int);
CIV3_ADAPTER(prefs_read_string, civ3::prefs::read_string);
CIV3_ADAPTER(prefs_write_int, civ3::prefs::write_int);
CIV3_ADAPTER(prefs_write_string, civ3::prefs::write_string);
CIV3_ADAPTER(prefs_read_and_write_int, civ3::prefs::read_and_write_int);
CIV3_ADAPTER(prefs_read_setup, civ3::prefs::read_setup);
CIV3_ADAPTER(prefs_write_setup, civ3::prefs::write_setup);
