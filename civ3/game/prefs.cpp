// The game's preferences (civ3/include/civ3/game/prefs.h).

#include "civ3/game/image_strings.h"
#include "civ3/engine/state.h"
#include "civ3/image_strings.h"
#include "civ3/source_literals.h"
#include "civ3/engine/text.h"
#include "civ3/exe_names.h"
#include "civ3/globals.h"
#include "civ3/game/prefs.h"

#include "civ3/engine/files.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/text.h"
#include "platform/ini.h"
#include "civ3/game/state.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <string>

namespace civ3::image_strings {
namespace {

CIV3_GLOBAL_INIT(prefs_section, prefs_section, const char*, str_prefs_section_text.ptr());

} // namespace
} // namespace civ3::image_strings

namespace {
namespace source_literals {

CIV3_STRING(prefs_format_key, "Prefs Format");

} // namespace source_literals
} // namespace

namespace {
using civ3::WorldCharacteristics;
using civ3::NewGame;
// The guest string in place: every caller is done with it before the game
// writes guest memory again, and put copies before it writes.
std::string_view text(const char* a) { return civ3::cstr::view(a); }

// strcpy's: the bytes and the NUL.
void put(char* to, std::string_view s) { civ3::cstr::copy(to, s); }

std::string_view file(civ3::GameState& rules_state) { return text(rules_state.prefs_file); }
std::string_view section() { return text(::civ3::image_strings::prefs_section()); }
std::string_view format_key() { return text(::source_literals::prefs_format_key.ptr()); }
char* value_buffer() { return civ3::prefs_value(); }

// GetPrivateProfileStringA's into the value buffer of its 0x100 bytes: the
// key's value, or the default without the spaces at its end, cut to 0xff
// bytes.
void profile_string(civ3::GameState& rules_state, std::string_view key, std::string_view def) {
	if (const auto v = platform::ini::get(file(rules_state), section(), key)) {
		put(value_buffer(), std::string_view(*v).substr(0, 0xff));
		return;
	}
	put(value_buffer(), def.substr(0, def.find_last_not_of(' ') + 1).substr(0, 0xff));
}

// The reader's line, its next reset to it, as the originals leave them.
char* line() {
	civ3::TextReader* reader = &civ3::the_text_reader();
	reader->next = reader->line;
	return reader->line;
}

// atoi's in the C locale: white space, a sign and the digits, wrapping.
int32_t number(char* s) {
	const char* const text = s;
	const auto at = [&](uint32_t k) { return static_cast<uint8_t>(text[k]); };
	uint32_t k = 0;
	uint8_t ch = at(k);
	while (ch == ' ' || (ch >= '\t' && ch <= '\r')) ch = at(++k);
	const uint8_t sign = ch;
	if (sign == '-' || sign == '+') ch = at(++k);
	uint32_t total = 0;
	for (; ch >= '0' && ch <= '9'; ch = at(++k)) total = total * 10 + ch - '0';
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
int32_t read_number(civ3::GameState& rules_state, std::string_view key, int32_t value, int32_t flag) {
	const std::string def = std::to_string(value);
	put(civ3::temp_str().ptr(), def);
	if (flag) put(value_buffer(), def);
	else profile_string(rules_state, key, def);
	return number(line());
}

char* read_text(civ3::GameState& rules_state, std::string_view key, const char* value, int32_t flag) {
	bool ask = false;
	if (!flag) {
		profile_string(rules_state, format_key(), "0");
		ask = number(value_buffer()) == 2;
	}
	if (ask) profile_string(rules_state, key, text(value));
	else put(value_buffer(), text(value));
	return line();
}

uint32_t write_number(civ3::GameState& rules_state, std::string_view key, uint32_t value, int32_t bits) {
	const std::string s = bits ? bits_of(value) : std::to_string(static_cast<int32_t>(value));
	put(civ3::temp_str().ptr(), s);
	return platform::ini::set(file(rules_state), section(), key, s);
}

uint32_t write_text(civ3::GameState& rules_state, std::string_view key, std::string_view value) {
	return platform::ini::set(file(rules_state), section(), key, value);
}

// The new-game setup's keys (game.h's NewGame), which
// its reader and its writer both go through in this order, but for "Prefs
// Format": the reader reads it after the first three, the writer writes it
// before them. A number is read with read_int and a text or a dword of bits
// with read_string, which asks the file only where the format is 2; the
// value is then the text reader's field of what was read, up to a comma: a
// number by the reader's prefixes ("0x", "0b", "0d", otherwise atoi), bits
// as "0" and "1" from the highest, a text cut to its field.
enum class Kind : uint8_t { number, bits, text };

struct Key {
	std::string_view name;
	Kind kind;
	int32_t value = 0;
	uint32_t count = 1;
	uint32_t (*load_number)(NewGame*, uint32_t) = nullptr;
	void (*store_number)(NewGame*, uint32_t, uint32_t) = nullptr;
	int32_t (*world_default)(WorldCharacteristics*) = nullptr;
	const char* default_text{};
	const char* (*load_text)(NewGame*) = nullptr;
	void (*store_text)(NewGame*, std::string_view) = nullptr;
};

template <auto Member>
auto& number_field(NewGame* setup, uint32_t i) {
	if constexpr (std::is_array_v<std::remove_reference_t<decltype(setup->*Member)>>) return (setup->*Member)[static_cast<int32_t>(i)];
	else return setup->*Member;
}

template <auto Member>
constexpr Key number_key(std::string_view name, int32_t value, uint32_t count = 1, Kind kind = Kind::number) {
	return {name, kind, value, count,
		[](NewGame* setup, uint32_t i) { return static_cast<uint32_t>(number_field<Member>(setup, i)); },
		[](NewGame* setup, uint32_t i, uint32_t bits) {
			using Value = std::remove_cvref_t<decltype(number_field<Member>(setup, i))>;
			number_field<Member>(setup, i) = static_cast<Value>(bits);
		}};
}

template <auto Member, auto World>
constexpr Key setting_key(std::string_view name) {
	Key key = number_key<Member>(name, 0);
	key.world_default = [](WorldCharacteristics* world) { return static_cast<int32_t>(world->*World); };
	return key;
}

template <auto Member>
constexpr Key bits_key(std::string_view name, uint32_t value) {
	return number_key<Member>(name, static_cast<int32_t>(value), 1, Kind::bits);
}

template <auto Member, bool FullLength = false>
constexpr Key text_key(std::string_view name, const char* value) {
	return {.name = name, .kind = Kind::text, .default_text = value,
		.load_text = [](NewGame* setup) { return static_cast<const char*>((setup->*Member).ptr()); },
		.store_text = [](NewGame* setup, std::string_view text) {
			if constexpr (FullLength) (setup->*Member).assign_n(text, sizeof(setup->*Member));
			else (setup->*Member).assign_padded(text);
		}};
}

constexpr Key head[] = {
	number_key<&NewGame::difficulty>("Difficulty", 0),
	number_key<&NewGame::aggression>("Aggression", 2),
	number_key<&NewGame::top_menu>("Top Menu", 1),
};

const Key keys[] = {
	number_key<&NewGame::factions>("Faction", -1, 31),
	number_key<&NewGame::cities_to_eliminate>("num cities to eliminate", 1),
	number_key<&NewGame::one_city_culture>("one city culture to win", 20000),
	number_key<&NewGame::all_cities_culture>("all cities culture to win", 100000),
	number_key<&NewGame::domination_terrain>("domination pct terrain", 66),
	number_key<&NewGame::domination_population>("domination % pop", 66),
	number_key<&NewGame::points_wonders>("building wonders", 10),
	number_key<&NewGame::points_kills>("killing units", 10),
	number_key<&NewGame::points_advances>("researching advances", 5),
	number_key<&NewGame::points_cities>("capture cities", 100),
	number_key<&NewGame::points_locations>("holding vp locations", 25),
	number_key<&NewGame::points_princess>("capturing princess", 1000),
	number_key<&NewGame::victory_point_limit>("Victory Point Limit", 50000),
	number_key<&NewGame::turn_limit>("Turn Limit", 540),
	bits_key<&NewGame::preferences>("Preferences", 0x0198a7fe),
	bits_key<&NewGame::rules>("Rules", 0x000481df),
	number_key<&NewGame::main_volume>("Main Volume", 127),
	number_key<&NewGame::sound_volume>("Sound Volume", 127),
	number_key<&NewGame::music_volume>("Music Volume", 127),
	bits_key<&NewGame::clean_map>("CleanMap", 0x0001ae80),
	bits_key<&NewGame::governor>("Governor", 0),
	bits_key<&NewGame::governor_never>("Gov Prod Never", 0x00000018),
	bits_key<&NewGame::governor_often>("Gov Prod Often", 0),
	text_key<&NewGame::leader_name>("CustomLeaderName", ::civ3::image_strings::ansi_empty.ptr()),
	text_key<&NewGame::leader_title>("CustomLeaderTitle", ::civ3::image_strings::ansi_empty.ptr()),
	text_key<&NewGame::formal_name>("CustomFormalName", ::civ3::image_strings::ansi_empty.ptr()),
	text_key<&NewGame::noun>("CustomNoun", ::civ3::image_strings::ansi_empty.ptr()),
	text_key<&NewGame::adjective>("CustomAdjective", ::civ3::image_strings::ansi_empty.ptr()),
	number_key<&NewGame::gender>("CustomGender", 0),
	setting_key<&NewGame::aridity, &WorldCharacteristics::aridity>("WorldAridity"),
	setting_key<&NewGame::barbarian_activity, &WorldCharacteristics::chosen_barbarian_activity>("BarbarianActivity"),
	setting_key<&NewGame::landmass, &WorldCharacteristics::landmass>("WorldLandmass"),
	setting_key<&NewGame::ocean_coverage, &WorldCharacteristics::ocean_coverage>("WorldOceanCoverage"),
	setting_key<&NewGame::temperature, &WorldCharacteristics::temperature>("WorldTemperature"),
	setting_key<&NewGame::age, &WorldCharacteristics::age>("WorldAge"),
	setting_key<&NewGame::world_size, &WorldCharacteristics::world_size>("WorldSize"),
	number_key<&NewGame::seed>("WorldSeed", 0),
	// A plain strncpy of 10 bytes: a name that long keeps no NUL, and the
	// writer's value then runs on into the bytes after it.
	text_key<&NewGame::seed_name, true>("WorldSeedName", ::civ3::source_literals::str_zero.ptr()),
	setting_key<&NewGame::final_aridity, &WorldCharacteristics::final_aridity>("ActualWorldAridity"),
	setting_key<&NewGame::final_barbarian_activity, &WorldCharacteristics::barbarian_activity>("ActualBarbarianActivity"),
	setting_key<&NewGame::final_landmass, &WorldCharacteristics::final_landmass>("ActualWorldLandmass"),
	setting_key<&NewGame::final_ocean_coverage, &WorldCharacteristics::final_ocean_coverage>("ActualWorldOceanCoverage"),
	setting_key<&NewGame::final_temperature, &WorldCharacteristics::final_temperature>("ActualWorldTemperature"),
	setting_key<&NewGame::final_age, &WorldCharacteristics::final_age>("ActualWorldAge"),
	// The size as chosen, as the map has no other.
	setting_key<&NewGame::final_world_size, &WorldCharacteristics::world_size>("ActualWorldSize"),
	number_key<&NewGame::final_civs>("ActualCiv", -1, 31),
	number_key<&NewGame::seafaring>("Seafaring", 0),
};

std::string key_name(const Key& k, uint32_t i) {
	std::string name(k.name);
	if (k.count > 1) name += std::to_string(i);
	return name;
}

void read_key(civ3::GameState& rules_state, NewGame* setup, const Key& k, int32_t reset) {
	for (uint32_t i = 0; i < k.count; ++i) {
		const std::string key = key_name(k, i);
		switch (k.kind) {
		case Kind::number: {
			const int32_t def = k.world_default ? k.world_default(&rules_state.scenario.map.world) : k.value;
			read_number(rules_state, key, def, reset);
			k.store_number(setup, i, civ3::engine::text_read_number());
			break;
		}
		case Kind::bits:
			// The default's text is the game's temporary string.
			put(civ3::temp_str().ptr(), bits_of(static_cast<uint32_t>(k.value)));
			read_text(rules_state, key, civ3::temp_str().ptr(), reset);
			k.store_number(setup, i, civ3::engine::text_read_bits());
			break;
		case Kind::text:
			read_text(rules_state, key, k.default_text, reset);
			k.store_text(setup, civ3::cstr::view((civ3::engine::text_read_field())));
			break;
		}
	}
}

void write_key(civ3::GameState& rules_state, NewGame* setup, const Key& k) {
	for (uint32_t i = 0; i < k.count; ++i) {
		const std::string key = key_name(k, i);
		if (k.kind == Kind::text) write_text(rules_state, key, text(k.load_text(setup)));
		else write_number(rules_state, key, k.load_number(setup, i), k.kind == Kind::bits);
	}
}

} // namespace

int32_t civ3::prefs::read_int(civ3::GameState& rules_state, const char* key, int32_t value, int32_t flag) {
	return read_number(rules_state, text(key), value, flag);
}

char* civ3::prefs::read_string(civ3::GameState& rules_state, const char* key, const char* value, int32_t flag) {
	return read_text(rules_state, text(key), value, flag);
}

uint32_t civ3::prefs::write_int(civ3::GameState& rules_state, const char* key, uint32_t value, int32_t bits) {
	return write_number(rules_state, text(key), value, bits);
}

uint32_t civ3::prefs::write_string(civ3::GameState& rules_state, const char* key, const char* value) {
	return write_text(rules_state, text(key), text(value));
}

int32_t civ3::prefs::read_and_write_int(civ3::GameState& rules_state, const char* key, int32_t value) {
	const int32_t v = read_int(rules_state, key, value, 0);
	write_int(rules_state, key, static_cast<uint32_t>(v), 0);
	return v;
}

int32_t civ3::prefs::peek_int(civ3::GameState& rules_state, const char* key, int32_t value) {
	const auto v = platform::ini::get(file(rules_state), section(), text(key));
	if (!v) return value;
	std::string s = v->substr(0, 0xff);
	return number(s.data());
}

bool civ3::prefs::put_int(civ3::GameState& rules_state, const char* key, int32_t value) {
	return platform::ini::set(file(rules_state), section(), text(key), std::to_string(value));
}

void civ3::prefs::read_setup(civ3::GameState& rules_state, int32_t reset) {
	NewGame* setup = &rules_state.new_game;
	for (const Key& k : head) read_key(rules_state, setup, k, reset);
	// The file's format, whatever `reset`: the top menu of a file of
	// format 1 is one more.
	if (read_number(rules_state, format_key(), 2, 0) == 1) setup->top_menu += 1;
	for (const Key& k : keys) read_key(rules_state, setup, k, reset);
	rules_state.game.preferences |= setup->preferences;
}

void civ3::prefs::write_setup(civ3::GameState& rules_state) {
	NewGame* setup = &rules_state.new_game;
	setup->preferences = rules_state.game.preferences;
	write_number(rules_state, format_key(), 2, 0);
	for (const Key& k : head) write_key(rules_state, setup, k);
	for (const Key& k : keys) write_key(rules_state, setup, k);
}

