// Music selection and interface sounds.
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
#include "civ3/override.h"

#include <bit>
#include <cstring>
#include <string>

CIV3_HAND_WRITTEN(sound_play);
CIV3_HAND_WRITTEN(sound_mixer_set_volume);
CIV3_HAND_WRITTEN(sound_mixer_remove);
CIV3_HAND_WRITTEN(sound_object_delete);
CIV3_HAND_WRITTEN(sound_proxy_stop);
CIV3_HAND_WRITTEN(sound_wave_unload);
CIV3_HAND_WRITTEN(sound_playlist_clear);
CIV3_HAND_WRITTEN(sound_mixer_disable);
CIV3_HAND_WRITTEN(sound_mixer_enable);
CIV3_HAND_WRITTEN(sound_mixer_pause);
CIV3_HAND_WRITTEN(sound_mixer_unpause);
CIV3_HAND_WRITTEN(sound_mixer_disabled);
CIV3_HAND_WRITTEN(sound_mixer_add);
CIV3_HAND_WRITTEN(sound_object_create);
CIV3_HAND_WRITTEN(sound_playlist_add);
CIV3_HAND_WRITTEN(sound_wave_open);
CIV3_HAND_WRITTEN(sound_stream_set_volume);
CIV3_HAND_WRITTEN(sound_is_playing);
CIV3_HAND_WRITTEN(sound_wave_deferred_load);
CIV3_HAND_WRITTEN(sound_set_frequency);
CIV3_HAND_WRITTEN(sound_set_pitch);
CIV3_HAND_WRITTEN(string_strip_newline);
CIV3_HAND_WRITTEN(string_trim);
CIV3_HAND_WRITTEN(map_music_custom);
CIV3_HAND_WRITTEN(main_menu_music);
CIV3_HAND_WRITTEN(interface_sound_load);
CIV3_HAND_WRITTEN(preferences_music);
CIV3_HAND_WRITTEN(preferences_effects);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(picker_select);
CIV3_HAND_WRITTEN(picker_open);
CIV3_HAND_WRITTEN(name_list_clear);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(check_box_reset);
CIV3_HAND_WRITTEN(scroll_bar_set_position);
CIV3_HAND_WRITTEN(sound_mixer_enable);
CIV3_HAND_WRITTEN(prefs_write_setup);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(tutorial_set_on);
CIV3_HAND_WRITTEN(window_close);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(scroll_bar_reset);
CIV3_HAND_WRITTEN(advisor_close);
CIV3_HAND_WRITTEN(check_box_set_checked);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_HAND_WRITTEN(initialize_map_music);

namespace {
namespace g = civ3::globals;
uint32_t rd(const rc::Cpu& c, uint32_t at) { return rc::rd32(c.mem, at); }
void wr(rc::Cpu& c, uint32_t at, uint32_t value) { rc::wr32(c.mem, at, value); }
struct AudioScratch {
	rc::Cpu& cpu;
	uint32_t saved;
	explicit AudioScratch(rc::Cpu& c, uint32_t size) : cpu(c), saved(c.esp) { c.esp -= size; }
	~AudioScratch() { cpu.esp = saved; }
};
void set_text(rc::Cpu& c, uint32_t at, const std::string& text) {
	civ3::guest_copy(c, at, text.c_str(), text.size() + 1);
}
uint32_t resolve_sound(rc::Cpu& c, uint32_t name, bool fatal) {
	return civ3::direct<civ3::paths::scenario_resolve>(c, civ3::the_scenario(c),
		civ3::gaddr<const char>{name}, fatal).addr;
}
void stop_map_music(rc::Cpu& c) {
	const uint32_t music = rd(c, g::map_music);
	if (music) {
		civ3::call_method(c, civ3_sound_mixer_remove, g::sound_wave_manager, {music});
		civ3::call_method(c, civ3_sound_playlist_clear, music);
		civ3::call(c, civ3_sound_object_delete, {music});
	}
	wr(c, g::map_music, 0);
}
}

CIV3_CDECL(map_music_custom) {
	const bool cd = static_cast<uint8_t>(A(0)) != 0;
	const uint32_t prefix = A(1);
	const AudioScratch scratch(c, 0x210);
	const uint32_t line = scratch.saved - 0x208, path = scratch.saved - 0x104;
	rc::wr8(c.mem, line, 0);
	rc::wr8(c.mem, path, 0);
	const uint32_t file = resolve_sound(c, g::str_music_list, false);
	if (civ3::direct<civ3::crt::_access>(c, civ3::gaddr<const char>{file}, 4) == -1) return 0;
	const civ3::gaddr<civ3::CrtFile> stream = civ3::direct<civ3::crt::fopen>(c,
		civ3::gaddr<const char>{file}, civ3::gaddr<const char>{g::str_read});
	if (stream.addr) {
		const civ3::CrtFile input(c, stream.addr);
		while (!(input.flag().get() & civ3::CrtFile::eof)) {
			if (!civ3::direct<civ3::crt::fgets>(c, civ3::gaddr<char>{line}, 0x104, stream).addr) continue;
			civ3::call(c, civ3_string_strip_newline, {line});
			civ3::call(c, civ3_string_trim, {line});
			if (!rc::rd8(c.mem, line)) continue;
			wr(c, g::map_music_custom_tracks, rd(c, g::map_music_custom_tracks) + 1);
			set_text(c, path, std::string(prefix ? civ3::ptr(c, prefix) : "") + "sounds\\build\\" + civ3::ptr(c, line));
			const uint32_t track = cd ? path : resolve_sound(c, path, true);
			civ3::call_method(c, civ3_sound_playlist_add, rd(c, g::map_music), {track});
		}
	}
	// The original leaves this stream open, including its successful path.
	return 1;
}

CIV3_CDECL(initialize_map_music) {
	const uint32_t player = A(0), era = A(1);
	const bool introduction = static_cast<uint8_t>(A(2)) != 0;
	rc::wr8(c.mem, g::map_music_changed, 0);
	wr(c, g::map_music_custom_tracks, 0);
	wr(c, g::map_music_custom_previous, 0);
	wr(c, g::map_music_poll_count, 0);
	civ3::direct<civ3::install::min_install>(c);
	uint32_t result = 0;
	const uint32_t old = rd(c, g::map_music);
	if (old) {
		civ3::call_method(c, civ3_sound_mixer_remove, g::sound_wave_manager, {old});
		wr(c, g::map_music_previous, old);
		result = civ3::call_virtual(c, old, 0x28);
		wr(c, g::map_music_previous_track, 0xffffffffu);
		wr(c, g::map_music, 0);
	}
	if (!(civ3::the_game(c).preferences().get() & 8)) return result;
	result = civ3::call(c, civ3_sound_object_create, {g::map_music, 0, 8});
	if (result) return result;
	if (rd(c, g::map_music_era) == 0xffffffffu) rc::wr8(c.mem, g::map_music_scenario, 0);
	wr(c, g::map_music_era, era);
	const bool custom = rc::rd8(c.mem, g::game_setup_unknown_1a72) &&
		std::strcmp(civ3::ptr(c, g::map_music_scenario), civ3::ptr(c, g::scenario_title)) &&
		static_cast<uint8_t>(civ3::call(c, civ3_map_music_custom, {0, 0}));
	if (custom) wr(c, g::map_music_track_count, 0);
	else {
		const civ3::Scenario scenario = civ3::the_scenario(c);
		const int32_t race = civ3::player(c, player).race();
		const int32_t culture = scenario.civilizations()[static_cast<uint32_t>(race)].culture_group();
		const bool fantasy = rc::rd32(c.mem, g::scenario_fantasy) == 1;
		const civ3::MusicTrack own(c, (fantasy ? g::map_music_fantasy_names : g::map_music_names + era * 5 * sizeof(civ3::MusicTrackLayout)) +
			static_cast<uint32_t>(culture) * sizeof(civ3::MusicTrackLayout));
		const int32_t introductions = introduction && !fantasy ? own.introduction_count().get() : 0;
		wr(c, g::map_music_track_count, static_cast<uint32_t>(introductions));
		const AudioScratch scratch(c, 0x124);
		const uint32_t path = scratch.saved - 0x104;
		const std::string own_name = std::string("sounds\\build\\") + civ3::ptr(c, own.name().addr);
		for (int32_t i = 0; i < introductions; ++i) {
			set_text(c, path, own_name + static_cast<char>('a' + i) + ".wav");
			const uint32_t file = resolve_sound(c, path, true);
			civ3::call_method(c, civ3_sound_playlist_add, rd(c, g::map_music), {file});
		}
		uint32_t order = 0;
		while (order < 5 && static_cast<int32_t>(rd(c, g::map_music_culture_order + (era * 5 + order) * 4)) != culture) ++order;
		for (uint32_t i = 0; i < 5; ++i) {
			const uint32_t next = rd(c, g::map_music_culture_order + (era * 5 + order) * 4);
			const civ3::MusicTrack track(c, (fantasy ? g::map_music_fantasy_names : g::map_music_names + era * 5 * sizeof(civ3::MusicTrackLayout)) +
				next * sizeof(civ3::MusicTrackLayout));
			set_text(c, path, std::string("sounds\\build\\") + civ3::ptr(c, track.name().addr) + "Full.mp3");
			const uint32_t file = resolve_sound(c, path, true);
			civ3::call_method(c, civ3_sound_playlist_add, rd(c, g::map_music), {file});
			order = (order + 1) % 5;
		}
	}
	const uint32_t music = rd(c, g::map_music);
	if (music) {
		civ3::call_virtual(c, music, 0x84, {0});
		result = civ3::call_method(c, civ3_sound_mixer_add, g::sound_wave_manager, {0, music});
	}
	wr(c, g::map_music_previous_track, 0xffffffffu);
	return result;
}

CIV3_CDECL(play_sound_effect) {
	return civ3::call_method(c, civ3_sound_play, g::interface_sounds + A(0) * sizeof(civ3::SoundProxyLayout));
}
CIV3_CDECL(main_menu_music) {
	const int32_t main = civ3::direct<civ3::prefs::read_int>(c, civ3::gaddr<const char>(g::str_main_volume), 127, 0);
	const double fraction = rc::fop(c, static_cast<double>(main), 1.0 / 127.0, '*');
	const int32_t music = civ3::direct<civ3::prefs::read_int>(c, civ3::gaddr<const char>(g::str_music_volume), 127, 0);
	const uint32_t music_volume = static_cast<uint32_t>(rc::fist_trunc<int64_t>(c, rc::fop(c, static_cast<double>(music), fraction, '*')));
	civ3::call_method(c, civ3_sound_mixer_set_volume, g::sound_wave_manager, {0, music_volume});
	const int32_t effects = civ3::direct<civ3::prefs::read_int>(c, civ3::gaddr<const char>(g::str_sfx_volume), 127, 0);
	const uint32_t sound_volume = static_cast<uint32_t>(rc::fist_trunc<int64_t>(c, rc::fop(c, static_cast<double>(effects), fraction, '*')));
	return civ3::call_method(c, civ3_sound_mixer_set_volume, g::sound_wave_manager, {1, sound_volume});
}
CIV3_CDECL(map_music_stop) { stop_map_music(c); return 0; }
CIV3_CDECL(game_cleanup) {
	civ3::call_method(c, civ3_sound_proxy_stop, g::menu_music);
	stop_map_music(c);
	civ3::call_method(c, civ3_sound_wave_unload, g::diplomacy_music);
	return civ3::call_method(c, civ3_sound_proxy_stop, g::credits_music);
}

CIV3_CDECL(advisor_close) {
	const uint32_t music = rd(c, g::map_music);
	if (!music) return 0;
	const uint32_t previous = rd(c, g::map_music_previous);
	if (previous && !civ3::call_virtual(c, previous, 0x5c)) {
		civ3::call_method(c, civ3_sound_mixer_remove, g::sound_wave_manager, {previous});
		civ3::call_method(c, civ3_sound_playlist_clear, previous);
		civ3::call(c, civ3_sound_object_delete, {previous});
		wr(c, g::map_music_previous, 0);
	}
	int32_t track = static_cast<int32_t>(rd(c, g::map_music_previous_track));
	if (track == -1 && !rc::rd8(c.mem, g::map_music_changed)) {
		wr(c, g::map_music_previous_track, 0);
		return civ3::call_virtual(c, music, 0x1c);
	}
	const int32_t custom = static_cast<int32_t>(rd(c, g::map_music_custom_tracks));
	const int32_t intro = static_cast<int32_t>(rd(c, g::map_music_track_count));
	if (custom < 1) {
		const int32_t next = track + 1 == intro + 5 ? intro : track + 1;
		if (civ3::call_virtual(c, music, 0x84, {static_cast<uint32_t>(next)})) return 0;
	} else {
		const uint32_t next = rd(c, g::map_music_custom_previous);
		if (civ3::call_virtual(c, music, 0x84, {next})) return 0;
		wr(c, g::map_music_custom_previous, next + 1 == static_cast<uint32_t>(custom) ? 0 : next + 1);
	}
	if (custom < 1) {
		if (track + 1 < intro + 5) wr(c, g::map_music_previous_track, static_cast<uint32_t>(track + 1));
		else {
			track = intro - 1;
			wr(c, g::map_music_previous_track, static_cast<uint32_t>(track));
			rc::wr8(c.mem, g::map_music_changed, track == -1);
		}
	}
	return 0;
}
CIV3_CDECL(sound_stop) {
	const uint32_t music = rd(c, g::map_music);
	if (!music || static_cast<uint8_t>(civ3::call_virtual(c, music, 0x88))) return 0;
	if (static_cast<int32_t>(rd(c, g::map_music_custom_tracks)) < 1) {
		const int32_t count = static_cast<int32_t>(rd(c, g::map_music_track_count));
		if (count <= static_cast<int32_t>(rd(c, g::map_music_previous_track)) && count > 0)
			return civ3::call(c, civ3_advisor_close);
	} else {
		const uint32_t polls = rd(c, g::map_music_poll_count) + 1;
		wr(c, g::map_music_poll_count, polls);
		if (static_cast<int32_t>(polls) > 9) {
			wr(c, g::map_music_poll_count, 0);
			return civ3::call(c, civ3_advisor_close);
		}
	}
	return 0;
}

CIV3_CDECL(interface_sound_load) {
	for (uint32_t i = 0; i < 63; ++i) {
		const uint32_t sound = g::interface_sounds + i * sizeof(civ3::SoundProxyLayout);
		civ3::call_method(c, civ3_sound_mixer_remove, g::sound_wave_manager, {sound});
		civ3::call_method(c, civ3_sound_wave_unload, sound);
	}
	const uint32_t volume = rd(c, g::sound_volume);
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
		const uint32_t sound = g::interface_sounds + file.sound * sizeof(civ3::SoundProxyLayout);
		const uint32_t path = resolve_sound(c, g::interface_sound_filenames + file.filename, true);
		civ3::call_method(c, civ3_sound_wave_open, sound, {path, 0});
		civ3::call_method(c, civ3_sound_stream_set_volume, sound, {volume});
		// The original cross-registers the two added voices. Keep the
		// channel membership order even though their loading order differs.
		const uint32_t registered = file.sound == 55 ? 47 : file.sound == 47 ? 55 : file.sound;
		civ3::call_method(c, civ3_sound_mixer_add, g::sound_wave_manager,
			{1, g::interface_sounds + registered * static_cast<uint32_t>(sizeof(civ3::SoundProxyLayout))});
	}
	return 0;
}

namespace {
uint32_t unit_sound(rc::Cpu&, uint32_t index) {
	return g::unit_sounds + index * sizeof(civ3::SoundProxyLayout);
}
uint32_t play_unit_sound(rc::Cpu& c, uint32_t index) {
	if (!(civ3::the_game(c).preferences().get() & 4)) return 0;
	if (civ3::call_method(c, civ3_sound_is_playing, unit_sound(c, rd(c, g::current_unit_sound)))) return 0;
	wr(c, g::current_unit_sound, index);
	const uint32_t sound = unit_sound(c, index);
	civ3::call_method(c, civ3_sound_wave_deferred_load, sound);
	civ3::call_method(c, civ3_sound_set_frequency, sound, {0});
	return civ3::call_method(c, civ3_sound_play, sound);
}
}
CIV3_CDECL(play_city_sound) { return play_unit_sound(c, A(0)); }
CIV3_CDECL(unit_sound_event) {
	const uint32_t event = A(0);
	if (!event) return 0;
	const civ3::AudioEvent item(c, event);
	const int32_t index = item.sound();
	if (index < 0 || index >= 5 || !item.enabled()) return 0;
	return play_unit_sound(c, static_cast<uint32_t>(index));
}
CIV3_CDECL(ok_click_sound_play) {
	int32_t pitch = static_cast<int32_t>(rd(c, g::ok_click_pitch));
	civ3::call_method(c, civ3_sound_set_pitch, g::ok_click_sound, {static_cast<uint32_t>(pitch)});
	const uint32_t result = civ3::call_method(c, civ3_sound_play, g::ok_click_sound);
	pitch += pitch >= 0 ? -300 : 200;
	if (pitch <= -1200 || pitch >= 1200) pitch = 0;
	wr(c, g::ok_click_pitch, static_cast<uint32_t>(pitch));
	return result;
}
CIV3_CDECL(button_hover_sound_play) { return civ3::call_method(c, civ3_sound_play, g::button_hover_sound); }

CIV3_CDECL(sound_set_up) {
	wr(c, g::popup_choices_hook, civ3::entries::unit_sound_event);
	civ3::copy_forward(c, g::popup_choices_shown, g::sound_event_defaults, 0x118);
	wr(c, g::engine_after_key_hook, civ3::entries::debug_trace);
	wr(c, g::ok_click_hook, civ3::entries::ok_click_sound_play);
	wr(c, g::button_hover_hook, civ3::entries::button_hover_sound_play);
	civ3::call(c, civ3_main_menu_music);
	civ3::call(c, civ3_interface_sound_load);
	const uint32_t menu = resolve_sound(c, rd(c, g::menu_music_filename), true);
	civ3::call_method(c, civ3_sound_wave_open, g::menu_music, {menu, 0x506});
	civ3::call_method(c, civ3_sound_mixer_add, g::sound_wave_manager, {0, g::menu_music});
	const uint32_t credits = resolve_sound(c, g::credits_music_filename, true);
	civ3::call_method(c, civ3_sound_wave_open, g::credits_music, {credits, 0x506});
	civ3::call_method(c, civ3_sound_mixer_add, g::sound_wave_manager, {0, g::credits_music});
	const uint32_t preferences = civ3::the_game(c).preferences();
	if (!(preferences & 4)) civ3::call_method(c, civ3_sound_mixer_disable, g::sound_wave_manager, {1});
	if (!(preferences & 8)) civ3::SoundDevice(c, g::sound_wave_manager).channel(0).enabled() = 0;
	const civ3::WindowHookDefaults hooks(c, g::window_hook_defaults);
	hooks.hook4() = hooks.opened_hook() = hooks.closed_hook() = hooks.hook8() = 0;
	for (uint32_t i = 0; i < 34; ++i)
		if (i != 14) hooks.event_hooks()[i] = 0;
	return 0;
}

namespace {
void set_check(rc::Cpu& c, const civ3::PreferenceCheckBox& box, uint32_t checked) {
	civ3::call_method(c, civ3_check_box_set_checked, box.addr, {checked});
}
void refresh_check(rc::Cpu& c, const civ3::PreferenceCheckBox& box) {
	civ3::call_virtual(c, box.window().addr, 0x124);
}
uint32_t preference_volume(rc::Cpu& c, uint32_t setting, const civ3::AudioPreferences& prefs) {
	const double value = rc::fop(c, static_cast<double>(static_cast<int32_t>(rd(c, setting))), prefs.main_fraction(), '*');
	return static_cast<uint32_t>(rc::fist_trunc<int64_t>(c, value));
}
}
CIV3_THISCALL(preferences_effects, 2) {
	const civ3::AudioPreferences prefs(c, c.ecx);
	const uint32_t enabled = A(0);
	const bool update_all = static_cast<uint8_t>(A(1)) != 0;
	if (update_all) civ3::call_method(c, civ3_window_set_cursor, prefs.addr, {0x7f02});
	const civ3::Game game = civ3::the_game(c);
	if (enabled) {
		game.preferences() |= 4;
		if (civ3::call_method(c, civ3_sound_mixer_disabled, g::sound_wave_manager, {1}) & 0xff)
			civ3::call_method(c, civ3_sound_mixer_enable, g::sound_wave_manager, {1});
		civ3::call_method(c, civ3_sound_mixer_unpause, g::sound_wave_manager, {1});
		civ3::call_method(c, civ3_sound_mixer_set_volume, g::sound_wave_manager,
		                  {1, preference_volume(c, g::sound_volume, prefs)});
	} else {
		game.preferences() &= ~4u;
		civ3::call_method(c, civ3_sound_mixer_pause, g::sound_wave_manager, {1});
	}
	set_check(c, prefs.effects_box(), enabled);
	prefs.effects() = enabled != 0;
	refresh_check(c, prefs.effects_box());
	if (update_all) {
		set_check(c, prefs.all_box(), enabled && prefs.music_box().checked());
		prefs.all() = enabled && prefs.music_box().checked();
		refresh_check(c, prefs.all_box());
		civ3::call_method(c, civ3_window_set_cursor, prefs.addr, {0x7f00});
	}
	return 0;
}
CIV3_THISCALL(preferences_music, 2) {
	const civ3::AudioPreferences prefs(c, c.ecx);
	const uint32_t enabled = A(0);
	const bool update_all = static_cast<uint8_t>(A(1)) != 0;
	if (update_all) civ3::call_method(c, civ3_window_set_cursor, prefs.addr, {0x7f02});
	const civ3::Game game = civ3::the_game(c);
	if (enabled) {
		game.preferences() |= 8;
		civ3::call_method(c, civ3_sound_mixer_enable, g::sound_wave_manager, {0});
		civ3::call_method(c, civ3_sound_mixer_set_volume, g::sound_wave_manager,
		                  {0, preference_volume(c, g::music_volume, prefs)});
		if (rc::rd8(c.mem, g::main_menu_shown)) civ3::call_method(c, civ3_sound_play, g::menu_music);
		else {
			if (!rd(c, g::map_music)) {
				const uint32_t player = rd(c, g::screen_player);
				civ3::call(c, civ3_initialize_map_music,
				           {player, static_cast<uint32_t>(civ3::player(c, player).era().get()), 1});
			}
			const uint32_t music = rd(c, g::map_music);
			if (music) civ3::call_virtual(c, music, 0x1c);
		}
	} else {
		game.preferences() &= ~8u;
		civ3::call_method(c, civ3_sound_mixer_disable, g::sound_wave_manager, {0});
	}
	set_check(c, prefs.music_box(), enabled);
	prefs.music() = enabled != 0;
	refresh_check(c, prefs.music_box());
	if (update_all) {
		set_check(c, prefs.all_box(), enabled && prefs.effects_box().checked());
		prefs.all() = enabled && prefs.effects_box().checked();
		refresh_check(c, prefs.all_box());
		civ3::call_method(c, civ3_window_set_cursor, prefs.addr, {0x7f00});
	}
	return 0;
}

CIV3_THISCALL(preferences_poll, 0) {
	const civ3::AudioPreferences prefs(c, c.ecx);
	civ3::direct<civ3::net::poll>(c);
	if (!civ3::call_method(c, civ3_window_shown, prefs.addr)) return 1;
	const bool all = prefs.all_box().checked();
	if (all != static_cast<bool>(prefs.all())) {
		civ3::call_method(c, civ3_window_set_cursor, prefs.addr, {0x7f02});
		if (prefs.music_box().checked() != all)
			civ3::call_method(c, civ3_preferences_music, prefs.addr, {all, 0});
		if (prefs.effects_box().checked() != all)
			civ3::call_method(c, civ3_preferences_effects, prefs.addr, {all, 0});
		prefs.all() = prefs.all_box().checked();
		civ3::call_method(c, civ3_window_set_cursor, prefs.addr, {0x7f00});
		return 1;
	}
	const bool effects = prefs.effects_box().checked();
	if (effects != static_cast<bool>(prefs.effects()))
		civ3::call_method(c, civ3_preferences_effects, prefs.addr, {effects, 1});
	const bool music = prefs.music_box().checked();
	if (music != static_cast<bool>(prefs.music()))
		civ3::call_method(c, civ3_preferences_music, prefs.addr, {music, 1});
	return 1;
}

CIV3_THISCALL(preferences_close, 0) {
	const civ3::AudioPreferences prefs(c, c.ecx);
	const bool shown = civ3::call_method(c, civ3_window_shown, prefs.addr) != 0;
	civ3::call_method(c, civ3_window_close, prefs.addr);
	if (!shown) return 0;
	civ3::call(c, civ3_play_sound_effect, {!prefs.accepted()});
	if (prefs.accepted()) {
		const civ3::Game game = civ3::the_game(c);
		for (uint32_t i = 0; i < 33; ++i) {
			const uint32_t flag = rd(c, g::preference_flags + i * 4);
			if (static_cast<int32_t>(flag) > 0 && !(flag & (flag - 1))) {
				const bool checked = prefs.box(i).checked();
				if (checked) game.preferences() |= flag;
				else game.preferences() &= ~flag;
				if (static_cast<uint8_t>(civ3::call(c, civ3_is_multiplayer)) && flag == 0x20000 &&
				    rc::rd8(c.mem, g::mp_running))
					civ3::direct<civ3::net::send_preferences>(c, civ3::the_mp_object(c), rd(c, g::screen_player),
					                                          checked);
			} else if (flag == 0xfffffffeu)
				civ3::call_method(c, civ3_tutorial_set_on, g::tutorial, {prefs.box(i).checked()});
		}
		wr(c, g::scroll_speed, static_cast<uint32_t>(prefs.animation_speed().get()));
		const int32_t main = static_cast<int32_t>(rc::fist_trunc<int64_t>(c, prefs.main_volume()));
		prefs.saved_main_volume() = main;
		prefs.saved_effects_volume() = static_cast<int32_t>(rc::fist_trunc<int64_t>(c, prefs.sound_volume()));
		prefs.saved_music_volume() = static_cast<int32_t>(rc::fist_trunc<int64_t>(c, prefs.music_volume()));
		wr(c, g::main_volume, static_cast<uint32_t>(main));
		wr(c, g::music_volume, static_cast<uint32_t>(rc::fist_trunc<int64_t>(c, prefs.music_volume())));
		wr(c, g::sound_volume, static_cast<uint32_t>(rc::fist_trunc<int64_t>(c, prefs.sound_volume())));
		civ3::call(c, civ3_prefs_write_setup);
	} else {
		prefs.animation_speed() = static_cast<int32_t>(rd(c, g::scroll_speed));
		const double main = static_cast<double>(static_cast<int32_t>(rd(c, g::main_volume)));
		prefs.main_volume() = main;
		civ3::call_method(c, civ3_scroll_bar_set_position, prefs.main_slider().addr,
			{static_cast<uint32_t>(rc::fist_trunc<int64_t>(c, main))});
		const int32_t effects = prefs.saved_effects_volume();
		prefs.sound_volume() = static_cast<double>(effects);
		civ3::call_method(c, civ3_scroll_bar_set_position, prefs.effects_slider().addr, {static_cast<uint32_t>(effects)});
		const double effect_volume = rc::fop(c, static_cast<double>(effects), prefs.main_fraction(), '*');
		civ3::call_method(c, civ3_sound_mixer_set_volume, g::sound_wave_manager,
			{1, static_cast<uint32_t>(rc::fist_trunc<int64_t>(c, effect_volume))});
		prefs.music_volume() = static_cast<double>(static_cast<int32_t>(rd(c, g::music_volume)));
		const int32_t music = prefs.saved_music_volume();
		civ3::call_method(c, civ3_scroll_bar_set_position, prefs.music_slider().addr, {static_cast<uint32_t>(music)});
		const double music_volume = rc::fop(c, static_cast<double>(music), prefs.main_fraction(), '*');
		civ3::call_method(c, civ3_sound_mixer_set_volume, g::sound_wave_manager,
			{0, static_cast<uint32_t>(rc::fist_trunc<int64_t>(c, music_volume))});
		const bool old_effects = prefs.old_effects();
		if (old_effects != prefs.effects_box().checked()) {
			civ3::call_method(c, old_effects ? civ3_sound_mixer_enable : civ3_sound_mixer_disable, g::sound_wave_manager, {1});
			civ3::call_method(c, civ3_preferences_effects, prefs.addr, {old_effects, 1});
		}
		const bool old_music = prefs.old_music();
		if (old_music != prefs.music_box().checked())
			civ3::call_method(c, civ3_preferences_music, prefs.addr, {old_music, 1});
	}
	civ3::call_method(c, civ3_sprite_release, prefs.background().addr);
	for (uint32_t i = 0; i < 33; ++i) civ3::call_method(c, civ3_check_box_reset, prefs.box(i).addr);
	civ3::call_virtual(c, prefs.ok_button().addr, 0x170);
	civ3::call_virtual(c, prefs.cancel_button().addr, 0x170);
	civ3::call_method(c, civ3_scroll_bar_reset, prefs.main_slider().addr);
	civ3::call_method(c, civ3_scroll_bar_reset, prefs.effects_slider().addr);
	civ3::call_method(c, civ3_scroll_bar_reset, prefs.music_slider().addr);
	return civ3::call_method(c, civ3_form_reset, prefs.addr);
}

CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(check_box_set_text);
CIV3_HAND_WRITTEN(window_set_rect);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(window_set_bounds);
CIV3_HAND_WRITTEN(button_create);
CIV3_HAND_WRITTEN(button_set_tooltip);
CIV3_HAND_WRITTEN(scroll_bar_defaults_large);
CIV3_HAND_WRITTEN(scroll_bar_create);
CIV3_HAND_WRITTEN(scroll_bar_set_range);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(picker_add);
CIV3_HAND_WRITTEN(picker_create);
CIV3_HAND_WRITTEN(picker_reset);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(window_set_font);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(window_open);
CIV3_HAND_WRITTEN(close_popups);

namespace {
uint32_t preference_label(rc::Cpu& c, uint32_t offset) {
	return civ3::call_method(c, civ3_text_buffer_check_ptr, g::text_buffer,
		{rd(c, rd(c, g::text_labels) + offset)});
}
void preference_button(rc::Cpu& c, const civ3::Button& button, uint32_t sprites, int32_t id,
                       int32_t x, int32_t y, uint32_t parent, uint32_t label) {
	const civ3::Sprite image(c, sprites);
	civ3::call_method(c, civ3_button_create, button.addr, {0, static_cast<uint32_t>(id),
		static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(image.width().get()),
		static_cast<uint32_t>(image.height().get()), parent, 0});
	for (uint32_t i = 0; i < 3; ++i) button.images()[i] = sprites + i * sizeof(civ3::SpriteLayout);
	civ3::call_method(c, civ3_button_set_tooltip, button.addr, {preference_label(c, label)});
	button.unknown_630() = 0;
	civ3::call_virtual(c, button.addr, 8);
}
void preference_slider(rc::Cpu& c, const civ3::ScrollBar& slider, const civ3::AudioPreferences& prefs,
                       int32_t x, int32_t y, uint32_t id) {
	civ3::call_method(c, civ3_scroll_bar_create, slider.addr,
		{static_cast<uint32_t>(x), static_cast<uint32_t>(y), 0x196, 0x14, prefs.addr, id, 0});
	slider.colors()[1] = g::slider_track_sprite;
	civ3::call_method(c, civ3_scroll_bar_set_range, slider.addr, {0, 127});
}
}
// The preferences screen made from the game's flags and volumes and run
// until it closes (slot 0x110).
CIV3_THISCALL(preferences_run, 0) {
	const civ3::AudioPreferences prefs(c, c.ecx);
	const AudioScratch scratch(c, 0x300);
	const uint32_t temp = scratch.saved - 0x2c4;
	civ3::call_method(c, civ3_surface_construct, temp);
	civ3::call_method(c, civ3_surface_init, temp, {rd(c, g::screen_width), rd(c, g::screen_height), 0, 1, 0, 0});
	const uint32_t file = resolve_sound(c, g::str_preferences_background, true);
	civ3::call_method(c, civ3_pcx_read, temp, {file, 0, 0, 0x100, 1});
	const civ3::Surface surface(c, temp);
	const uint32_t canvas = surface.jgl_surface();
	const uint32_t height = canvas ? civ3::call_virtual(c, canvas, 0xdc) : 0;
	const uint32_t current_canvas = surface.jgl_surface();
	const uint32_t width = current_canvas ? civ3::call_virtual(c, current_canvas, 0xd8) : 0;
	civ3::call_method(c, civ3_sprite_copy_surface, prefs.background().addr, {temp, 0, 0, width, height, 1, 1});
	civ3::call_method(c, civ3_surface_release, temp);
	const uint32_t flags = civ3::the_game(c).preferences();
	prefs.all() = (flags & 12) == 12;
	prefs.effects() = prefs.old_effects() = (flags & 4) != 0;
	prefs.music() = prefs.old_music() = (flags & 8) != 0;
	prefs.accepted() = 0;
	const int32_t x = (static_cast<int32_t>(rd(c, g::screen_width)) - prefs.background().width().get()) / 2;
	const int32_t y = (static_cast<int32_t>(rd(c, g::screen_height)) - prefs.background().height().get()) / 2;
	const civ3::UiRect rect(c, scratch.saved - 0x2d4);
	rect.left() = rect.top() = 0;
	rect.right() = static_cast<int32_t>(rd(c, g::screen_width));
	rect.bottom() = static_cast<int32_t>(rd(c, g::screen_height));
	if (!civ3::call_method(c, civ3_window_set_rect, prefs.addr, {rect.addr, 0, 0, 0, 0, 0})) {
		// Black: the original asks jgl's IsRGB565 (slot 0xb4) first and
		// doesn't use the answer.
		civ3::call_method(c, civ3_form_clear, prefs.addr, {0x80000000u});
		const civ3::Sprite checkbox_image(c, g::check_box_sprites);
		for (uint32_t i = 0; i < 33; ++i) {
			const civ3::PreferenceCheckBox box = prefs.box(i);
			const int32_t bx = x + static_cast<int32_t>(rd(c, g::preference_box_x + i * 4));
			const int32_t by = y + static_cast<int32_t>(rd(c, g::preference_box_y + i * 4));
			civ3::call_method(c, civ3_check_box_reset, box.addr);
			civ3::call_method(c, civ3_window_set_bounds, box.button().addr,
				{static_cast<uint32_t>(bx - 2), static_cast<uint32_t>(by - 3),
				 static_cast<uint32_t>(checkbox_image.width().get()), static_cast<uint32_t>(checkbox_image.height().get()), 0});
			const uint32_t bit = rd(c, g::preference_flags + i * 4);
			civ3::call_method(c, civ3_check_box_set_text, box.addr, {g::str_none, bit, 1});
			civ3::call_virtual(c, box.button().addr, 4, {prefs.addr, static_cast<uint32_t>(bx - 1),
				static_cast<uint32_t>(by - 3), 0x1000120});
			civ3::call_virtual(c, box.window().addr, 4, {0});
			uint32_t checked;
			if (bit == 0xfffffffeu) checked = static_cast<uint8_t>(civ3::call(c, civ3_is_multiplayer)) ? 0 :
				rc::rd8(c.mem, g::tutorial_on);
			else if (bit == 12) checked = (civ3::the_game(c).preferences().get() & 12) == 12;
			else checked = (bit & civ3::the_game(c).preferences().get()) != 0;
			civ3::call_method(c, civ3_check_box_set_checked, box.addr, {checked != 0});
			civ3::call_virtual(c, box.window().addr, 0x124);
			box.window().event_hooks()[3] = g::interface_sounds + 13 * sizeof(civ3::SoundProxyLayout);
		}
		preference_button(c, prefs.ok_button(), g::ok_button_sprites, 0, x + 0x3c0, y + 0x2da, prefs.addr, 0xb84);
		preference_button(c, prefs.cancel_button(), g::close_button_sprites, -1, x + 0x3de, y + 0x2da, prefs.addr, 0x378);
		civ3::call(c, civ3_scroll_bar_defaults_large);
		preference_slider(c, prefs.main_slider(), prefs, x + 0x104, y + 0x228, 2);
		prefs.main_volume() = static_cast<double>(static_cast<int32_t>(rd(c, g::main_volume)));
		civ3::call_method(c, civ3_scroll_bar_set_position, prefs.main_slider().addr,
			{static_cast<uint32_t>(rc::fist_trunc<int64_t>(c, prefs.main_volume()))});
		prefs.saved_main_volume() = static_cast<int32_t>(rc::fist_trunc<int64_t>(c, prefs.main_volume()));
		prefs.main_fraction() = rc::fop(c, static_cast<double>(static_cast<int32_t>(rd(c, g::main_volume))),
			static_cast<double>(prefs.main_slider().maximum().get()), '/');
		civ3::call_virtual(c, prefs.main_slider().addr, 4, {0});
		preference_slider(c, prefs.music_slider(), prefs, x + 0x104, y + 0x246, 1);
		prefs.music_volume() = static_cast<double>(static_cast<int32_t>(rd(c, g::music_volume)));
		civ3::call_method(c, civ3_scroll_bar_set_position, prefs.music_slider().addr,
			{static_cast<uint32_t>(rc::fist_trunc<int64_t>(c, prefs.music_volume()))});
		prefs.saved_music_volume() = static_cast<int32_t>(rc::fist_trunc<int64_t>(c, prefs.music_volume()));
		civ3::call_method(c, civ3_sound_mixer_set_volume, g::sound_wave_manager, {0,
			static_cast<uint32_t>(rc::fist_trunc<int64_t>(c, rc::fop(c, prefs.music_volume().get(), prefs.main_fraction(), '*')))});
		civ3::call_virtual(c, prefs.music_slider().addr, 4, {0});
		preference_slider(c, prefs.effects_slider(), prefs, x + 0x104, y + 0x264, 0);
		prefs.sound_volume() = static_cast<double>(static_cast<int32_t>(rd(c, g::sound_volume)));
		civ3::call_method(c, civ3_scroll_bar_set_position, prefs.effects_slider().addr,
			{static_cast<uint32_t>(rc::fist_trunc<int64_t>(c, prefs.sound_volume()))});
		prefs.saved_effects_volume() = static_cast<int32_t>(rc::fist_trunc<int64_t>(c, prefs.sound_volume()));
		civ3::call_method(c, civ3_sound_mixer_set_volume, g::sound_wave_manager, {1,
			static_cast<uint32_t>(rc::fist_trunc<int64_t>(c, rc::fop(c, prefs.main_fraction().get(), prefs.sound_volume(), '*')))});
		civ3::call_virtual(c, prefs.effects_slider().addr, 4, {0});
		prefs.animation_speed() = static_cast<int32_t>(rd(c, g::scroll_speed));
		const civ3::AudioPicker picker = prefs.speed_picker();
		civ3::call_method(c, civ3_picker_add, picker.addr,
			{preference_label(c, 0xc4 + static_cast<uint32_t>(prefs.animation_speed().get()) * 4), static_cast<uint32_t>(prefs.animation_speed().get())});
		for (uint32_t i = 0; i < 3; ++i)
			if (i != static_cast<uint32_t>(prefs.animation_speed().get()))
				civ3::call_method(c, civ3_picker_add, picker.addr, {preference_label(c, 0xc4 + i * 4), i});
		picker.owner() = prefs.addr;
		picker.count() = 3;
		picker.x() = x + 0x2cf;
		picker.y() = y + 0xe0;
		picker.width() = 0x96;
		picker.height() = 100;
		civ3::call_method(c, civ3_picker_create, picker.addr, {static_cast<uint32_t>(picker.x().get()),
			static_cast<uint32_t>(picker.y().get()), 0x96, 100, prefs.addr, 0});
		const uint32_t window_font = civ3::call(c, civ3_font_get, {14, 0, 0});
		civ3::call_method(c, civ3_window_set_font, picker.base().window().addr, {window_font, 0, 0});
		const uint32_t surface_font = civ3::call(c, civ3_font_get, {14, 0, 0});
		civ3::call_method(c, civ3_surface_set_font, picker.surface().addr, {surface_font, 0, 0, 0});
		civ3::call_method(c, civ3_picker_reset, picker.addr);
		civ3::call_method(c, civ3_window_open, prefs.addr, {0});
		civ3::call_virtual(c, prefs.ok_button().addr, 4, {0});
		civ3::call_virtual(c, prefs.cancel_button().addr, 4, {0});
		civ3::call(c, civ3_close_popups, {0});
		civ3::call_virtual(c, prefs.addr, 0x110, {0, 0, 0});
	}
	return civ3::call_method(c, civ3_surface_destruct, temp);
}

// A slider's new place (slot 0xe4): the effects' (0) and the music's (1)
// volumes, which their mixers take at the main fraction; the main volume's
// (2), as a fraction of its slider's maximum, which both mixers take again;
// the animations' speed (3).
CIV3_THISCALL(preferences_scrolled, 2) {
	const civ3::AudioPreferences prefs(c, c.ecx);
	const uint32_t id = A(0);
	const double position = static_cast<double>(static_cast<int32_t>(A(1)));
	const auto volume = [&](double a, double b) {
		return static_cast<uint32_t>(rc::fist_trunc<int64_t>(c, rc::fop(c, a, b, '*')));
	};
	const auto set_volume = [&](uint32_t kind, uint32_t value) {
		return civ3::call_method(c, civ3_sound_mixer_set_volume, g::sound_wave_manager, {kind, value});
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
		prefs.main_fraction() = rc::fop(c, position, maximum, '/');
		set_volume(1, volume(prefs.main_fraction(), prefs.sound_volume()));
		set_volume(0, volume(prefs.music_volume(), prefs.main_fraction()));
		prefs.main_volume() = position;
		// The original leaves the copy's low word in eax.
		return static_cast<uint32_t>(std::bit_cast<uint64_t>(position));
	}
	case 3: prefs.animation_speed() = static_cast<int32_t>(A(1)); return id;
	default: return id;
	}
}

// The speed picker's open (its slot 0): the list emptied, the speed set
// first and the other two after it, the picker made as high as its
// surface's picture and 0x39, or that and 0x156 where less, in the dialog
// font, then opened on the speed set with sound 0x27.
CIV3_THISCALL(preferences_speed_open, 0) {
	const civ3::AudioPicker picker(c, c.ecx);
	const uint32_t window = picker.base().window().addr;
	civ3::call_method(c, civ3_name_list_clear, window + 0xc0);
	wr(c, window + 0xf0, 0);
	wr(c, picker.addr + 0x2de4, 0);
	wr(c, picker.addr + 0x2dec, 0);
	const auto speed = [&] { return static_cast<uint32_t>(civ3::AudioPreferences(c, picker.owner()).animation_speed().get()); };
	const auto add = [&](uint32_t k) {
		const uint32_t label =
		    civ3::call_method(c, civ3_text_buffer_check_ptr, g::text_buffer, {rd(c, rd(c, g::text_labels) + 0xc4 + 4 * k)});
		civ3::call_method(c, civ3_picker_add, picker.addr, {label, k});
	};
	add(speed());
	for (uint32_t k = 0; k < 3; ++k)
		if (k != speed()) add(k);
	const uint32_t surface = picker.surface().addr;
	const auto picture_height = [&]() -> int32_t {
		const uint32_t jgl = rd(c, surface + 4);
		return jgl ? static_cast<int32_t>(civ3::call_virtual(c, jgl, 0xdc)) : 0;
	};
	const int32_t low = picture_height() + 0x39;
	const int32_t high = picture_height() + 0x156;
	const int32_t height = picture_height() + (low < high ? 0x39 : 0x156);
	civ3::call_method(c, civ3_picker_create, picker.addr,
	                  {static_cast<uint32_t>(picker.x().get()), static_cast<uint32_t>(picker.y().get()),
	                   static_cast<uint32_t>(picker.width().get()), static_cast<uint32_t>(height), picker.owner(), 0});
	civ3::call_method(c, civ3_window_set_font, window, {civ3::call(c, civ3_font_get, {0xe, 0, 0}), 0, 0});
	civ3::call_method(c, civ3_surface_set_font, surface, {civ3::call(c, civ3_font_get, {0xe, 0, 0}), 0, 0, 0});
	civ3::call_method(c, civ3_picker_open, picker.addr);
	civ3::call_method(c, civ3_picker_reset, picker.addr);
	civ3::call_method(c, civ3_picker_select, picker.addr, {speed()});
	return civ3::call(c, civ3_play_sound_effect, {0x27});
}

// A speed picked (the picker's slot 2): the preferences' speed set and their
// window refreshed where it is another, then sound 0x1b and the picker reset.
CIV3_THISCALL(preferences_speed_picked, 0) {
	const civ3::AudioPicker picker(c, c.ecx);
	const civ3::AudioPreferences prefs(c, picker.owner());
	const int32_t chosen = static_cast<int32_t>(rd(c, picker.addr + 0x1c));
	if (chosen != prefs.animation_speed() && chosen != -1) {
		prefs.animation_speed() = chosen;
		civ3::call_virtual(c, picker.owner(), 0x124);
	}
	civ3::call(c, civ3_play_sound_effect, {0x1b});
	return civ3::call_method(c, civ3_picker_reset, picker.addr);
}

CIV3_THISCALL(preferences_command, 1) {
	const civ3::AudioPreferences prefs(c, c.ecx);
	const int32_t command = static_cast<int32_t>(A(0));
	if (command == 0 || command == -1) {
		prefs.accepted() = command == 0;
		civ3::call_virtual(c, prefs.addr, 8);
	}
	return 0;
}
CIV3_THISCALL(preferences_key, 2) {
	const civ3::AudioPreferences prefs(c, c.ecx);
	const uint32_t key = A(1);
	if (key == 13 || key == 27) {
		prefs.accepted() = key == 13;
		civ3::call_virtual(c, prefs.addr, 8);
	}
	return 1;
}

CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(form_destruct);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(button_construct);
CIV3_HAND_WRITTEN(button_destruct);
CIV3_HAND_WRITTEN(picker_construct);
CIV3_HAND_WRITTEN(picker_destruct);
CIV3_HAND_WRITTEN(scroll_bar_construct);
CIV3_HAND_WRITTEN(button_destruct_members);
CIV3_HAND_WRITTEN(button_base_destruct);
CIV3_RECOMPILED(eh_vector_vb_constructor_iterator);
CIV3_HAND_WRITTEN(preferences_destruct);
CIV3_HAND_WRITTEN(operator_delete);

CIV3_THISCALL(preferences_construct, 0) {
	const civ3::AudioPreferences prefs(c, c.ecx);
	civ3::call_method(c, civ3_form_construct, prefs.addr);
	civ3::call_method(c, civ3_sprite_construct, prefs.background().addr);
	civ3::call_method(c, civ3_button_construct, prefs.ok_button().addr);
	civ3::call_method(c, civ3_button_construct, prefs.cancel_button().addr);
	civ3::call(c, civ3_eh_vector_vb_constructor_iterator, {prefs.box(0).addr, 0x694, 33,
		civ3::entries::check_box_construct, civ3::entries::check_box_complete_destruct});
	civ3::call_method(c, civ3_picker_construct, prefs.speed_picker().addr);
	prefs.speed_picker().vtable() = g::preferences_picker_vtable;
	civ3::call_method(c, civ3_scroll_bar_construct, prefs.effects_slider().addr);
	civ3::call_method(c, civ3_scroll_bar_construct, prefs.music_slider().addr);
	civ3::call_method(c, civ3_scroll_bar_construct, prefs.main_slider().addr);
	prefs.window().vtable() = g::preferences_vtable;
	prefs.form().surface().vtable() = g::preferences_surface_vtable;
	return prefs.addr;
}
namespace {
void destroy_preference_button(rc::Cpu& c, const civ3::Button& button) {
	const civ3::Form form = button.control().form();
	form.window().vtable() = g::button_vtable;
	form.surface().vtable() = g::button_part_vtable;
	civ3::call_method(c, civ3_button_destruct_members, button.addr);
	civ3::call_method(c, civ3_button_base_destruct, button.addr);
}
void destroy_preference_slider(rc::Cpu& c, const civ3::ScrollBar& slider, bool whole_first_button) {
	slider.form().window().vtable() = g::scroll_bar_vtable;
	slider.form().surface().vtable() = g::scroll_bar_part_vtable;
	civ3::call_method(c, civ3_scroll_bar_reset, slider.addr);
	destroy_preference_button(c, slider.last());
	if (whole_first_button) civ3::call_method(c, civ3_button_destruct, slider.first().addr);
	else destroy_preference_button(c, slider.first());
	civ3::call_method(c, civ3_form_destruct, slider.addr);
}
}
CIV3_THISCALL(preferences_destruct, 0) {
	const civ3::AudioPreferences prefs(c, c.ecx);
	prefs.window().vtable() = g::preferences_vtable;
	prefs.form().surface().vtable() = g::preferences_surface_vtable;
	destroy_preference_slider(c, prefs.main_slider(), false);
	destroy_preference_slider(c, prefs.music_slider(), true);
	destroy_preference_slider(c, prefs.effects_slider(), true);
	civ3::call_method(c, civ3_picker_destruct, prefs.speed_picker().addr);
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>{prefs.box(0).addr}, 0x694, 33,
		civ3::entries::check_box_complete_destruct);
	destroy_preference_button(c, prefs.cancel_button());
	destroy_preference_button(c, prefs.ok_button());
	prefs.background().vtable() = g::sprite_vtable;
	civ3::call_method(c, civ3_sprite_release, prefs.background().addr);
	return civ3::call_method(c, civ3_form_destruct, prefs.addr);
}
CIV3_THISCALL(preferences_delete, 1) {
	const uint32_t self = c.ecx, flags = A(0);
	civ3::call_method(c, civ3_preferences_destruct, self);
	if (flags & 1) civ3::call(c, civ3_operator_delete, {self});
	return self;
}
// The same from its surface part's vtable (slot 0xc), which `this` 0x274
// into the form is.
CIV3_THISCALL(preferences_delete_from_surface, 1) {
	return civ3::call_method(c, civ3_preferences_delete, c.ecx - 0x274, {A(0)});
}

CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_centered);
CIV3_HAND_WRITTEN(surface_draw_text_centered_at);
namespace {
void preference_text(rc::Cpu& c, uint32_t surface, uint32_t label, int32_t x, int32_t y, bool center = false) {
	const uint32_t text = preference_label(c, label);
	if (!text) return;
	const uint32_t n = static_cast<uint32_t>(std::strlen(civ3::ptr(c, text)));
	civ3::call_method(c, center ? civ3_surface_draw_text_centered_at : civ3_surface_draw_text, surface,
		{text, static_cast<uint32_t>(x), static_cast<uint32_t>(y), n});
}
void preference_font(rc::Cpu& c, uint32_t surface, uint32_t size) {
	const uint32_t font = civ3::call(c, civ3_font_get, {size, 0, 0});
	civ3::call_method(c, civ3_surface_set_font, surface, {font, 0, 0, 0});
}
}
CIV3_THISCALL(preferences_paint, 0) {
	const civ3::AudioPreferences prefs(c, c.ecx);
	const int32_t x = (static_cast<int32_t>(rd(c, g::screen_width)) - prefs.background().width().get()) / 2;
	const int32_t y = (static_cast<int32_t>(rd(c, g::screen_height)) - prefs.background().height().get()) / 2;
	const uint32_t surface = prefs.form().surface().addr;
	civ3::call_method(c, civ3_sprite_draw, prefs.background().addr, {surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y), 0});
	// Black: the original asks jgl's IsRGB565 (slot 0xb4) first and doesn't
	// use the answer.
	civ3::call_method(c, civ3_surface_set_style0, surface, {0x80000000u, 0xffffffffu, 2, 2});
	preference_font(c, surface, 24);
	preference_text(c, surface, 0xb88, x + 0x200, y + 0x1e, true);
	preference_font(c, surface, 20);
	preference_text(c, surface, 0xb8c, x + 0x64, y + 0x73);
	preference_text(c, surface, 0xb90, x + 0x64, y + 0x13d);
	preference_text(c, surface, 0xb94, x + 0x64, y + 0x20d);
	preference_font(c, surface, 14);
	const uint32_t canvas = prefs.speed_picker().surface().jgl_surface();
	const uint32_t width = canvas ? civ3::call_virtual(c, canvas, 0xd8) : 0;
	const uint32_t animation_speed = preference_label(c, 0xafc);
	if (animation_speed) civ3::call_method(c, civ3_surface_draw_text_centered, surface,
		{animation_speed, static_cast<uint32_t>(x + 0x2cf), static_cast<uint32_t>(y + 0xd0), width,
		 static_cast<uint32_t>(std::strlen(civ3::ptr(c, animation_speed)))});
	for (uint32_t i = 0; i < 33; ++i) {
		preference_text(c, surface, 0xb00 + i * 4, x + static_cast<int32_t>(rd(c, g::preference_box_x + i * 4)) + 20,
			y + static_cast<int32_t>(rd(c, g::preference_box_y + i * 4)));
		civ3::call_virtual(c, prefs.box(i).window().addr, 0x124);
	}
	civ3::call_virtual(c, prefs.effects_slider().addr, 0x124);
	civ3::call_virtual(c, prefs.music_slider().addr, 0x124);
	return civ3::call_virtual(c, prefs.main_slider().addr, 0x124);
}
