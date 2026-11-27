// Music selection and interface sounds.
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/net/layer_globals.h"
#include "civ3/game/tutorial.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/ui/popup.h"
#include "civ3/engine/native/audio.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/button_reset.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/ui/native/picker.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/net/poll.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/files.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/game/audio.h"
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

gaddr<char> resolve_sound(rc::Cpu& c, gaddr<const char> name, bool fatal, uint32_t depth = 0) {
	return civ3::direct_at<civ3::paths::scenario_resolve>(c, depth, civ3::the_scenario(c), name, fatal);
}

void stop_map_music(rc::Cpu& c) {
	if (const SoundProxy music = *civ3::map_music(c); music) {
		civ3::direct<civ3::engine::sound_mixer_remove>(c, the_sound_wave_manager(c), music);
		civ3::direct<civ3::engine::sound_playlist_clear>(c, music.as<SoundPlaylist>());
		civ3::direct<civ3::engine::sound_object_delete>(c, music);
	}
	civ3::map_music(c).set(0);
}

} // namespace

uint32_t civ3::game::map_music_custom(rc::Cpu& c, bool cd, gaddr<const char> prefix) {
	civ3::storage_t<char[0x104]> line_storage{};
	civ3::storage_t<char[0x104]> path_storage{};
	constexpr uint32_t depth = 0x210;

	const auto line = civ3::local_view<char[0x104]>(line_storage);
	const auto path = civ3::local_view<char[0x104]>(path_storage);
	line.bytes()[0] = 0;
	path.bytes()[0] = 0;
	const gaddr<const char> file = resolve_sound(c, ::source_literals::str_music_list.ptr(), false, depth).as<const char>();
	if (direct_at<crt::_access>(c, depth, file, 4) == -1) return 0;
	const gaddr<CrtFile> stream = direct_at<crt::fopen>(c, depth, file, ::source_literals::str_read.ptr());
	if (stream) {
		while (!crt::at_eof(c, stream)) {
			if (!direct_at<crt::fgets>(c, depth, line.ptr().as<char>(), line.count, stream)) continue;
			direct_at<engine::string_strip_newline>(c, depth, line.ptr());
			direct_at<engine::string_trim>(c, depth, line.ptr());
			if (!line.bytes()[0]) continue;
			custom_music_tracks(c) += 1;
			const std::string track_name = std::string(prefix ? Bytes(c, prefix).str() : std::string_view()) +
				"sounds\\build\\" + std::string(civ3::bytes_of(line).str());
			civ3::bytes_of(path).strcpy(track_name.c_str());
			const gaddr<char> track = cd ? path.ptr().as<char>() : resolve_sound(c, path.ptr(), true, depth);
			direct_at<engine::sound_playlist_add>(c, depth, SoundPlaylist(c, civ3::map_music(c).get().as<SoundPlaylist>()), track);
		}
	}
	// The original leaves this stream open, including its successful path.
	return 1;
}
CIV3_ADAPTER(map_music_custom, civ3::game::map_music_custom);

uint32_t civ3::game::initialize_map_music(rc::Cpu& c, uint32_t player, uint32_t era, uint8_t introduction) {
	civ3::storage_t<char[0x104]> path_storage{};
	music_rolled_over(c) = 0;
	custom_music_tracks(c) = 0;
	custom_music_next(c) = 0;
	music_poll_count(c) = 0;
	direct<install::min_install>(c);
	uint32_t result = 0;
	if (const SoundProxy old = *civ3::map_music(c); old) {
		direct<engine::sound_mixer_remove>(c, the_sound_wave_manager(c), old);
		last_playlist(c) = old;
		result = old.start_fade(c);
		previous_music_track(c) = -1;
		civ3::map_music(c).set(0);
	}
	if (!(the_game(c).preferences() & 8)) return result;
	result = direct<engine::sound_object_create>(c, civ3::map_music(c).ptr(), nullptr, 8);
	if (result) return result;
	if (music_era(c) == 0xffffffffu) music_scenario(c).bytes()[0] = 0;
	music_era(c) = era;
	const Scenario scenario = the_scenario(c);
	const bool custom = scenario.game_setup().unknown_1a72() &&
		civ3::bytes_of(music_scenario(c)).str() != civ3::bytes_of(scenario.version().title()).str() &&
		static_cast<uint8_t>(direct<map_music_custom>(c, false, gaddr<const char>(nullptr)));
	if (custom) music_introductions(c) = 0;
	else {
		const int32_t race = civ3::player(c, player).race();
		const int32_t culture = scenario.civilizations()[static_cast<uint32_t>(race)].culture_group();
		const bool fantasy = scenario.game_setup().fantasy_mode() == 1;
		const auto track_at = [&](uint32_t i) { return fantasy ? fantasy_music_names(c)[i] : music_names(c)[era][i]; };
		const MusicTrack own = track_at(static_cast<uint32_t>(culture));
		const int32_t introductions = introduction && !fantasy ? own.introduction_count().get() : 0;
		music_introductions(c) = introductions;
		constexpr uint32_t depth = 0x124;
		const Bytes path = civ3::bytes_of(civ3::local_view<char[0x104]>(path_storage));
		const std::string own_name = "sounds\\build\\" + std::string(civ3::bytes_of(own.name()).str());
		const auto add_track = [&](const std::string& name) {
			path.strcpy(name.c_str());
			const gaddr<char> file = resolve_sound(c, path.ptr<const char>(), true, depth);
			direct_at<engine::sound_playlist_add>(c, depth, SoundPlaylist(c, civ3::map_music(c).get().as<SoundPlaylist>()), file);
		};
		uint32_t order = 0;
		for (int32_t i = 0; i < introductions; ++i)
			add_track(own_name + static_cast<char>('a' + i) + ".wav");
		while (order < 5 && music_culture_order(c)[era][order] != culture) ++order;
		for (uint32_t i = 0; i < 5; ++i) {
			const MusicTrack track = track_at(static_cast<uint32_t>(music_culture_order(c)[era][order].get()));
			add_track("sounds\\build\\" + std::string(civ3::bytes_of(track.name()).str()) + "Full.mp3");
			order = (order + 1) % 5;
		}
	}
	if (const SoundProxy music = *civ3::map_music(c); music) {
		music.as<SoundPlaylist>().select_track(c, 0);
		result = direct<engine::sound_mixer_add>(c, the_sound_wave_manager(c), 0, music);
	}
	previous_music_track(c) = -1;
	return result;
}
CIV3_ADAPTER(initialize_map_music, civ3::game::initialize_map_music);

namespace {

CIV3_GLOBAL(interface_sounds, interface_sounds, civ3::embed<civ3::SoundProxy>[63]);

} // namespace

uint32_t civ3::game::play_sound_effect(rc::Cpu& c, uint32_t effect) {
	return civ3::direct<civ3::engine::sound_play>(c, interface_sounds(c)[effect]);
}
CIV3_ADAPTER(play_sound_effect, civ3::game::play_sound_effect);
uint32_t civ3::game::main_menu_music(rc::Cpu& c) {
	const int32_t main = civ3::direct<civ3::prefs::read_int>(c, ::source_literals::str_main_volume.ptr(), 127, 0);
	const double fraction = static_cast<double>(main) * (1.0 / 127.0);
	const int32_t music = civ3::direct<civ3::prefs::read_int>(c, ::source_literals::str_music_volume.ptr(), 127, 0);
	const uint32_t music_volume = static_cast<uint32_t>(civ3::ftol(static_cast<double>(music) * fraction));
	civ3::direct<civ3::engine::sound_mixer_set_volume>(c, the_sound_wave_manager(c), 0, music_volume);
	const int32_t effects = civ3::direct<civ3::prefs::read_int>(c, ::source_literals::str_sfx_volume.ptr(), 127, 0);
	const uint32_t sound_volume = static_cast<uint32_t>(civ3::ftol(static_cast<double>(effects) * fraction));
	return civ3::direct<civ3::engine::sound_mixer_set_volume>(c, the_sound_wave_manager(c), 1, sound_volume);
}
CIV3_ADAPTER(main_menu_music, civ3::game::main_menu_music);
uint32_t civ3::game::map_music_stop(rc::Cpu& c) { stop_map_music(c); return 0; }
CIV3_ADAPTER(map_music_stop, civ3::game::map_music_stop);
uint32_t civ3::game::game_cleanup(rc::Cpu& c) {
	civ3::direct<civ3::engine::sound_proxy_stop>(c, menu_music(c));
	stop_map_music(c);
	civ3::direct<civ3::engine::sound_wave_unload>(c, diplomacy_music(c));
	return civ3::direct<civ3::engine::sound_proxy_stop>(c, credits_music(c));
}
CIV3_ADAPTER(game_cleanup, civ3::game::game_cleanup);

uint32_t civ3::game::advisor_close(rc::Cpu& c) {
	const SoundProxy music = *civ3::map_music(c);
	if (!music) return 0;
	const SoundProxy previous = *last_playlist(c);
	if (previous && !previous.is_playing(c)) {
		civ3::direct<civ3::engine::sound_mixer_remove>(c, the_sound_wave_manager(c), previous);
		civ3::direct<civ3::engine::sound_playlist_clear>(c, previous.as<SoundPlaylist>());
		civ3::direct<civ3::engine::sound_object_delete>(c, previous);
		last_playlist(c).set(0);
	}
	int32_t track = static_cast<int32_t>(previous_music_track(c).get());
	if (track == -1 && !music_rolled_over(c)) {
		previous_music_track(c) = 0;
		return music.play(c);
	}
	const int32_t custom = static_cast<int32_t>(custom_music_tracks(c).get());
	const int32_t intro = static_cast<int32_t>(music_introductions(c).get());
	if (custom < 1) {
		const int32_t next = track + 1 == intro + 5 ? intro : track + 1;
		if (music.as<SoundPlaylist>().select_track(c, static_cast<uint32_t>(next))) return 0;
	} else {
		const uint32_t next = custom_music_next(c).get();
		if (music.as<SoundPlaylist>().select_track(c, next)) return 0;
		custom_music_next(c) = next + 1 == static_cast<uint32_t>(custom) ? 0 : next + 1;
	}
	if (custom < 1) {
		if (track + 1 < intro + 5) previous_music_track(c) = static_cast<uint32_t>(track + 1);
		else {
			track = intro - 1;
			previous_music_track(c) = static_cast<uint32_t>(track);
			music_rolled_over(c) = track == -1;
		}
	}
	return 0;
}
CIV3_ADAPTER(advisor_close, civ3::game::advisor_close);
uint32_t civ3::game::sound_stop(rc::Cpu& c) {
	const SoundProxy music = *civ3::map_music(c);
	if (!music || music.as<SoundPlaylist>().track_playing(c)) return 0;
	if (static_cast<int32_t>(custom_music_tracks(c).get()) < 1) {
		const int32_t count = static_cast<int32_t>(music_introductions(c).get());
		if (count <= static_cast<int32_t>(previous_music_track(c).get()) && count > 0)
			return civ3::direct<civ3::game::advisor_close>(c);
	} else {
		const uint32_t polls = music_poll_count(c).get() + 1;
		music_poll_count(c) = polls;
		if (static_cast<int32_t>(polls) > 9) {
			music_poll_count(c) = 0;
			return civ3::direct<civ3::game::advisor_close>(c);
		}
	}
	return 0;
}
CIV3_ADAPTER(sound_stop, civ3::game::sound_stop);

uint32_t civ3::game::interface_sound_load(rc::Cpu& c, gaddr<uint16_t>) {
	for (uint32_t i = 0; i < 63; ++i) {
		const SoundProxy sound = interface_sounds(c)[i];
		civ3::direct<civ3::engine::sound_mixer_remove>(c, the_sound_wave_manager(c), sound);
		civ3::direct<civ3::engine::sound_wave_unload>(c, sound);
	}
	const uint32_t volume = sound_volume_setting(c).get();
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
		const SoundProxy sound = interface_sounds(c)[file.sound];
		const gaddr<char> path = resolve_sound(c, (civ3::bytes_of(interface_filenames(c)) + file.filename).ptr<const char>(), true);
		civ3::direct<civ3::engine::sound_wave_open>(c, sound, path, 0);
		civ3::direct<civ3::engine::sound_stream_set_volume>(c, sound, volume);
		// The original cross-registers the two added voices. Keep the
		// channel membership order even though their loading order differs.
		const uint32_t registered = file.sound == 55 ? 47 : file.sound == 47 ? 55 : file.sound;
		civ3::direct<civ3::engine::sound_mixer_add>(c, the_sound_wave_manager(c), 1,
			interface_sounds(c)[registered]);
	}
	return 0;
}
CIV3_ADAPTER(interface_sound_load, civ3::game::interface_sound_load);

namespace {
uint32_t play_unit_sound(rc::Cpu& c, uint32_t index) {
	if (!(civ3::the_game(c).preferences().get() & 4)) return 0;
	if (civ3::direct<civ3::engine::sound_is_playing>(c,
		unit_sounds(c)[current_unit_sound(c)])) return 0;
	current_unit_sound(c) = index;
	const SoundProxy sound = unit_sounds(c)[index];
	civ3::direct<civ3::engine::sound_wave_deferred_load>(c, sound);
	civ3::direct<civ3::engine::sound_set_frequency>(c, sound, 0);
	return civ3::direct<civ3::engine::sound_play>(c, sound);
}
}
void civ3::game::play_city_sound(rc::Cpu& c, uint32_t index) { play_unit_sound(c, index); }
CIV3_ADAPTER(play_city_sound, civ3::game::play_city_sound);
uint32_t civ3::game::unit_sound_event(rc::Cpu& c, const civ3::AudioEvent event) {
	if (!event) return 0;
	const civ3::AudioEvent item = event;
	const int32_t index = item.sound();
	if (index < 0 || index >= 5 || !item.enabled()) return 0;
	return play_unit_sound(c, static_cast<uint32_t>(index));
}
CIV3_ADAPTER(unit_sound_event, civ3::game::unit_sound_event);
uint32_t civ3::game::ok_click_sound_play(rc::Cpu& c) {
	int32_t pitch = ok_click_pitch(c);
	civ3::direct<civ3::engine::sound_set_pitch>(c, ok_sound(c),
		static_cast<uint32_t>(pitch));
	const uint32_t result = civ3::direct<civ3::engine::sound_play>(c, ok_sound(c));
	pitch += pitch >= 0 ? -300 : 200;
	if (pitch <= -1200 || pitch >= 1200) pitch = 0;
	ok_click_pitch(c) = pitch;
	return result;
}
CIV3_ADAPTER(ok_click_sound_play, civ3::game::ok_click_sound_play);
uint32_t civ3::game::button_hover_sound_play(rc::Cpu& c) { return civ3::direct<civ3::engine::sound_play>(c,
	hover_sound(c)); }
CIV3_ADAPTER(button_hover_sound_play, civ3::game::button_hover_sound_play);

uint32_t civ3::game::sound_set_up(rc::Cpu& c, gaddr<uint16_t> system) {
	audio_choices_hook(c) = code_of<&unit_sound_event>();
	civ3::bytes_of(audio_choices_shown(c)).copy_forward(c, civ3::bytes_of(default_sound_events(c)), audio_choices_shown(c).count);
	after_key_hook(c) = code_of<&engine::debug_trace>();
	play_click_hook(c) = code_of<&ok_click_sound_play>();
	play_hover_hook(c) = code_of<&button_hover_sound_play>();
	civ3::direct<civ3::game::main_menu_music>(c);
	civ3::direct<civ3::game::interface_sound_load>(c, system);
	const gaddr<char> menu = resolve_sound(c, menu_music_name(c).get().as<const char>(), true);
	civ3::direct<civ3::engine::sound_wave_open>(c, menu_music(c), menu, 0x506);
	civ3::direct<civ3::engine::sound_mixer_add>(c, the_sound_wave_manager(c), 0, menu_music(c));
	const gaddr<char> credits = resolve_sound(c, ::source_literals::credits_music_filename.ptr(), true);
	civ3::direct<civ3::engine::sound_wave_open>(c, credits_music(c), credits, 0x506);
	civ3::direct<civ3::engine::sound_mixer_add>(c, the_sound_wave_manager(c), 0, credits_music(c));
	const uint32_t preferences = civ3::the_game(c).preferences();
	if (!(preferences & 4)) civ3::direct<civ3::engine::sound_mixer_disable>(c, the_sound_wave_manager(c), 1);
	if (!(preferences & 8)) the_sound_wave_manager(c).channel(0).enabled() = 0;
	const WindowHookDefaults hooks = window_hook_defaults(c);
	hooks.hook8() = 0;
	hooks.closed_hook() = nullptr;
	hooks.opened_hook() = nullptr;
	hooks.hook4() = 0;
	for (uint32_t i = 0; i < 34; ++i)
		if (i != 14) hooks.event_hooks()[i] = 0;
	return 0;
}
CIV3_ADAPTER(sound_set_up, civ3::game::sound_set_up);

namespace {
void set_check(rc::Cpu& c, const civ3::CheckBox& box, uint32_t checked) {
	civ3::direct<civ3::ui::check_box_set_checked>(c, box, checked);
}
void refresh_check(rc::Cpu& c, const civ3::CheckBox& box) {
	box.window().window().refresh(c);
}
uint32_t preference_volume(int32_t setting, const civ3::AudioPreferences& prefs) {
	const double value = static_cast<double>(setting) * prefs.main_fraction();
	return static_cast<uint32_t>(civ3::ftol(value));
}
}
uint32_t civ3::game::preferences_effects(rc::Cpu& c, AudioPreferences prefs, uint32_t enabled, bool update_all) {
	if (update_all) civ3::direct<civ3::engine::window_set_cursor>(c, prefs.window(), 0x7f02);
	const civ3::Game game = civ3::the_game(c);
	if (enabled) {
		game.preferences() |= 4;
		if (civ3::direct<civ3::engine::sound_mixer_disabled>(c, the_sound_wave_manager(c), 1) & 0xff)
			civ3::direct<civ3::engine::sound_mixer_enable>(c, the_sound_wave_manager(c), 1);
		civ3::direct<civ3::engine::sound_mixer_unpause>(c, the_sound_wave_manager(c), 1);
		civ3::direct<civ3::engine::sound_mixer_set_volume>(c, the_sound_wave_manager(c), 1,
			preference_volume(sound_volume_setting(c).get(), prefs));
	} else {
		game.preferences() &= ~4u;
		civ3::direct<civ3::engine::sound_mixer_pause>(c, the_sound_wave_manager(c), 1);
	}
	set_check(c, prefs.effects_box(), enabled);
	prefs.effects() = enabled != 0;
	refresh_check(c, prefs.effects_box());
	if (update_all) {
		set_check(c, prefs.all_box(), enabled && prefs.music_box().any_checked());
		prefs.all() = enabled && prefs.music_box().any_checked();
		refresh_check(c, prefs.all_box());
		civ3::direct<civ3::engine::window_set_cursor>(c, prefs.window(), 0x7f00);
	}
	return 0;
}
CIV3_ADAPTER(preferences_effects, civ3::game::preferences_effects);

uint32_t civ3::game::preferences_music(rc::Cpu& c, AudioPreferences prefs, uint32_t enabled, bool update_all) {
	if (update_all) civ3::direct<civ3::engine::window_set_cursor>(c, prefs.window(), 0x7f02);
	const civ3::Game game = civ3::the_game(c);
	if (enabled) {
		game.preferences() |= 8;
		civ3::direct<civ3::engine::sound_mixer_enable>(c, the_sound_wave_manager(c), 0);
		civ3::direct<civ3::engine::sound_mixer_set_volume>(c, the_sound_wave_manager(c), 0,
			preference_volume(music_volume_setting(c).get(), prefs));
		if (civ3::main_menu_shown(c)) civ3::direct<civ3::engine::sound_play>(c,
			menu_music(c));
		else {
			if (!civ3::map_music(c)) {
				const uint32_t player = static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get());
				direct<initialize_map_music>(c, player, static_cast<uint32_t>(civ3::player(c, player).era().get()), 1);
			}
			const SoundProxy music = *civ3::map_music(c);
			if (music) music.play(c);
		}
	} else {
		game.preferences() &= ~8u;
		civ3::direct<civ3::engine::sound_mixer_disable>(c, the_sound_wave_manager(c), 0);
	}
	set_check(c, prefs.music_box(), enabled);
	prefs.music() = enabled != 0;
	refresh_check(c, prefs.music_box());
	if (update_all) {
		set_check(c, prefs.all_box(), enabled && prefs.effects_box().any_checked());
		prefs.all() = enabled && prefs.effects_box().any_checked();
		refresh_check(c, prefs.all_box());
		civ3::direct<civ3::engine::window_set_cursor>(c, prefs.window(), 0x7f00);
	}
	return 0;
}

CIV3_ADAPTER(preferences_music, civ3::game::preferences_music);

uint32_t civ3::game::preferences_poll(rc::Cpu& c, const civ3::AudioPreferences prefs) {
	civ3::direct<civ3::net::poll>(c);
	if (!civ3::direct<civ3::engine::window_shown>(c, prefs.window())) return 1;
	const bool all = prefs.all_box().any_checked();
	if (all != static_cast<bool>(prefs.all())) {
		civ3::direct<civ3::engine::window_set_cursor>(c, prefs.window(), 0x7f02);
		if (prefs.music_box().any_checked() != all)
			direct<preferences_music>(c, prefs, all, false);
		if (prefs.effects_box().any_checked() != all)
			direct<preferences_effects>(c, prefs, all, false);
		prefs.all() = prefs.all_box().any_checked();
		civ3::direct<civ3::engine::window_set_cursor>(c, prefs.window(), 0x7f00);
		return 1;
	}
	const bool effects = prefs.effects_box().any_checked();
	if (effects != static_cast<bool>(prefs.effects()))
		direct<preferences_effects>(c, prefs, effects, true);
	const bool music = prefs.music_box().any_checked();
	if (music != static_cast<bool>(prefs.music()))
		direct<preferences_music>(c, prefs, music, true);
	return 1;
}
CIV3_ADAPTER(preferences_poll, civ3::game::preferences_poll);

uint32_t civ3::game::preferences_close(rc::Cpu& c, const civ3::AudioPreferences prefs) {
	const bool shown = civ3::direct<civ3::engine::window_shown>(c, prefs.window()) != 0;
	civ3::direct<civ3::ui::window_close>(c, prefs.window());
	if (!shown) return 0;
	civ3::direct<play_sound_effect>(c, !prefs.accepted());
	if (prefs.accepted()) {
		const civ3::Game game = civ3::the_game(c);
		for (uint32_t i = 0; i < 33; ++i) {
			const uint32_t flag = preference_flags.get()[i];
			if (static_cast<int32_t>(flag) > 0 && !(flag & (flag - 1))) {
				const bool checked = prefs.box(i).any_checked();
				if (checked) game.preferences() |= flag;
				else game.preferences() &= ~flag;
				if (civ3::direct<civ3::net::is_multiplayer>(c) && flag == Game::repeat_unit_production &&
				    preferences_mp_running(c))
					civ3::direct<civ3::net::send_preferences>(c, civ3::the_mp_object(c), static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get()),
					                                          checked);
			} else if (flag == 0xfffffffeu)
				direct<tutorial::set_on>(c, the_tutorial(c), prefs.box(i).any_checked());
		}
		scroll_speed_setting(c) = static_cast<uint32_t>(prefs.animation_speed().get());
		const int32_t main = civ3::ftol(prefs.main_volume());
		prefs.saved_main_volume() = main;
		prefs.saved_effects_volume() = civ3::ftol(prefs.sound_volume());
		prefs.saved_music_volume() = civ3::ftol(prefs.music_volume());
		main_volume_setting(c) = static_cast<uint32_t>(main);
		music_volume_setting(c) = static_cast<uint32_t>(civ3::ftol(prefs.music_volume()));
		sound_volume_setting(c) = static_cast<uint32_t>(civ3::ftol(prefs.sound_volume()));
		civ3::direct<civ3::prefs::write_setup>(c);
	} else {
		prefs.animation_speed() = static_cast<int32_t>(scroll_speed_setting(c).get());
		const double main = static_cast<double>(static_cast<int32_t>(main_volume_setting(c).get()));
		prefs.main_volume() = main;
		civ3::direct<civ3::ui::scroll_bar_set_position>(c, prefs.main_slider(),
			civ3::ftol(main));
		const int32_t effects = prefs.saved_effects_volume();
		prefs.sound_volume() = static_cast<double>(effects);
		civ3::direct<civ3::ui::scroll_bar_set_position>(c, prefs.effects_slider(), effects);
		const double effect_volume = static_cast<double>(effects) * prefs.main_fraction();
		civ3::direct<civ3::engine::sound_mixer_set_volume>(c, the_sound_wave_manager(c), 1,
			static_cast<uint32_t>(civ3::ftol(effect_volume)));
		prefs.music_volume() = static_cast<double>(static_cast<int32_t>(music_volume_setting(c).get()));
		const int32_t music = prefs.saved_music_volume();
		civ3::direct<civ3::ui::scroll_bar_set_position>(c, prefs.music_slider(), music);
		const double music_volume = static_cast<double>(music) * prefs.main_fraction();
		civ3::direct<civ3::engine::sound_mixer_set_volume>(c, the_sound_wave_manager(c), 0,
			static_cast<uint32_t>(civ3::ftol(music_volume)));
		const bool old_effects = prefs.old_effects();
		if (old_effects != prefs.effects_box().any_checked()) {
			if (old_effects) direct<engine::sound_mixer_enable>(c, the_sound_wave_manager(c), 1);
			else direct<engine::sound_mixer_disable>(c, the_sound_wave_manager(c), 1);
			direct<preferences_effects>(c, prefs, old_effects, true);
		}
		const bool old_music = prefs.old_music();
		if (old_music != prefs.music_box().any_checked())
			direct<preferences_music>(c, prefs, old_music, true);
	}
	civ3::direct<civ3::engine::sprite_release>(c, prefs.background());
	for (uint32_t i = 0; i < 33; ++i) civ3::direct<civ3::ui::check_box_reset>(c,
		prefs.box(i));
	prefs.ok_button().control().form().window().reset(c);
	prefs.cancel_button().control().form().window().reset(c);
	civ3::direct<civ3::ui::scroll_bar_reset>(c, prefs.main_slider());
	civ3::direct<civ3::ui::scroll_bar_reset>(c, prefs.effects_slider());
	civ3::direct<civ3::ui::scroll_bar_reset>(c, prefs.music_slider());
	return civ3::direct<civ3::engine::form_reset>(c, prefs.form());
}
CIV3_ADAPTER(preferences_close, civ3::game::preferences_close);


namespace {
gaddr<const char> preference_label(rc::Cpu& c, uint32_t offset, uint32_t depth = 0) {
	return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth, civ3::the_text_buffer(c),
		civ3::text_labels(c)[offset / sizeof(uint32_t)].get()).as<const char>();
}
void preference_button(rc::Cpu& c, uint32_t depth, civ3::Button button,
		       const civ3::Array<civ3::Sprite, 3>& sprites, int32_t id,
                       int32_t x, int32_t y, civ3::Window parent, uint32_t label) {
	const civ3::Sprite image = sprites[0];
	civ3::direct_at<civ3::ui::button_create>(c, depth, button, nullptr, id, x, y, image.width().get(),
		image.height().get(), parent.ptr(), 0);
	for (uint32_t i = 0; i < 3; ++i) button.images()[i] = sprites[i];
	civ3::direct_at<civ3::ui::button_set_tooltip>(c, depth, button, preference_label(c, label, depth));
	button.unknown_630() = 0;
	button.control().form().window().close_at(c, depth);
}
void preference_slider(rc::Cpu& c, uint32_t depth, civ3::ScrollBar slider, civ3::AudioPreferences prefs,
                       int32_t x, int32_t y, uint32_t id) {
	civ3::direct_at<civ3::ui::scroll_bar_create>(c, depth, slider, x, y, 0x196, 0x14, prefs.ptr().as<civ3::Window>(),
		static_cast<int32_t>(id), 0);
	slider.colors()[1] = slider_track_art(c);
	civ3::direct_at<civ3::ui::scroll_bar_set_range>(c, depth, slider, 0, 127);
}
}
// The preferences screen made from the game's flags and volumes and run
// until it closes (slot 0x110).
void civ3::game::preferences_run(rc::Cpu& c, const civ3::AudioPreferences prefs) {
	constexpr uint32_t depth = 0x300;

	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	civ3::direct_at<civ3::engine::surface_init>(c, depth, surface, civ3::the_scenario(c).screen_width().get(),
		civ3::the_scenario(c).screen_height().get(), 0, 1, 0, 0);
	const gaddr<char> file = resolve_sound(c, ::source_literals::str_preferences_background.ptr(), true, depth);
	civ3::direct_at<civ3::engine::pcx_read>(c, depth, surface, file, Palette::none(c), 0, 0x100, 1);
	const engine::WindowSurface canvas = (*surface.jgl_surface()).as<engine::WindowSurface>();
	const uint32_t height = canvas ? canvas.height_at(c, depth) : 0;
	const engine::WindowSurface current_canvas = (*surface.jgl_surface()).as<engine::WindowSurface>();
	const uint32_t width = current_canvas ? current_canvas.width_at(c, depth) : 0;
	civ3::direct_at<civ3::engine::sprite_copy_surface>(c, depth, prefs.background(),
		surface, 0, 0, static_cast<int32_t>(width), static_cast<int32_t>(height), 1, 1);
	civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
	const uint32_t flags = civ3::the_game(c).preferences();
	prefs.all() = (flags & 12) == 12;
	prefs.effects() = prefs.old_effects() = (flags & 4) != 0;
	prefs.music() = prefs.old_music() = (flags & 8) != 0;
	prefs.accepted() = 0;
	const int32_t x = (static_cast<int32_t>(civ3::the_scenario(c).screen_width().get()) - prefs.background().width().get()) / 2;
	const int32_t y = (static_cast<int32_t>(civ3::the_scenario(c).screen_height().get()) - prefs.background().height().get()) / 2;
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	rect.left() = rect.top() = 0;
	rect.right() = static_cast<int32_t>(civ3::the_scenario(c).screen_width().get());
	rect.bottom() = static_cast<int32_t>(civ3::the_scenario(c).screen_height().get());
	if (!direct_at<engine::window_set_rect>(c, depth, prefs.form(), rect, nullptr, 0, Window(c, 0), Window(c, 0), engine::WindowFrameMetrics(c, 0))) {
		// Black: the original asks jgl's IsRGB565 (slot 0xb4) first and
		// doesn't use the answer.
		direct_at<engine::form_clear>(c, depth, prefs.form(), 0x80000000u);
		const Sprite checkbox_image = check_box_art(c)[0];
		for (uint32_t i = 0; i < 33; ++i) {
			const civ3::CheckBox box = prefs.box(i);
			const int32_t bx = x + preference_box_x.get()[i];
			const int32_t by = y + preference_box_y.get()[i];
			civ3::direct_at<civ3::ui::check_box_reset>(c, depth, box);
			civ3::direct_at<civ3::ui::list_part_set_bounds>(c, depth, box.base(), bx - 2, by - 3,
				checkbox_image.width().get(), checkbox_image.height().get(), 0);
			const uint32_t bit = preference_flags.get()[i];
			civ3::direct_at<civ3::ui::check_box_set_text>(c, depth, box, ::civ3::source_literals::str_none.ptr(),
				static_cast<int32_t>(bit), 1);
			box.base().attach_to_at(c, depth, prefs.window(), bx - 1, by - 3, 0x1000120);
			box.window().window().open_at(c, depth, 0);
			uint32_t checked;
			if (bit == 0xfffffffeu) checked = static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) ? 0 :
				the_tutorial(c).on().get();
			else if (bit == 12) checked = (civ3::the_game(c).preferences().get() & 12) == 12;
			else checked = (bit & civ3::the_game(c).preferences().get()) != 0;
			civ3::direct_at<civ3::ui::check_box_set_checked>(c, depth, box, checked != 0);
			box.window().window().refresh_at(c, depth);
			box.window().window().event_hooks()[3] = interface_sounds(c)[13].as<civ3::WindowEventHook>();
		}
		preference_button(c, depth, prefs.ok_button(), ok_button_art(c), 0, x + 0x3c0, y + 0x2da, prefs.window(), 0xb84);
		preference_button(c, depth, prefs.cancel_button(), cancel_button_art(c), -1, x + 0x3de, y + 0x2da, prefs.window(), 0x378);
		civ3::direct_at<civ3::ui::scroll_bar_defaults_large>(c, depth);
		preference_slider(c, depth, prefs.main_slider(), prefs, x + 0x104, y + 0x228, 2);
		prefs.main_volume() = static_cast<double>(static_cast<int32_t>(main_volume_setting(c).get()));
		civ3::direct_at<civ3::ui::scroll_bar_set_position>(c, depth, prefs.main_slider(),
			civ3::ftol(prefs.main_volume()));
		prefs.saved_main_volume() = civ3::ftol(prefs.main_volume());
		prefs.main_fraction() = static_cast<double>(static_cast<int32_t>(main_volume_setting(c).get())) /
			static_cast<double>(prefs.main_slider().maximum().get());
		prefs.main_slider().form().window().open_at(c, depth, 0);
		preference_slider(c, depth, prefs.music_slider(), prefs, x + 0x104, y + 0x246, 1);
		prefs.music_volume() = static_cast<double>(static_cast<int32_t>(music_volume_setting(c).get()));
		civ3::direct_at<civ3::ui::scroll_bar_set_position>(c, depth, prefs.music_slider(),
			civ3::ftol(prefs.music_volume()));
		prefs.saved_music_volume() = civ3::ftol(prefs.music_volume());
		civ3::direct_at<civ3::engine::sound_mixer_set_volume>(c, depth, the_sound_wave_manager(c), 0,
			static_cast<uint32_t>(civ3::ftol(prefs.music_volume().get() * prefs.main_fraction())));
		prefs.music_slider().form().window().open_at(c, depth, 0);
		preference_slider(c, depth, prefs.effects_slider(), prefs, x + 0x104, y + 0x264, 0);
		prefs.sound_volume() = static_cast<double>(static_cast<int32_t>(sound_volume_setting(c).get()));
		civ3::direct_at<civ3::ui::scroll_bar_set_position>(c, depth, prefs.effects_slider(),
			civ3::ftol(prefs.sound_volume()));
		prefs.saved_effects_volume() = civ3::ftol(prefs.sound_volume());
		civ3::direct_at<civ3::engine::sound_mixer_set_volume>(c, depth, the_sound_wave_manager(c), 1,
			static_cast<uint32_t>(civ3::ftol(prefs.main_fraction().get() * prefs.sound_volume())));
		prefs.effects_slider().form().window().open_at(c, depth, 0);
		prefs.animation_speed() = static_cast<int32_t>(scroll_speed_setting(c).get());
		const civ3::AudioPicker picker = prefs.speed_picker();
		const Picker control = picker.control();
		const int32_t speed = prefs.animation_speed();
		direct_at<ui::picker_add>(c, depth, control, preference_label(c, 0xc4 + static_cast<uint32_t>(speed) * 4, depth), speed);
		for (uint32_t i = 0; i < 3; ++i)
			if (i != static_cast<uint32_t>(prefs.animation_speed().get()))
				direct_at<ui::picker_add>(c, depth, control, preference_label(c, 0xc4 + i * 4, depth), static_cast<int32_t>(i));
		picker.owner() = prefs;
		picker.count() = 3;
		picker.x() = x + 0x2cf;
		picker.y() = y + 0xe0;
		picker.width() = 0x96;
		picker.height() = 100;
		direct_at<ui::picker_create>(c, depth, control, picker.x(), picker.y(), 0x96, 100, prefs.window(), 0);
		const DrawingFont window_font = ui::font_get_at(c, depth, 14, 0, 0);
		civ3::direct_at<civ3::ui::list_part_set_fonts>(c, depth, control.drop().box().base(),
			window_font, civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
		const DrawingFont surface_font = ui::font_get_at(c, depth, 14, 0, 0);
		civ3::direct_at<civ3::engine::surface_set_font>(c, depth, picker.surface(),
			surface_font, civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0),
			civ3::DrawingFont(c, 0));
		civ3::direct_at<civ3::ui::picker_reset>(c, depth, picker.control());
		civ3::direct_at<civ3::ui::window_open>(c, depth, prefs.window(), 0);
		prefs.ok_button().control().form().window().open_at(c, depth, 0);
		prefs.cancel_button().control().form().window().open_at(c, depth, 0);
		civ3::direct_at<civ3::ui::close_popups>(c, depth, false);
		prefs.window().run_at(c, depth, 0, 0, 0);
	}
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
}
CIV3_ADAPTER(preferences_run, civ3::game::preferences_run);

// A slider's new place (slot 0xe4): the effects' (0) and the music's (1)
// volumes, which their mixers take at the main fraction; the main volume's
// (2), as a fraction of its slider's maximum, which both mixers take again;
// the animations' speed (3).
uint32_t civ3::game::preferences_scrolled(rc::Cpu& c, AudioPreferences prefs, uint32_t id, int32_t scroll_position) {
	const double position = scroll_position;
	const auto volume = [&](double a, double b) {
		return static_cast<uint32_t>(civ3::ftol(a * b));
	};
	const auto set_volume = [&](uint32_t kind, uint32_t value) {
		return civ3::direct<civ3::engine::sound_mixer_set_volume>(c, the_sound_wave_manager(c), kind, value);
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
		// The original leaves the copy's low word in eax.
		return static_cast<uint32_t>(std::bit_cast<uint64_t>(position));
	}
	case 3: prefs.animation_speed() = scroll_position; return id;
	default: return id;
	}
}

CIV3_ADAPTER(preferences_scrolled, civ3::game::preferences_scrolled);

// The speed picker's open (its slot 0): the list emptied, the speed set
// first and the other two after it, the picker made as high as its
// surface's picture and 0x39, or that and 0x156 where less, in the dialog
// font, then opened on the speed set with sound 0x27.
uint32_t civ3::game::preferences_speed_open(rc::Cpu& c, const civ3::AudioPicker picker) {
	const Picker control = picker.control();
	const ListBox drop = control.drop().box();
	const ListBoxBase list = drop.base();
	direct<ui::name_list_clear>(c, list.rows());
	list.selected() = 0;
	drop.top() = 0;
	drop.lines() = 0;
	const auto speed = [&] { return static_cast<uint32_t>(picker.owner()->animation_speed().get()); };
	const auto add = [&](uint32_t k) {
		direct<ui::picker_add>(c, control, preference_label(c, 0xc4 + 4 * k), static_cast<int32_t>(k));
	};
	add(speed());
	for (uint32_t k = 0; k < 3; ++k)
		if (k != speed()) add(k);
	const Surface surface = picker.surface();
	const auto picture_height = [&]() -> int32_t {
		const engine::WindowSurface jgl = (*surface.jgl_surface()).as<engine::WindowSurface>();
		return jgl ? static_cast<int32_t>(jgl.height(c)) : 0;
	};
	const int32_t low = picture_height() + 0x39;
	const int32_t high = picture_height() + 0x156;
	const int32_t height = picture_height() + (low < high ? 0x39 : 0x156);
	direct<ui::picker_create>(c, control, picker.x(), picker.y(), picker.width(), static_cast<uint32_t>(height),
		picker.owner()->window(), 0);
	direct<ui::list_part_set_fonts>(c, list, ui::font_get_at(c, 0, 14, 0, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	const DrawingFont absent(c, 0);
	direct<engine::surface_set_font>(c, surface, ui::font_get_at(c, 0, 14, 0, 0), absent, absent, absent);
	civ3::direct<civ3::ui::picker_open>(c, picker.control());
	civ3::direct<civ3::ui::picker_reset>(c, picker.control());
	civ3::direct<civ3::ui::picker_select>(c, picker.control(), static_cast<int32_t>(speed()));
	return civ3::direct<play_sound_effect>(c, 0x27);
}
CIV3_ADAPTER(preferences_speed_open, civ3::game::preferences_speed_open);

// A speed picked (the picker's slot 2): the preferences' speed set and their
// window refreshed where it is another, then sound 0x1b and the picker reset.
uint32_t civ3::game::preferences_speed_picked(rc::Cpu& c, const civ3::AudioPicker picker) {
	const AudioPreferences prefs = *picker.owner();
	const int32_t chosen = picker.control().chosen().get();
	if (chosen != prefs.animation_speed() && chosen != -1) {
		prefs.animation_speed() = chosen;
		prefs.window().refresh(c);
	}
	civ3::direct<play_sound_effect>(c, 0x1b);
	return (civ3::direct<civ3::ui::picker_reset>(c, picker.control()), 0u);
}
CIV3_ADAPTER(preferences_speed_picked, civ3::game::preferences_speed_picked);

uint32_t civ3::game::preferences_command(rc::Cpu& c, const civ3::AudioPreferences prefs, const int32_t command) {
	if (command == 0 || command == -1) {
		prefs.accepted() = command == 0;
		prefs.window().close(c);
	}
	return 0;
}
CIV3_ADAPTER(preferences_command, civ3::game::preferences_command);
uint32_t civ3::game::preferences_key(rc::Cpu& c, const civ3::AudioPreferences prefs, uint32_t, const uint32_t key) {
	if (key == 13 || key == 27) {
		prefs.accepted() = key == 13;
		prefs.window().close(c);
	}
	return 1;
}
CIV3_ADAPTER(preferences_key, civ3::game::preferences_key);


civ3::AudioPreferences civ3::game::preferences_construct(rc::Cpu& c, const civ3::AudioPreferences prefs) {
	civ3::direct<civ3::engine::form_construct>(c, prefs.form());
	civ3::direct<civ3::engine::sprite_construct>(c, prefs.background());
	civ3::direct<civ3::ui::button_construct>(c, prefs.ok_button());
	civ3::direct<civ3::ui::button_construct>(c, prefs.cancel_button());
	civ3::direct<civ3::crt::eh_vector_vb_constructor_iterator>(c, prefs.boxes().ptr(), sizeof(CheckBoxLayout), prefs.boxes().count,
		civ3::code_of<&civ3::ui::check_box_construct>(), civ3::code_of<&civ3::ui::check_box_complete_destruct>());
	civ3::direct<civ3::ui::picker_construct>(c, prefs.speed_picker().control());
	prefs.speed_picker().control().vtable() = CIV3_VTABLE(preferences_picker_vtable);
	civ3::direct<civ3::ui::scroll_bar_construct>(c, prefs.effects_slider());
	civ3::direct<civ3::ui::scroll_bar_construct>(c, prefs.music_slider());
	civ3::direct<civ3::ui::scroll_bar_construct>(c, prefs.main_slider());
	prefs.window().vtable() = CIV3_VTABLE(preferences_vtable);
	prefs.form().surface().vtable() = CIV3_VTABLE(preferences_surface_vtable);
	return prefs;
}
CIV3_ADAPTER(preferences_construct, civ3::game::preferences_construct);
namespace {
void destroy_preference_button(rc::Cpu& c, const civ3::Button& button) {
	const civ3::Form form = button.control().form();
	form.window().vtable() = CIV3_VTABLE(button_vtable);
	form.surface().vtable() = CIV3_VTABLE(button_part_vtable);
	civ3::direct<civ3::engine::button_destruct_members>(c, button);
	civ3::direct<civ3::ui::button_base_destruct>(c, button.as<civ3::Control>());
}
void destroy_preference_slider(rc::Cpu& c, const civ3::ScrollBar& slider, bool whole_first_button) {
	slider.form().window().vtable() = CIV3_VTABLE(scroll_bar_vtable);
	slider.form().surface().vtable() = CIV3_VTABLE(scroll_bar_part_vtable);
	civ3::direct<civ3::ui::scroll_bar_reset>(c, slider);
	destroy_preference_button(c, slider.last());
	if (whole_first_button) civ3::direct<civ3::ui::button_destruct>(c, slider.first());
	else destroy_preference_button(c, slider.first());
	civ3::direct<civ3::engine::form_destruct>(c, slider.as<civ3::Form>());
}
}
uint32_t civ3::game::preferences_destruct(rc::Cpu& c, const civ3::AudioPreferences prefs) {
	prefs.window().vtable() = CIV3_VTABLE(preferences_vtable);
	prefs.form().surface().vtable() = CIV3_VTABLE(preferences_surface_vtable);
	destroy_preference_slider(c, prefs.main_slider(), false);
	destroy_preference_slider(c, prefs.music_slider(), true);
	destroy_preference_slider(c, prefs.effects_slider(), true);
	civ3::direct<civ3::ui::picker_destruct>(c, prefs.speed_picker().control());
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, prefs.boxes().ptr(), sizeof(CheckBoxLayout), prefs.boxes().count,
		civ3::code_of<&civ3::ui::check_box_complete_destruct>());
	destroy_preference_button(c, prefs.cancel_button());
	destroy_preference_button(c, prefs.ok_button());
	prefs.background().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct<civ3::engine::sprite_release>(c, prefs.background());
	return civ3::direct<civ3::engine::form_destruct>(c, prefs.form());
}
CIV3_ADAPTER(preferences_destruct, civ3::game::preferences_destruct);
civ3::AudioPreferences civ3::game::preferences_delete(rc::Cpu& c, AudioPreferences prefs, uint32_t flags) {
	direct<preferences_destruct>(c, prefs);
	if (flags & 1) direct<crt::operator_delete>(c, prefs.ptr());
	return prefs;
}
CIV3_ADAPTER(preferences_delete, civ3::game::preferences_delete);

// The same deleting destructor through the form's surface (slot 0xc).
civ3::AudioPreferences civ3::game::preferences_delete_from_surface(rc::Cpu& c, Surface surface, uint32_t flags) {
	return direct<preferences_delete>(c, AudioPreferences::from_surface(c, surface), flags);
}
CIV3_ADAPTER(preferences_delete_from_surface, civ3::game::preferences_delete_from_surface);

namespace {
void preference_text(rc::Cpu& c, civ3::Surface surface, uint32_t label, int32_t x, int32_t y, bool center = false) {
	const gaddr<const char> text = preference_label(c, label);
	if (!text) return;
	const int32_t n = static_cast<int32_t>(Bytes(c, text).str().size());
	if (center) civ3::direct<civ3::engine::surface_draw_text_centered_at>(c, surface, text, x, y, n);
	else civ3::direct<civ3::engine::surface_draw_text>(c, surface, text, x, y, n);
}
void preference_font(rc::Cpu& c, civ3::Surface surface, int32_t size) {
	const civ3::DrawingFont font = civ3::ui::font_get_at(c, 0, size, 0, 0);
	const civ3::DrawingFont absent(c, 0);
	civ3::direct<civ3::engine::surface_set_font>(c, surface, font, absent, absent, absent);
}
}

uint32_t civ3::game::preferences_paint(rc::Cpu& c, const civ3::AudioPreferences prefs) {
	const int32_t x = (static_cast<int32_t>(civ3::the_scenario(c).screen_width().get()) - prefs.background().width().get()) / 2;
	const int32_t y = (static_cast<int32_t>(civ3::the_scenario(c).screen_height().get()) - prefs.background().height().get()) / 2;
	const Surface surface = prefs.form().surface();
	civ3::direct<civ3::engine::sprite_draw>(c, prefs.background(), surface,
		static_cast<uint32_t>(x), static_cast<uint32_t>(y), civ3::Palette(c, 0));
	// Black: the original asks jgl's IsRGB565 (slot 0xb4) first and doesn't
	// use the answer.
	civ3::direct<civ3::engine::surface_set_style0>(c, surface, 0x80000000u, 0xffffffffu, 2, 2);
	preference_font(c, surface, 24);
	preference_text(c, surface, 0xb88, x + 0x200, y + 0x1e, true);
	preference_font(c, surface, 20);
	preference_text(c, surface, 0xb8c, x + 0x64, y + 0x73);
	preference_text(c, surface, 0xb90, x + 0x64, y + 0x13d);
	preference_text(c, surface, 0xb94, x + 0x64, y + 0x20d);
	preference_font(c, surface, 14);
	const ::civ3::JglSurface canvas = *prefs.speed_picker().surface().jgl_surface();
	const uint32_t width = canvas ? canvas.width(c) : 0;
	const gaddr<const char> animation_speed = preference_label(c, 0xafc);
	if (animation_speed) civ3::direct<civ3::engine::surface_draw_text_centered>(c, surface,
		animation_speed, static_cast<uint32_t>(x + 0x2cf), static_cast<uint32_t>(y + 0xd0), width,
		static_cast<int32_t>(Bytes(c, animation_speed).str().size()));
	for (uint32_t i = 0; i < 33; ++i) {
		preference_text(c, surface, 0xb00 + i * 4, x + preference_box_x.get()[i] + 20,
			y + preference_box_y.get()[i]);
		prefs.box(i).window().window().refresh(c);
	}
	prefs.effects_slider().form().window().refresh(c);
	prefs.music_slider().form().window().refresh(c);
	return prefs.main_slider().form().window().refresh(c);
}
CIV3_ADAPTER(preferences_paint, civ3::game::preferences_paint);
