// Music selection, interface sounds, preferences screen, and static sound lifetimes.
#include "platform/lifetime.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/window.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/net/layer_globals.h"
#include "civ3/game/tutorial.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/text.h"
#include "civ3/ui/popup.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/files.h"
#include "civ3/engine/sprites.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/game/audio.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/name_list.h"
#include "civ3/net/poll.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/paths.h"
#include "civ3/game/prefs.h"
#include "civ3/game/install.h"
#include "civ3/net/senders.h"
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
CIV3_STRING(str_preferences_background, "art\\interface\\x_pref background.pcx");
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
CIV3_GLOBAL(main_volume_setting, main_volume, int32_t);
CIV3_GLOBAL(music_volume_setting, music_volume, int32_t);
CIV3_GLOBAL(sound_volume_setting, sound_volume, int32_t);
CIV3_GLOBAL(scroll_speed_setting, scroll_speed, int32_t);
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
CIV3_LITERAL(preference_flags, uint32_t[33], {
	0x2u, 0x100000u, 0x1u, 0x80000u, 0xfffffffeu, 0x4000000u, 0x40000u, 0x1000u,
	0x2000000u, 0x10000u, 0x200000u, 0x400000u, 0x8000000u, 0x10000000u, 0x20000000u, 0x40000000u,
	0x100u, 0x200u, 0x800000u, 0x1000000u, 0x2000u, 0x800u, 0x400u, 0x10u,
	0x20u, 0x40u, 0x80u, 0x4000u, 0x8000u, 0x20000u, 0xcu, 0x8u, 0x4u
});
CIV3_LITERAL(preference_box_x, int32_t[33], {
	103, 103, 103, 103, 103, 103, 400, 400, 400, 400, 400, 400, 658, 658, 658, 658,
	103, 103, 103, 103, 103, 103, 400, 400, 400, 400, 400, 658, 658, 658, 103, 103, 103
});
CIV3_LITERAL(preference_box_y, int32_t[33], {
	143, 165, 187, 209, 231, 253, 143, 165, 187, 209, 231, 253, 143, 165, 187, 253,
	346, 368, 390, 412, 434, 456, 346, 368, 390, 412, 434, 346, 368, 390, 555, 585, 615
});
CIV3_GLOBAL(preferences_mp_running, mp_running, uint8_t);
CIV3_GLOBAL(slider_track_art, slider_track_sprite, civ3::Sprite);
CIV3_GLOBAL(check_box_art, check_box_sprites, civ3::embed<civ3::Sprite>[3]);
CIV3_GLOBAL(ok_button_art, ok_button_sprites, civ3::embed<civ3::Sprite>[3]);
CIV3_GLOBAL(cancel_button_art, close_button_sprites, civ3::embed<civ3::Sprite>[3]);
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
	const uint32_t volume = sound_volume_setting().get();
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
namespace {
void set_check(const civ3::CheckBox& box, uint32_t checked) {
	civ3::ui::check_box_set_checked(box, checked);
}
void refresh_check(const civ3::CheckBox& box) {
	box.window().window().refresh();
}
uint32_t preference_volume(int32_t setting, const civ3::AudioPreferences& prefs) {
	const double value = static_cast<double>(setting) * prefs.main_fraction();
	return static_cast<uint32_t>(civ3::ftol(value));
}
}
uint32_t civ3::game::preferences_effects(AudioPreferences prefs, uint32_t enabled, bool update_all) {
	if (update_all) civ3::engine::window_set_cursor(prefs.window(), 0x7f02);
	const civ3::Game game = civ3::the_game();
	if (enabled) {
		game.preferences() |= 4;
		if (civ3::engine::sound_mixer_disabled(the_sound_wave_manager(), 1) & 0xff)
			civ3::engine::sound_mixer_enable(the_sound_wave_manager(), 1);
		civ3::engine::sound_mixer_unpause(the_sound_wave_manager(), 1);
		civ3::engine::sound_mixer_set_volume(the_sound_wave_manager(), 1, preference_volume(sound_volume_setting().get(), prefs));
	} else {
		game.preferences() &= ~4u;
		civ3::engine::sound_mixer_pause(the_sound_wave_manager(), 1);
	}
	set_check(prefs.effects_box(), enabled);
	prefs.effects() = enabled != 0;
	refresh_check(prefs.effects_box());
	if (update_all) {
		set_check(prefs.all_box(), enabled && prefs.music_box().any_checked());
		prefs.all() = enabled && prefs.music_box().any_checked();
		refresh_check(prefs.all_box());
		civ3::engine::window_set_cursor(prefs.window(), 0x7f00);
	}
	return 0;
}
uint32_t civ3::game::preferences_music(AudioPreferences prefs, uint32_t enabled, bool update_all) {
	if (update_all) civ3::engine::window_set_cursor(prefs.window(), 0x7f02);
	const civ3::Game game = civ3::the_game();
	if (enabled) {
		game.preferences() |= 8;
		civ3::engine::sound_mixer_enable(the_sound_wave_manager(), 0);
		civ3::engine::sound_mixer_set_volume(the_sound_wave_manager(), 0, preference_volume(music_volume_setting().get(), prefs));
		if (civ3::main_menu_shown()) civ3::engine::sound_play(menu_music());
		else {
			if (!civ3::map_music()) {
				const uint32_t player = static_cast<uint32_t>(civ3::the_main_screen().screen_player().get());
				initialize_map_music(player, static_cast<uint32_t>(civ3::player(player).era().get()), 1);
			}
			const SoundProxy music = *civ3::map_music();
			if (music) music.play();
		}
	} else {
		game.preferences() &= ~8u;
		civ3::engine::sound_mixer_disable(the_sound_wave_manager(), 0);
	}
	set_check(prefs.music_box(), enabled);
	prefs.music() = enabled != 0;
	refresh_check(prefs.music_box());
	if (update_all) {
		set_check(prefs.all_box(), enabled && prefs.effects_box().any_checked());
		prefs.all() = enabled && prefs.effects_box().any_checked();
		refresh_check(prefs.all_box());
		civ3::engine::window_set_cursor(prefs.window(), 0x7f00);
	}
	return 0;
}

uint32_t civ3::game::preferences_poll(const civ3::AudioPreferences prefs) {
	civ3::net::poll();
	if (!civ3::engine::window_shown(prefs.window())) return 1;
	const bool all = prefs.all_box().any_checked();
	if (all != static_cast<bool>(prefs.all())) {
		civ3::engine::window_set_cursor(prefs.window(), 0x7f02);
		if (prefs.music_box().any_checked() != all)
			preferences_music(prefs, all, false);
		if (prefs.effects_box().any_checked() != all)
			preferences_effects(prefs, all, false);
		prefs.all() = prefs.all_box().any_checked();
		civ3::engine::window_set_cursor(prefs.window(), 0x7f00);
		return 1;
	}
	const bool effects = prefs.effects_box().any_checked();
	if (effects != static_cast<bool>(prefs.effects()))
		preferences_effects(prefs, effects, true);
	const bool music = prefs.music_box().any_checked();
	if (music != static_cast<bool>(prefs.music()))
		preferences_music(prefs, music, true);
	return 1;
}
uint32_t civ3::game::preferences_close(const civ3::AudioPreferences prefs) {
	const bool shown = civ3::engine::window_shown(prefs.window()) != 0;
	civ3::ui::window_close(prefs.window());
	if (!shown) return 0;
	play_sound_effect(!prefs.accepted());
	if (prefs.accepted()) {
		const civ3::Game game = civ3::the_game();
		for (uint32_t i = 0; i < 33; ++i) {
			const uint32_t flag = preference_flags.get()[i];
			if (static_cast<int32_t>(flag) > 0 && !(flag & (flag - 1))) {
				const bool checked = prefs.box(i).any_checked();
				if (checked) game.preferences() |= flag;
				else game.preferences() &= ~flag;
				if (civ3::net::is_multiplayer() && flag == Game::repeat_unit_production &&
				    preferences_mp_running())
					civ3::net::send_preferences(civ3::the_mp_object(), static_cast<uint32_t>(civ3::the_main_screen().screen_player().get()), checked);
			} else if (flag == 0xfffffffeu)
				tutorial::set_on(the_tutorial(), prefs.box(i).any_checked());
		}
		scroll_speed_setting() = static_cast<uint32_t>(prefs.animation_speed().get());
		const int32_t main = civ3::ftol(prefs.main_volume());
		prefs.saved_main_volume() = main;
		prefs.saved_effects_volume() = civ3::ftol(prefs.sound_volume());
		prefs.saved_music_volume() = civ3::ftol(prefs.music_volume());
		main_volume_setting() = static_cast<uint32_t>(main);
		music_volume_setting() = static_cast<uint32_t>(civ3::ftol(prefs.music_volume()));
		sound_volume_setting() = static_cast<uint32_t>(civ3::ftol(prefs.sound_volume()));
		civ3::prefs::write_setup();
	} else {
		prefs.animation_speed() = static_cast<int32_t>(scroll_speed_setting().get());
		const double main = static_cast<double>(static_cast<int32_t>(main_volume_setting().get()));
		prefs.main_volume() = main;
		civ3::ui::scroll_bar_set_position(prefs.main_slider(), civ3::ftol(main));
		const int32_t effects = prefs.saved_effects_volume();
		prefs.sound_volume() = static_cast<double>(effects);
		civ3::ui::scroll_bar_set_position(prefs.effects_slider(), effects);
		const double effect_volume = static_cast<double>(effects) * prefs.main_fraction();
		civ3::engine::sound_mixer_set_volume(the_sound_wave_manager(), 1, static_cast<uint32_t>(civ3::ftol(effect_volume)));
		prefs.music_volume() = static_cast<double>(static_cast<int32_t>(music_volume_setting().get()));
		const int32_t music = prefs.saved_music_volume();
		civ3::ui::scroll_bar_set_position(prefs.music_slider(), music);
		const double music_volume = static_cast<double>(music) * prefs.main_fraction();
		civ3::engine::sound_mixer_set_volume(the_sound_wave_manager(), 0, static_cast<uint32_t>(civ3::ftol(music_volume)));
		const bool old_effects = prefs.old_effects();
		if (old_effects != prefs.effects_box().any_checked()) {
			if (old_effects) engine::sound_mixer_enable(the_sound_wave_manager(), 1);
			else engine::sound_mixer_disable(the_sound_wave_manager(), 1);
			preferences_effects(prefs, old_effects, true);
		}
		const bool old_music = prefs.old_music();
		if (old_music != prefs.music_box().any_checked())
			preferences_music(prefs, old_music, true);
	}
	civ3::engine::sprite_release(prefs.background());
	for (uint32_t i = 0; i < 33; ++i) civ3::ui::check_box_reset(prefs.box(i));
	prefs.ok_button().control().form().window().reset();
	prefs.cancel_button().control().form().window().reset();
	civ3::ui::scroll_bar_reset(prefs.main_slider());
	civ3::ui::scroll_bar_reset(prefs.effects_slider());
	civ3::ui::scroll_bar_reset(prefs.music_slider());
	return civ3::engine::form_reset(prefs.form());
}
namespace {
gaddr<const char> preference_label(uint32_t offset) {
	return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[offset / sizeof(uint32_t)].get()).as<const char>();
}
void preference_button(civ3::Button button, const civ3::Array<civ3::Sprite, 3>& sprites, int32_t id, int32_t x, int32_t y, civ3::Window parent, uint32_t label) {
	const civ3::Sprite image = sprites[0];
	civ3::ui::button_create(button, nullptr, id, x, y, image.width().get(), image.height().get(), parent.ptr(), 0);
	for (uint32_t i = 0; i < 3; ++i) button.images()[i] = sprites[i];
	civ3::ui::button_set_tooltip(button, preference_label(label));
	button.unknown_630() = 0;
	button.control().form().window().close();
}
void preference_slider(civ3::ScrollBar slider, civ3::AudioPreferences prefs, int32_t x, int32_t y, uint32_t id) {
	civ3::ui::scroll_bar_create(slider, x, y, 0x196, 0x14, prefs.ptr().as<civ3::Window>(), static_cast<int32_t>(id), 0);
	slider.colors()[1] = slider_track_art();
	civ3::ui::scroll_bar_set_range(slider, 0, 127);
}
}
// The preferences screen made from the game's flags and volumes and run
// until it closes (slot 0x110).
void civ3::game::preferences_run(const civ3::AudioPreferences prefs) {

	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::engine::surface_construct(surface);
	civ3::engine::surface_init(surface, civ3::the_scenario().screen_width().get(), civ3::the_scenario().screen_height().get(), 0, 1, 0, 0);
	const gaddr<char> file = resolve_sound(::source_literals::str_preferences_background.ptr(), true);
	civ3::engine::pcx_read(surface, file, Palette::none(), 0, 0x100, 1);
	const engine::WindowSurface canvas = (*surface.jgl_surface()).as<engine::WindowSurface>();
	const uint32_t height = canvas ? canvas.height() : 0;
	const engine::WindowSurface current_canvas = (*surface.jgl_surface()).as<engine::WindowSurface>();
	const uint32_t width = current_canvas ? current_canvas.width() : 0;
	civ3::engine::sprite_copy_surface(prefs.background(), surface, 0, 0, static_cast<int32_t>(width), static_cast<int32_t>(height), 1, 1);
	civ3::engine::surface_release(surface);
	const uint32_t flags = civ3::the_game().preferences();
	prefs.all() = (flags & 12) == 12;
	prefs.effects() = prefs.old_effects() = (flags & 4) != 0;
	prefs.music() = prefs.old_music() = (flags & 8) != 0;
	prefs.accepted() = 0;
	const int32_t x = (static_cast<int32_t>(civ3::the_scenario().screen_width().get()) - prefs.background().width().get()) / 2;
	const int32_t y = (static_cast<int32_t>(civ3::the_scenario().screen_height().get()) - prefs.background().height().get()) / 2;
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	rect.left() = rect.top() = 0;
	rect.right() = static_cast<int32_t>(civ3::the_scenario().screen_width().get());
	rect.bottom() = static_cast<int32_t>(civ3::the_scenario().screen_height().get());
	if (!engine::window_set_rect(prefs.form(), rect, nullptr, 0, Window(0), Window(0), engine::WindowFrameMetrics(0))) {
		engine::form_clear(prefs.form(), 0x80000000u);
		const Sprite checkbox_image = check_box_art()[0];
		for (uint32_t i = 0; i < 33; ++i) {
			const civ3::CheckBox box = prefs.box(i);
			const int32_t bx = x + preference_box_x.get()[i];
			const int32_t by = y + preference_box_y.get()[i];
			civ3::ui::check_box_reset(box);
			civ3::ui::list_part_set_bounds(box.base(), bx - 2, by - 3, checkbox_image.width().get(), checkbox_image.height().get(), 0);
			const uint32_t bit = preference_flags.get()[i];
			civ3::ui::check_box_set_text(box, ::civ3::source_literals::str_none.ptr(), static_cast<int32_t>(bit), 1);
			box.base().attach_to(prefs.window(), bx - 1, by - 3, 0x1000120);
			box.window().window().open(0);
			uint32_t checked;
			if (bit == 0xfffffffeu) checked = static_cast<uint8_t>(civ3::net::is_multiplayer()) ? 0 :
				the_tutorial().on().get();
			else if (bit == 12) checked = (civ3::the_game().preferences().get() & 12) == 12;
			else checked = (bit & civ3::the_game().preferences().get()) != 0;
			civ3::ui::check_box_set_checked(box, checked != 0);
			box.window().window().refresh();
			box.window().window().event_hooks()[3] = interface_sounds()[13].as<civ3::WindowEventHook>();
		}
		preference_button(prefs.ok_button(), ok_button_art(), 0, x + 0x3c0, y + 0x2da, prefs.window(), 0xb84);
		preference_button(prefs.cancel_button(), cancel_button_art(), -1, x + 0x3de, y + 0x2da, prefs.window(), 0x378);
		civ3::ui::scroll_bar_defaults_large();
		preference_slider(prefs.main_slider(), prefs, x + 0x104, y + 0x228, 2);
		prefs.main_volume() = static_cast<double>(static_cast<int32_t>(main_volume_setting().get()));
		civ3::ui::scroll_bar_set_position(prefs.main_slider(), civ3::ftol(prefs.main_volume()));
		prefs.saved_main_volume() = civ3::ftol(prefs.main_volume());
		prefs.main_fraction() = static_cast<double>(static_cast<int32_t>(main_volume_setting().get())) /
			static_cast<double>(prefs.main_slider().maximum().get());
		prefs.main_slider().form().window().open(0);
		preference_slider(prefs.music_slider(), prefs, x + 0x104, y + 0x246, 1);
		prefs.music_volume() = static_cast<double>(static_cast<int32_t>(music_volume_setting().get()));
		civ3::ui::scroll_bar_set_position(prefs.music_slider(), civ3::ftol(prefs.music_volume()));
		prefs.saved_music_volume() = civ3::ftol(prefs.music_volume());
		civ3::engine::sound_mixer_set_volume(the_sound_wave_manager(), 0, static_cast<uint32_t>(civ3::ftol(prefs.music_volume().get() * prefs.main_fraction())));
		prefs.music_slider().form().window().open(0);
		preference_slider(prefs.effects_slider(), prefs, x + 0x104, y + 0x264, 0);
		prefs.sound_volume() = static_cast<double>(static_cast<int32_t>(sound_volume_setting().get()));
		civ3::ui::scroll_bar_set_position(prefs.effects_slider(), civ3::ftol(prefs.sound_volume()));
		prefs.saved_effects_volume() = civ3::ftol(prefs.sound_volume());
		civ3::engine::sound_mixer_set_volume(the_sound_wave_manager(), 1, static_cast<uint32_t>(civ3::ftol(prefs.main_fraction().get() * prefs.sound_volume())));
		prefs.effects_slider().form().window().open(0);
		prefs.animation_speed() = static_cast<int32_t>(scroll_speed_setting().get());
		const civ3::AudioPicker picker = prefs.speed_picker();
		const Picker control = picker.control();
		const int32_t speed = prefs.animation_speed();
		ui::picker_add(control, preference_label(0xc4 + static_cast<uint32_t>(speed) * 4), speed);
		for (uint32_t i = 0; i < 3; ++i)
			if (i != static_cast<uint32_t>(prefs.animation_speed().get()))
				ui::picker_add(control, preference_label(0xc4 + i * 4), static_cast<int32_t>(i));
		picker.owner() = prefs;
		picker.count() = 3;
		picker.x() = x + 0x2cf;
		picker.y() = y + 0xe0;
		picker.width() = 0x96;
		picker.height() = 100;
		ui::picker_create(control, picker.x(), picker.y(), 0x96, 100, prefs.window(), 0);
		const DrawingFont window_font = ui::font_get(14, 0);
		civ3::ui::list_part_set_fonts(control.drop().box().base(), window_font, civ3::DrawingFont(0), civ3::DrawingFont(0));
		const DrawingFont surface_font = ui::font_get(14, 0);
		civ3::engine::surface_set_font(picker.surface(), surface_font, civ3::DrawingFont(0), civ3::DrawingFont(0), civ3::DrawingFont(0));
		civ3::ui::picker_reset(picker.control());
		civ3::ui::window_open(prefs.window(), 0);
		prefs.ok_button().control().form().window().open(0);
		prefs.cancel_button().control().form().window().open(0);
		civ3::ui::close_popups(false);
		prefs.window().run(0, 0, 0);
	}
	civ3::engine::surface_destruct(surface);
}
uint32_t civ3::game::preferences_scrolled(AudioPreferences prefs, uint32_t id, int32_t scroll_position) {
	const double position = scroll_position;
	const auto volume = [&](double a, double b) {
		return static_cast<uint32_t>(civ3::ftol(a * b));
	};
	const auto set_volume = [&](uint32_t kind, uint32_t value) {
		return civ3::engine::sound_mixer_set_volume(the_sound_wave_manager(), kind, value);
	};
	switch (id) {
	case 0:
		prefs.sound_volume() = position;
		return set_volume(1, volume(position, prefs.main_fraction()));
	case 1:
		prefs.music_volume() = position;
		return set_volume(0, volume(position, prefs.main_fraction()));
	case 2: {
		const double maximum = static_cast<double>(prefs.main_slider().maximum().get());
		prefs.main_fraction() = position / maximum;
		set_volume(1, volume(prefs.main_fraction(), prefs.sound_volume()));
		set_volume(0, volume(prefs.music_volume(), prefs.main_fraction()));
		prefs.main_volume() = position;
		return static_cast<uint32_t>(std::bit_cast<uint64_t>(position));
	}
	case 3: prefs.animation_speed() = scroll_position; return id;
	default: return id;
	}
}

uint32_t civ3::game::preferences_speed_open(const civ3::AudioPicker picker) {
	const Picker control = picker.control();
	const ListBox drop = control.drop().box();
	const ListBoxBase list = drop.base();
	ui::name_list_clear(list.rows());
	list.selected() = 0;
	drop.top() = 0;
	drop.lines() = 0;
	const auto speed = [&] { return static_cast<uint32_t>(picker.owner()->animation_speed().get()); };
	const auto add = [&](uint32_t k) {
		ui::picker_add(control, preference_label(0xc4 + 4 * k), static_cast<int32_t>(k));
	};
	add(speed());
	for (uint32_t k = 0; k < 3; ++k)
		if (k != speed()) add(k);
	const Surface surface = picker.surface();
	const auto picture_height = [&]() -> int32_t {
		const engine::WindowSurface jgl = (*surface.jgl_surface()).as<engine::WindowSurface>();
		return jgl ? static_cast<int32_t>(jgl.height()) : 0;
	};
	const int32_t low = picture_height() + 0x39;
	const int32_t high = picture_height() + 0x156;
	const int32_t height = picture_height() + (low < high ? 0x39 : 0x156);
	ui::picker_create(control, picker.x(), picker.y(), picker.width(), static_cast<uint32_t>(height), picker.owner()->window(), 0);
	ui::list_part_set_fonts(list, ui::font_get(14, 0), civ3::DrawingFont(0), civ3::DrawingFont(0));
	const DrawingFont absent(0);
	engine::surface_set_font(surface, ui::font_get(14, 0), absent, absent, absent);
	civ3::ui::picker_open(picker.control());
	civ3::ui::picker_reset(picker.control());
	civ3::ui::picker_select(picker.control(), static_cast<int32_t>(speed()));
	return play_sound_effect(0x27);
}
uint32_t civ3::game::preferences_speed_picked(const civ3::AudioPicker picker) {
	const AudioPreferences prefs = *picker.owner();
	const int32_t chosen = picker.control().chosen().get();
	if (chosen != prefs.animation_speed() && chosen != -1) {
		prefs.animation_speed() = chosen;
		prefs.window().refresh();
	}
	play_sound_effect(0x1b);
	return (civ3::ui::picker_reset(picker.control()), 0u);
}
uint32_t civ3::game::preferences_command(const civ3::AudioPreferences prefs, const int32_t command) {
	if (command == 0 || command == -1) {
		prefs.accepted() = command == 0;
		prefs.window().close();
	}
	return 0;
}
uint32_t civ3::game::preferences_key(const civ3::AudioPreferences prefs, uint32_t, const uint32_t key) {
	if (key == 13 || key == 27) {
		prefs.accepted() = key == 13;
		prefs.window().close();
	}
	return 1;
}
civ3::AudioPreferences civ3::game::preferences_construct(const civ3::AudioPreferences prefs) {
	civ3::engine::form_construct(prefs.form());
	civ3::engine::sprite_construct(prefs.background());
	civ3::ui::button_construct(prefs.ok_button());
	civ3::ui::button_construct(prefs.cancel_button());
	civ3::crt::eh_vector_vb_constructor_iterator(prefs.boxes().ptr(), sizeof(CheckBoxLayout), prefs.boxes().count, civ3::code_of<&civ3::ui::check_box_construct>(), civ3::code_of<&civ3::ui::check_box_complete_destruct>());
	civ3::ui::picker_construct(prefs.speed_picker().control());
	prefs.speed_picker().control().vtable() = CIV3_VTABLE(preferences_picker_vtable);
	civ3::ui::scroll_bar_construct(prefs.effects_slider());
	civ3::ui::scroll_bar_construct(prefs.music_slider());
	civ3::ui::scroll_bar_construct(prefs.main_slider());
	prefs.window().vtable() = CIV3_VTABLE(preferences_vtable);
	prefs.form().surface().vtable() = CIV3_VTABLE(preferences_surface_vtable);
	return prefs;
}
namespace {
void destroy_preference_button(const civ3::Button& button) {
	const civ3::Form form = button.control().form();
	form.window().vtable() = CIV3_VTABLE(button_vtable);
	form.surface().vtable() = CIV3_VTABLE(button_part_vtable);
	civ3::engine::button_destruct_members(button);
	civ3::ui::button_base_destruct(button.as<civ3::Control>());
}
void destroy_preference_slider(const civ3::ScrollBar& slider, bool whole_first_button) {
	slider.form().window().vtable() = CIV3_VTABLE(scroll_bar_vtable);
	slider.form().surface().vtable() = CIV3_VTABLE(scroll_bar_part_vtable);
	civ3::ui::scroll_bar_reset(slider);
	destroy_preference_button(slider.last());
	if (whole_first_button) civ3::ui::button_destruct(slider.first());
	else destroy_preference_button(slider.first());
	civ3::engine::form_destruct(slider.as<civ3::Form>());
}
}
uint32_t civ3::game::preferences_destruct(const civ3::AudioPreferences prefs) {
	prefs.window().vtable() = CIV3_VTABLE(preferences_vtable);
	prefs.form().surface().vtable() = CIV3_VTABLE(preferences_surface_vtable);
	destroy_preference_slider(prefs.main_slider(), false);
	destroy_preference_slider(prefs.music_slider(), true);
	destroy_preference_slider(prefs.effects_slider(), true);
	civ3::ui::picker_destruct(prefs.speed_picker().control());
	civ3::crt::eh_vector_destructor_iterator(prefs.boxes().ptr(), sizeof(CheckBoxLayout), prefs.boxes().count, civ3::code_of<&civ3::ui::check_box_complete_destruct>());
	destroy_preference_button(prefs.cancel_button());
	destroy_preference_button(prefs.ok_button());
	prefs.background().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::engine::sprite_release(prefs.background());
	return civ3::engine::form_destruct(prefs.form());
}
civ3::AudioPreferences civ3::game::preferences_delete(AudioPreferences prefs, uint32_t flags) {
	preferences_destruct(prefs);
	if (flags & 1) crt::operator_delete(prefs.ptr());
	return prefs;
}
// The same deleting destructor through the form's surface (slot 0xc).
civ3::AudioPreferences civ3::game::preferences_delete_from_surface(Surface surface, uint32_t flags) {
	return preferences_delete(AudioPreferences::from_surface(surface), flags);
}
namespace {
void preference_text(civ3::Surface surface, uint32_t label, int32_t x, int32_t y, bool center = false) {
	const gaddr<const char> text = preference_label(label);
	if (!text) return;
	const int32_t n = static_cast<int32_t>(Bytes(text).str().size());
	if (center) civ3::engine::surface_draw_text_centered_at(surface, text, x, y, n);
	else civ3::engine::surface_draw_text(surface, text, x, y, n);
}
void preference_font(civ3::Surface surface, int32_t size) {
	const civ3::DrawingFont font = civ3::ui::font_get(size, 0);
	const civ3::DrawingFont absent(0);
	civ3::engine::surface_set_font(surface, font, absent, absent, absent);
}
}

uint32_t civ3::game::preferences_paint(const civ3::AudioPreferences prefs) {
	const int32_t x = (static_cast<int32_t>(civ3::the_scenario().screen_width().get()) - prefs.background().width().get()) / 2;
	const int32_t y = (static_cast<int32_t>(civ3::the_scenario().screen_height().get()) - prefs.background().height().get()) / 2;
	const Surface surface = prefs.form().surface();
	civ3::engine::sprite_draw(prefs.background(), surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y), civ3::Palette(0));
	civ3::engine::surface_set_style0(surface, 0x80000000u, 0xffffffffu, 2, 2);
	preference_font(surface, 24);
	preference_text(surface, 0xb88, x + 0x200, y + 0x1e, true);
	preference_font(surface, 20);
	preference_text(surface, 0xb8c, x + 0x64, y + 0x73);
	preference_text(surface, 0xb90, x + 0x64, y + 0x13d);
	preference_text(surface, 0xb94, x + 0x64, y + 0x20d);
	preference_font(surface, 14);
	const ::civ3::JglSurface canvas = *prefs.speed_picker().surface().jgl_surface();
	const uint32_t width = canvas ? canvas.width() : 0;
	const gaddr<const char> animation_speed = preference_label(0xafc);
	if (animation_speed) civ3::engine::surface_draw_text_centered(surface, animation_speed, static_cast<uint32_t>(x + 0x2cf), static_cast<uint32_t>(y + 0xd0), width, static_cast<int32_t>(Bytes(animation_speed).str().size()));
	for (uint32_t i = 0; i < 33; ++i) {
		preference_text(surface, 0xb00 + i * 4, x + preference_box_x.get()[i] + 20, y + preference_box_y.get()[i]);
		prefs.box(i).window().window().refresh();
	}
	prefs.effects_slider().form().window().refresh();
	prefs.music_slider().form().window().refresh();
	return prefs.main_slider().form().window().refresh();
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
