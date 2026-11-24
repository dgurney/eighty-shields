// The game's preferences (civ3/include/civ3/game/prefs.h).

#include "civ3/game/image_strings.h"
#include "civ3/image_strings.h"
#include "civ3/source_literals.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/guest/override.h"
#include "civ3/guest/bytes.h"
#include "civ3/game/prefs.h"

#include "civ3/engine/files.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "platform/ini.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <string>

namespace {
namespace source_literals {

CIV3_STRING(prefs_format_key, "Prefs Format");

} // namespace source_literals
} // namespace


namespace {

using civ3::Bytes;
using civ3::gaddr;
using civ3::WorldCharacteristics;
using civ3::NewGame;
using rc::Cpu;

std::string text(const Cpu& c, uint32_t a) { return std::string(Bytes(c, a).str()); }

// strcpy's: the bytes and the NUL.
void put(Cpu& c, uint32_t to, std::string_view s) {
	const std::string terminated(s);
	Bytes(c, to).copy(terminated.c_str(), terminated.size() + 1);
}

std::string file(const Cpu& c) { return text(c, ::civ3::image_strings::prefs_file(c).get()); }
std::string section(const Cpu& c) { return text(c, ::civ3::image_strings::prefs_section(c).get()); }
std::string format_key(const Cpu& c) { return text(c, ::source_literals::prefs_format_key.ptr().addr); }
CIV3_GLOBAL(prefs_value, prefs_value, gaddr<char>);
uint32_t value_buffer(const Cpu& c) { return prefs_value(c).get(); }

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
	const civ3::TextReader reader = civ3::the_text_reader(c);
	reader.next().set(reader.line().get());
	return reader.line().get();
}

// atoi's in the C locale: white space, a sign and the digits, wrapping.
int32_t number(const Cpu& c, uint32_t s) {
	const Bytes bytes(c, s);
	uint32_t at = 0;
	uint8_t ch = bytes.at<uint8_t>(at);
	while (ch == ' ' || (ch >= '\t' && ch <= '\r')) ch = bytes.at<uint8_t>(++at);
	const uint8_t sign = ch;
	if (sign == '-' || sign == '+') ch = bytes.at<uint8_t>(++at);
	uint32_t total = 0;
	for (; ch >= '0' && ch <= '9'; ch = bytes.at<uint8_t>(++at)) total = total * 10 + ch - '0';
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
	put(c, civ3::temp_str(c).addr, def);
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
	put(c, civ3::temp_str(c).addr, s);
	return platform::ini::set(c, file(c), section(c), key, s);
}

uint32_t write_text(Cpu& c, const std::string& key, const std::string& value) {
	return platform::ini::set(c, file(c), section(c), key, value);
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
	uint32_t (*load_number)(NewGame, uint32_t) = nullptr;
	void (*store_number)(NewGame, uint32_t, uint32_t) = nullptr;
	int32_t (*world_default)(WorldCharacteristics) = nullptr;
	gaddr<const char> default_text{};
	gaddr<const char> (*load_text)(NewGame) = nullptr;
	void (*store_text)(NewGame, std::string_view) = nullptr;
};

template <auto Member>
auto number_field(NewGame setup, uint32_t i) {
	if constexpr (requires { (setup.*Member)()[i]; }) return (setup.*Member)()[i];
	else return (setup.*Member)();
}

template <auto Member>
constexpr Key number_key(std::string_view name, int32_t value, uint32_t count = 1, Kind kind = Kind::number) {
	return {name, kind, value, count,
		[](NewGame setup, uint32_t i) { return static_cast<uint32_t>(number_field<Member>(setup, i).get()); },
		[](NewGame setup, uint32_t i, uint32_t bits) {
			using Value = decltype(number_field<Member>(setup, i).get());
			number_field<Member>(setup, i) = static_cast<Value>(bits);
		}};
}

template <auto Member, auto World>
constexpr Key setting_key(std::string_view name) {
	Key key = number_key<Member>(name, 0);
	key.world_default = [](WorldCharacteristics world) { return static_cast<int32_t>((world.*World)().get()); };
	return key;
}

template <auto Member>
constexpr Key bits_key(std::string_view name, uint32_t value) {
	return number_key<Member>(name, static_cast<int32_t>(value), 1, Kind::bits);
}

template <auto Member, bool FullLength = false>
constexpr Key text_key(std::string_view name, gaddr<const char> value) {
	return {.name = name, .kind = Kind::text, .default_text = value,
		.load_text = [](NewGame setup) { return gaddr<const char>((setup.*Member)().addr); },
		.store_text = [](NewGame setup, std::string_view text) {
			if constexpr (FullLength) (setup.*Member)().strncpy(text);
			else (setup.*Member)().set(text);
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
	text_key<&NewGame::leader_name>("CustomLeaderName", ::civ3::image_strings::ansi_empty.ptr().addr),
	text_key<&NewGame::leader_title>("CustomLeaderTitle", ::civ3::image_strings::ansi_empty.ptr().addr),
	text_key<&NewGame::formal_name>("CustomFormalName", ::civ3::image_strings::ansi_empty.ptr().addr),
	text_key<&NewGame::noun>("CustomNoun", ::civ3::image_strings::ansi_empty.ptr().addr),
	text_key<&NewGame::adjective>("CustomAdjective", ::civ3::image_strings::ansi_empty.ptr().addr),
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
	text_key<&NewGame::seed_name, true>("WorldSeedName", ::civ3::source_literals::str_zero.ptr().addr),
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

void read_key(Cpu& c, NewGame setup, const Key& k, int32_t reset) {
	for (uint32_t i = 0; i < k.count; ++i) {
		const std::string key = key_name(k, i);
		switch (k.kind) {
		case Kind::number: {
			const int32_t def = k.world_default ? k.world_default(civ3::the_map(c).world()) : k.value;
			read_number(c, key, def, reset);
			k.store_number(setup, i, civ3::direct<civ3::engine::text_read_number>(c));
			break;
		}
		case Kind::bits:
			// The default's text is the game's temporary string.
			put(c, civ3::temp_str(c).addr, bits_of(static_cast<uint32_t>(k.value)));
			read_text(c, key, civ3::temp_str(c).addr, reset);
			k.store_number(setup, i, civ3::direct<civ3::engine::text_read_bits>(c));
			break;
		case Kind::text:
			read_text(c, key, k.default_text.addr, reset);
			k.store_text(setup, Bytes(c, civ3::direct<civ3::engine::text_read_field>(c)).str());
			break;
		}
	}
}

void write_key(Cpu& c, NewGame setup, const Key& k) {
	for (uint32_t i = 0; i < k.count; ++i) {
		const std::string key = key_name(k, i);
		if (k.kind == Kind::text) write_text(c, key, text(c, k.load_text(setup).addr));
		else write_number(c, key, k.load_number(setup, i), k.kind == Kind::bits);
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
