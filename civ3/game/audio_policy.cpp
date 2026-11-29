// Music selection, interface sounds, and static sound lifetimes.
#include "platform/lifetime.h"
#include "civ3/guest/bytes.h"
#include "civ3/source_literals.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/window.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/files.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/audio.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/paths.h"
#include "civ3/game/prefs.h"
#include "civ3/game/install.h"
#include "civ3/guest/override.h"

#include <bit>
#include <cstring>
#include <string>

namespace {

using civ3::Bytes;
using civ3::SoundPlaylist;
using civ3::SoundProxy;
using civ3::gaddr;
using civ3::the_sound_wave_manager;

namespace source_literals {
CIV3_STRING(str_music_list, "text\\music.txt");
CIV3_STRING(str_read, "r");
CIV3_STRING(credits_music_filename, "sounds\\Credit Music mix.mp3");
CIV3_STRING(str_main_volume, "Main Volume");
CIV3_STRING(str_music_volume, "Music Volume");
CIV3_STRING(str_sfx_volume, "SFX Volume");
CIV3_STRING(str_menu_music_filename_text, "Sounds\\menu\\menu1.mp3");
} // namespace source_literals

CIV3_GLOBAL(last_playlist, map_music_previous, gaddr<SoundProxy>);
CIV3_GLOBAL(music_rolled_over, map_music_changed, uint8_t);
CIV3_GLOBAL(music_poll_count, map_music_poll_count, int32_t);
CIV3_GLOBAL(music_introductions, map_music_track_count, int32_t);
CIV3_GLOBAL_INIT(custom_music_tracks, map_music_custom_tracks, int32_t, -1);
CIV3_GLOBAL_INIT(custom_music_next, map_music_custom_previous, uint32_t, 0xffffffffu);
CIV3_GLOBAL_INIT(previous_music_track, map_music_previous_track, int32_t, -1);
CIV3_GLOBAL_INIT(music_era, map_music_era, uint32_t, 0xffffffffu);
CIV3_GLOBAL_INIT(music_culture_order, map_music_culture_order, int32_t[4][5], {
	{3, 2, 4, 0, 1},
	{3, 1, 4, 2, 0},
	{3, 2, 4, 0, 1},
	{3, 2, 0, 1, 4}
});
CIV3_GLOBAL_INIT(music_names, map_music_names, civ3::embed<civ3::MusicTrack>[4][5], {
	{{{"Ancient\\AncNA", 7}}, {{"Ancient\\AncEC", 9}}, {{"Ancient\\AncGR", 9}}, {{"Ancient\\AncME", 10}}, {{"Ancient\\AncOR", 5}}},
	{{{"Middle Ages\\MidNA", 0}}, {{"Middle Ages\\MidEC", 0}}, {{"Middle Ages\\MidGR", 0}}, {{"Middle Ages\\MidME", 0}}, {{"Middle Ages\\MidOR", 0}}},
	{{{"IndModern\\IndME", 0}}, {{"IndModern\\IndEC", 0}}, {{"IndModern\\IndGR", 0}}, {{"IndModern\\IndME", 0}}, {{"IndModern\\IndOR", 0}}},
	{{{"IndModern\\Techno Mix", 0}}, {{"Misc\\Nightengale", 0}}, {{"IndModern\\Stars", 0}}, {{"Misc\\Modern", 0}}, {{"IndModern\\Smash", 0}}}
});
CIV3_GLOBAL_INIT(fantasy_music_names, map_music_fantasy_names, civ3::embed<civ3::MusicTrack>[5], {
	{{"Fantasy\\Fantasy Mix", 0}},
	{{"Middle Ages\\MidEC", 0}},
	{{"Middle Ages\\MidGR", 0}},
	{{"Fantasy\\Fantasy 2 Mix", 0}},
	{{"Middle Ages\\MidOR", 0}}
});
CIV3_GLOBAL(music_scenario, map_music_scenario, char[0x104]);
CIV3_GLOBAL(menu_music, menu_music, SoundProxy);
CIV3_GLOBAL(credits_music, credits_music, SoundProxy);
CIV3_GLOBAL(diplomacy_music, diplomacy_music, SoundProxy);
CIV3_GLOBAL(title_music, title_music, SoundProxy);
CIV3_GLOBAL(unused_playlist_proxy, unused_playlist_proxy, civ3::SoundPlaylistProxy);
CIV3_GLOBAL(diplomacy_sounds, diplomacy_sounds, civ3::embed<SoundProxy>[3]);
CIV3_GLOBAL(ok_sound, ok_click_sound, SoundProxy);
CIV3_GLOBAL(hover_sound, button_hover_sound, SoundProxy);
CIV3_GLOBAL(play_click_hook, ok_click_hook, civ3::Code<uint32_t()>);
CIV3_GLOBAL(play_hover_hook, button_hover_hook, civ3::Code<uint32_t()>);
CIV3_GLOBAL(audio_choices_hook, popup_choices_hook, civ3::Code<uint32_t(civ3::AudioEvent)>);
CIV3_GLOBAL(after_key_hook, engine_after_key_hook, civ3::Code<uint32_t()>);
CIV3_GLOBAL(audio_choices_shown, popup_choices_shown, uint8_t[0x118]);
CIV3_GLOBAL_INIT(default_sound_events, sound_event_defaults, uint8_t[0x118], {
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff, 0x7f, 0x00, 0x00, 0x00, 0x32, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
});
CIV3_GLOBAL_INIT(interface_filenames, interface_sound_filenames, char[0x620],
	"Sounds\\Era Change.wav\0\0\0"
	"Sounds\\Enslave Ship.wav\0"
	"Sounds\\Enslave Unit.wav\0"
	"Sounds\\Boo.wav\0\0"
	"Sounds\\Sacrifice_Gulp.wav\0\0\0"
	"Sounds\\Sacrifice.wav\0\0\0\0"
	"Sounds\\Tick2.wav\0\0\0\0"
	"Sounds\\Ambience Sfx\\Woodlark.wav\0\0\0\0"
	"Sounds\\Ambience Sfx\\wolf1.wav\0\0\0"
	"Sounds\\Ambience Sfx\\Skylark.wav\0"
	"Sounds\\Ambience Sfx\\Oriole.wav\0\0"
	"Sounds\\Ambience Sfx\\Meadowlark.wav\0\0"
	"Sounds\\Ambience Sfx\\Hawk.wav\0\0\0\0"
	"Sounds\\Ambience Sfx\\Eagle.wav\0\0\0"
	"Sounds\\military.wav\0"
	"Sounds\\Ambience Sfx\\Cricket.wav\0"
	"Sounds\\QualeWarriorDeath.wav\0\0\0\0"
	"Sounds\\QualeWarriorVictory.wav\0\0"
	"Sounds\\QualeWarriorSmash.wav\0\0\0\0"
	"Sounds\\QualeWarriorScratch.wav\0\0"
	"Sounds\\QualeLight2.wav\0\0"
	"Sounds\\QualeLight.wav\0\0\0"
	"Sounds\\Wonder.wav\0\0\0"
	"Sounds\\Cool.wav\0"
	"Sounds\\Barbarian Raid.wav\0\0\0"
	"Sounds\\Buzzer.wav\0\0\0"
	"Sounds\\SpaceSelect.wav\0\0"
	"Sounds\\SpaceLaunch.wav\0\0"
	"Sounds\\SpaceFadeOut.wav\0"
	"Sounds\\SpaceFadeIn.wav\0\0"
	"Sounds\\SliderUp.wav\0"
	"Sounds\\SliderDown.wav\0\0\0"
	"Sounds\\SelectText.wav\0\0\0"
	"Sounds\\SelectImprovement.wav\0\0\0\0"
	"Sounds\\SelectCulture.wav\0\0\0\0"
	"Sounds\\Select2.wav\0\0"
	"Sounds\\Select.wav\0\0\0"
	"Sounds\\Ring2.wav\0\0\0\0"
	"Sounds\\PopupInfo.wav\0\0\0\0"
	"Sounds\\PopupConsole.wav\0"
	"Sounds\\PopupAdvisor.wav\0"
	"Sounds\\PaperTurn.wav\0\0\0\0"
	"Sounds\\Mouseover1.wav\0\0\0"
	"Sounds\\MorphText.wav\0\0\0\0"
	"Sounds\\MorphBuilding.wav\0\0\0\0"
	"Sounds\\City Fortress.wav\0\0\0\0"
	"Sounds\\LoveTheKing.wav\0\0"
	"Sounds\\Grid.wav\0"
	"Sounds\\EnterTurn.wav\0\0\0\0"
	"Sounds\\Check.wav\0\0\0\0"
	"Sounds\\Button1.wav\0\0"
	"Sounds\\Arrows.wav\0\0\0"
	"Sounds\\resources.wav\0\0\0\0"
	"Sounds\\Window Up.wav\0\0\0\0"
	"Sounds\\Window Dwn.wav\0\0\0"
	"Sounds\\City View.wav\0\0\0\0"
	"Sounds\\BagOMoney.wav\0\0\0\0"
	"Sounds\\WhatToBuild.wav\0\0"
	"Sounds\\Green Button.wav\0"
	"Sounds\\Hut.wav\0\0"
	"Sounds\\MiniMap.wav\0\0"
	"Sounds\\ButtonCancelX .wav\0\0\0"
	"Sounds\\Button OK.wav\0\0\0");
CIV3_GLOBAL_INIT(menu_music_name, menu_music_filename, gaddr<int8_t>, source_literals::str_menu_music_filename_text.ptr().as<int8_t>());
CIV3_GLOBAL(unit_sounds, unit_sounds, civ3::embed<SoundProxy>[5]);
CIV3_GLOBAL(current_unit_sound, current_unit_sound, uint32_t);
CIV3_GLOBAL(ok_click_pitch, ok_click_pitch, int32_t);
CIV3_GLOBAL(window_hook_defaults, window_hook_defaults, civ3::WindowHookDefaults);

gaddr<char> resolve_sound(gaddr<const char> name, bool fatal) {
	return civ3::paths::scenario_resolve(civ3::the_scenario(), name, fatal);
}

void stop_map_music() {
	if (const SoundProxy music = *civ3::map_music(); music) {
		civ3::engine::sound_mixer_remove(the_sound_wave_manager(), music);
		civ3::engine::sound_playlist_clear(music.as<SoundPlaylist>());
		civ3::engine::sound_object_delete(music);
	}
	civ3::map_music().set(0);
}

} // namespace

uint32_t civ3::game::map_music_custom(bool cd, gaddr<const char> prefix) {
	civ3::storage_t<char[0x104]> line_storage{};
	civ3::storage_t<char[0x104]> path_storage{};

	const auto line = civ3::local_view<char[0x104]>(line_storage);
	const auto path = civ3::local_view<char[0x104]>(path_storage);
	line.bytes()[0] = 0;
	path.bytes()[0] = 0;
	const gaddr<const char> file = resolve_sound(::source_literals::str_music_list.ptr(), false).as<const char>();
	if (crt::_access(file, 4) == -1) return 0;
	const gaddr<CrtFile> stream = crt::fopen(file, ::source_literals::str_read.ptr());
	if (stream) {
		while (!crt::at_eof(stream)) {
			if (!crt::fgets(line.ptr().as<char>(), line.count, stream)) continue;
			engine::string_strip_newline(line.ptr());
			engine::string_trim(line.ptr());
			if (!line.bytes()[0]) continue;
			custom_music_tracks() += 1;
			const std::string track_name = std::string(prefix ? Bytes(prefix).str() : std::string_view()) +
				"sounds\\build\\" + std::string(civ3::bytes_of(line).str());
			civ3::bytes_of(path).strcpy(track_name.c_str());
			const gaddr<char> track = cd ? path.ptr().as<char>() : resolve_sound(path.ptr(), true);
			engine::sound_playlist_add(SoundPlaylist(civ3::map_music().get().as<SoundPlaylist>()), track);
		}
	}
	// The original leaves this stream open, including its successful path.
	return 1;
}
uint32_t civ3::game::initialize_map_music(uint32_t player, uint32_t era, uint8_t introduction) {
	civ3::storage_t<char[0x104]> path_storage{};
	music_rolled_over() = 0;
	custom_music_tracks() = 0;
	custom_music_next() = 0;
	music_poll_count() = 0;
	install::min_install();
	uint32_t result = 0;
	if (const SoundProxy old = *civ3::map_music(); old) {
		engine::sound_mixer_remove(the_sound_wave_manager(), old);
		last_playlist() = old;
		result = old.start_fade();
		previous_music_track() = -1;
		civ3::map_music().set(0);
	}
	if (!(the_game().preferences() & 8)) return result;
	result = engine::sound_object_create(civ3::map_music().ptr(), nullptr, 8);
	if (result) return result;
	if (music_era() == 0xffffffffu) music_scenario().bytes()[0] = 0;
	music_era() = era;
	const Scenario scenario = the_scenario();
	const bool custom = scenario.game_setup().unknown_1a72() &&
		civ3::bytes_of(music_scenario()).str() != civ3::bytes_of(scenario.version().title()).str() &&
		static_cast<uint8_t>(map_music_custom(false, gaddr<const char>(nullptr)));
	if (custom) music_introductions() = 0;
	else {
		const int32_t race = civ3::player(player).race();
		const int32_t culture = scenario.civilizations()[static_cast<uint32_t>(race)].culture_group();
		const bool fantasy = scenario.game_setup().fantasy_mode() == 1;
		const auto track_at = [&](uint32_t i) { return fantasy ? fantasy_music_names()[i] : music_names()[era][i]; };
		const MusicTrack own = track_at(static_cast<uint32_t>(culture));
		const int32_t introductions = introduction && !fantasy ? own.introduction_count().get() : 0;
		music_introductions() = introductions;
		const Bytes path = civ3::bytes_of(civ3::local_view<char[0x104]>(path_storage));
		const std::string own_name = "sounds\\build\\" + std::string(civ3::bytes_of(own.name()).str());
		const auto add_track = [&](const std::string& name) {
			path.strcpy(name.c_str());
			const gaddr<char> file = resolve_sound(path.ptr<const char>(), true);
			engine::sound_playlist_add(SoundPlaylist(civ3::map_music().get().as<SoundPlaylist>()), file);
		};
		uint32_t order = 0;
		for (int32_t i = 0; i < introductions; ++i)
			add_track(own_name + static_cast<char>('a' + i) + ".wav");
		while (order < 5 && music_culture_order()[era][order] != culture) ++order;
		for (uint32_t i = 0; i < 5; ++i) {
			const MusicTrack track = track_at(static_cast<uint32_t>(music_culture_order()[era][order].get()));
			add_track("sounds\\build\\" + std::string(civ3::bytes_of(track.name()).str()) + "Full.mp3");
			order = (order + 1) % 5;
		}
	}
	if (const SoundProxy music = *civ3::map_music(); music) {
		music.as<SoundPlaylist>().queue_track(0);
		result = engine::sound_mixer_add(the_sound_wave_manager(), 0, music);
	}
	previous_music_track() = -1;
	return result;
}
namespace {

CIV3_GLOBAL(interface_sounds, interface_sounds, civ3::embed<civ3::SoundProxy>[63]);

} // namespace

uint32_t civ3::game::play_sound_effect(uint32_t effect) {
	return civ3::engine::sound_play(interface_sounds()[effect]);
}
uint32_t civ3::game::main_menu_music() {
	const int32_t main = civ3::prefs::read_int(::source_literals::str_main_volume.ptr(), 127, 0);
	const double fraction = static_cast<double>(main) * (1.0 / 127.0);
	const int32_t music = civ3::prefs::read_int(::source_literals::str_music_volume.ptr(), 127, 0);
	const uint32_t music_volume = static_cast<uint32_t>(civ3::ftol(static_cast<double>(music) * fraction));
	civ3::engine::sound_mixer_set_volume(the_sound_wave_manager(), 0, music_volume);
	const int32_t effects = civ3::prefs::read_int(::source_literals::str_sfx_volume.ptr(), 127, 0);
	const uint32_t sound_volume = static_cast<uint32_t>(civ3::ftol(static_cast<double>(effects) * fraction));
	return civ3::engine::sound_mixer_set_volume(the_sound_wave_manager(), 1, sound_volume);
}
uint32_t civ3::game::map_music_stop() { stop_map_music(); return 0; }
uint32_t civ3::game::game_cleanup() {
	civ3::engine::sound_proxy_stop(menu_music());
	stop_map_music();
	civ3::engine::sound_wave_unload(diplomacy_music());
	return civ3::engine::sound_proxy_stop(credits_music());
}
// 0x00535d80: starts map music, or queues its next track. Game events such
// as a discovery call it, and so does map_music_poll.
uint32_t civ3::game::map_music_next_track() {
	const SoundProxy music = *civ3::map_music();
	if (!music) return 0;
	const SoundProxy previous = *last_playlist();
	if (previous && !previous.is_playing()) {
		civ3::engine::sound_mixer_remove(the_sound_wave_manager(), previous);
		civ3::engine::sound_playlist_clear(previous.as<SoundPlaylist>());
		civ3::engine::sound_object_delete(previous);
		last_playlist().set(0);
	}
	int32_t track = static_cast<int32_t>(previous_music_track().get());
	if (track == -1 && !music_rolled_over()) {
		previous_music_track() = 0;
		return music.play();
	}
	const int32_t custom = static_cast<int32_t>(custom_music_tracks().get());
	const int32_t intro = static_cast<int32_t>(music_introductions().get());
	if (custom < 1) {
		const int32_t next = track + 1 == intro + 5 ? intro : track + 1;
		if (music.as<SoundPlaylist>().queue_track(static_cast<uint32_t>(next))) return 0;
	} else {
		const uint32_t next = custom_music_next().get();
		if (music.as<SoundPlaylist>().queue_track(next)) return 0;
		custom_music_next() = next + 1 == static_cast<uint32_t>(custom) ? 0 : next + 1;
	}
	if (custom < 1) {
		if (track + 1 < intro + 5) previous_music_track() = static_cast<uint32_t>(track + 1);
		else {
			track = intro - 1;
			previous_music_track() = static_cast<uint32_t>(track);
			music_rolled_over() = track == -1;
		}
	}
	return 0;
}
// 0x00535ea0: called by the turn loop and the main screen. It moves map
// music on once the introductions have played, or on every tenth call
// with a custom track list.
uint32_t civ3::game::map_music_poll() {
	const SoundProxy music = *civ3::map_music();
	if (!music || music.as<SoundPlaylist>().is_busy()) return 0;
	if (static_cast<int32_t>(custom_music_tracks().get()) < 1) {
		const int32_t count = static_cast<int32_t>(music_introductions().get());
		if (count <= static_cast<int32_t>(previous_music_track().get()) && count > 0)
			return civ3::game::map_music_next_track();
	} else {
		const uint32_t polls = music_poll_count().get() + 1;
		music_poll_count() = polls;
		if (static_cast<int32_t>(polls) > 9) {
			music_poll_count() = 0;
			return civ3::game::map_music_next_track();
		}
	}
	return 0;
}
uint32_t civ3::game::interface_sound_load(gaddr<uint16_t>) {
	for (uint32_t i = 0; i < 63; ++i) {
		const SoundProxy sound = interface_sounds()[i];
		civ3::engine::sound_mixer_remove(the_sound_wave_manager(), sound);
		civ3::engine::sound_wave_unload(sound);
	}
	const uint32_t volume = civ3::sound_volume_setting().get();
	struct File { uint32_t sound; uint32_t filename; };
	// The last voices were added between the original effect indices.
	static constexpr File files[] = {
		{0,0x608},{1,0x5ec},{2,0x5d8},{3,0x5c8},{4,0x5b0},{5,0x598},{6,0x580},{7,0x568},
		{8,0x550},{9,0x538},{10,0x520},{11,0x50c},{12,0x4f8},{13,0x4e4},{14,0x4cc},{15,0x4bc},
		{16,0x4a4},{17,0x488},{18,0x46c},{19,0x454},{20,0x43c},{21,0x424},{22,0x40c},{23,0x3f4},
		{24,0x3dc},{25,0x3c8},{26,0x3b4},{27,0x3a0},{28,0x384},{29,0x364},{30,0x34c},{31,0x334},
		{32,0x320},{33,0x308},{34,0x2f0},{35,0x2d8},{36,0x2c0},{37,0x2ac},{38,0x290},{39,0x280},
		{40,0x26c},{41,0x254},{42,0x23c},{43,0x21c},{44,0x1fc},{45,0x1dc},{46,0x1bc},{55,0x19c},
		{47,0x188},{61,0x168},{57,0x148},{58,0x124},{59,0x104},{60,0xe4},{56,0xc4},{62,0xa0},
		{48,0x8c},{49,0x74},{51,0x58},{50,0x48},{52,0x30},{53,0x18},{54,0}
	};
	for (const File file : files) {
		const SoundProxy sound = interface_sounds()[file.sound];
		const gaddr<char> path = resolve_sound((civ3::bytes_of(interface_filenames()) + file.filename).ptr<const char>(), true);
		civ3::engine::sound_wave_open(sound, path, 0);
		civ3::engine::sound_stream_set_volume(sound, volume);
		// The original cross-registers the two added voices. Keep the
		// channel membership order even though their loading order differs.
		const uint32_t registered = file.sound == 55 ? 47 : file.sound == 47 ? 55 : file.sound;
		civ3::engine::sound_mixer_add(the_sound_wave_manager(), 1, interface_sounds()[registered]);
	}
	return 0;
}
namespace {
uint32_t play_unit_sound(uint32_t index) {
	if (!(civ3::the_game().preferences().get() & 4)) return 0;
	if (civ3::engine::sound_is_playing(unit_sounds()[current_unit_sound()])) return 0;
	current_unit_sound() = index;
	const SoundProxy sound = unit_sounds()[index];
	civ3::engine::sound_wave_deferred_load(sound);
	civ3::engine::sound_set_frequency(sound, 0);
	return civ3::engine::sound_play(sound);
}
}
void civ3::game::play_city_sound(uint32_t index) { play_unit_sound(index); }
uint32_t civ3::game::unit_sound_event(const civ3::AudioEvent event) {
	if (!event) return 0;
	const civ3::AudioEvent item = event;
	const int32_t index = item.sound();
	if (index < 0 || index >= 5 || !item.enabled()) return 0;
	return play_unit_sound(static_cast<uint32_t>(index));
}
uint32_t civ3::game::ok_click_sound_play() {
	int32_t pitch = ok_click_pitch();
	civ3::engine::sound_set_pitch(ok_sound(), static_cast<uint32_t>(pitch));
	const uint32_t result = civ3::engine::sound_play(ok_sound());
	pitch += pitch >= 0 ? -300 : 200;
	if (pitch <= -1200 || pitch >= 1200) pitch = 0;
	ok_click_pitch() = pitch;
	return result;
}
uint32_t civ3::game::button_hover_sound_play() { return civ3::engine::sound_play(hover_sound()); }
uint32_t civ3::game::sound_set_up(gaddr<uint16_t> system) {
	audio_choices_hook() = code_of<&unit_sound_event>();
	civ3::bytes_of(audio_choices_shown()).copy_forward(civ3::bytes_of(default_sound_events()), audio_choices_shown().count);
	after_key_hook() = code_of<&engine::debug_trace>();
	play_click_hook() = code_of<&ok_click_sound_play>();
	play_hover_hook() = code_of<&button_hover_sound_play>();
	civ3::game::main_menu_music();
	civ3::game::interface_sound_load(system);
	const gaddr<char> menu = resolve_sound(menu_music_name().get().as<const char>(), true);
	civ3::engine::sound_wave_open(menu_music(), menu, 0x506);
	civ3::engine::sound_mixer_add(the_sound_wave_manager(), 0, menu_music());
	const gaddr<char> credits = resolve_sound(::source_literals::credits_music_filename.ptr(), true);
	civ3::engine::sound_wave_open(credits_music(), credits, 0x506);
	civ3::engine::sound_mixer_add(the_sound_wave_manager(), 0, credits_music());
	const uint32_t preferences = civ3::the_game().preferences();
	if (!(preferences & 4)) civ3::engine::sound_mixer_disable(the_sound_wave_manager(), 1);
	if (!(preferences & 8)) the_sound_wave_manager().channel(0).enabled() = 0;
	const WindowHookDefaults hooks = window_hook_defaults();
	hooks.hook8() = 0;
	hooks.closed_hook() = nullptr;
	hooks.opened_hook() = nullptr;
	hooks.hook4() = 0;
	for (uint32_t i = 0; i < 34; ++i)
		if (i != 14) hooks.event_hooks()[i] = 0;
	return 0;
}

uint32_t civ3::game::unused_playlist_initialize() {
	civ3::engine::sound_playlist_proxy_construct(unused_playlist_proxy());
	return platform::lifetime::on_exit(&unused_playlist_destroy);
}
uint32_t civ3::game::unused_playlist_destroy() {
	return civ3::engine::sound_playlist_proxy_destroy(unused_playlist_proxy());
}
uint32_t civ3::game::menu_sound_initialize() {
	civ3::engine::sound_wave_construct(menu_music());
	return platform::lifetime::on_exit(&menu_sound_destroy);
}
uint32_t civ3::game::menu_sound_destroy() {
	return civ3::engine::sound_wave_destroy(menu_music());
}
uint32_t civ3::game::credits_sound_initialize() {
	civ3::engine::sound_wave_construct(credits_music());
	return platform::lifetime::on_exit(&credits_sound_destroy);
}
uint32_t civ3::game::credits_sound_destroy() {
	return civ3::engine::sound_wave_destroy(credits_music());
}
uint32_t civ3::game::unit_sounds_initialize() {
	civ3::crt::eh_vector_constructor_iterator(civ3::gaddr<void>{unit_sounds().ptr()}, sizeof(civ3::SoundProxyLayout), 5, civ3::code_of<&civ3::engine::sound_wave_construct>(), civ3::code_of<&civ3::engine::sound_wave_destroy>());
	return platform::lifetime::on_exit(&unit_sounds_destroy);
}
uint32_t civ3::game::unit_sounds_destroy() {
	civ3::crt::eh_vector_destructor_iterator(civ3::gaddr<void>{unit_sounds().ptr()}, sizeof(civ3::SoundProxyLayout), 5, civ3::code_of<&civ3::engine::sound_wave_destroy>());
	return 0;
}
uint32_t civ3::game::interface_sounds_initialize() {
	civ3::crt::eh_vector_constructor_iterator(civ3::gaddr<void>{interface_sounds().ptr()}, sizeof(civ3::SoundProxyLayout), 63, civ3::code_of<&civ3::engine::sound_wave_construct>(), civ3::code_of<&civ3::engine::sound_wave_destroy>());
	return platform::lifetime::on_exit(&interface_sounds_destroy);
}
uint32_t civ3::game::interface_sounds_destroy() {
	civ3::crt::eh_vector_destructor_iterator(civ3::gaddr<void>{interface_sounds().ptr()}, sizeof(civ3::SoundProxyLayout), 63, civ3::code_of<&civ3::engine::sound_wave_destroy>());
	return 0;
}
uint32_t civ3::game::diplomacy_sounds_initialize() {
	civ3::crt::eh_vector_constructor_iterator(civ3::gaddr<void>{diplomacy_sounds().ptr()}, sizeof(civ3::SoundProxyLayout), 3, civ3::code_of<&civ3::engine::sound_wave_construct>(), civ3::code_of<&civ3::engine::sound_wave_destroy>());
	return platform::lifetime::on_exit(&diplomacy_sounds_destroy);
}
uint32_t civ3::game::diplomacy_sounds_destroy() {
	civ3::crt::eh_vector_destructor_iterator(civ3::gaddr<void>{diplomacy_sounds().ptr()}, sizeof(civ3::SoundProxyLayout), 3, civ3::code_of<&civ3::engine::sound_wave_destroy>());
	return 0;
}
uint32_t civ3::game::button_hover_sound_initialize() {
	civ3::engine::sound_wave_construct(hover_sound());
	return platform::lifetime::on_exit(&button_hover_sound_destroy);
}
uint32_t civ3::game::button_hover_sound_destroy() {
	return civ3::engine::sound_wave_destroy(hover_sound());
}
uint32_t civ3::game::ok_click_sound_initialize() {
	civ3::engine::sound_wave_construct(ok_sound());
	return platform::lifetime::on_exit(&ok_click_sound_destroy);
}
uint32_t civ3::game::ok_click_sound_destroy() {
	return civ3::engine::sound_wave_destroy(ok_sound());
}
uint32_t civ3::game::diplomacy_sound_initialize() {
	civ3::engine::sound_wave_construct(diplomacy_music());
	return platform::lifetime::on_exit(&diplomacy_sound_destroy);
}
uint32_t civ3::game::diplomacy_sound_destroy() {
	return civ3::engine::sound_wave_destroy(diplomacy_music());
}
uint32_t civ3::game::title_sound_initialize() {
	civ3::engine::sound_wave_construct(title_music());
	return platform::lifetime::on_exit(&title_sound_destroy);
}
uint32_t civ3::game::title_sound_destroy() {
	return civ3::engine::sound_wave_destroy(title_music());
}
