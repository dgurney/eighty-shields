// The static sound headers and their CRT exit registrations. What the
// destructors return no caller reads (overrides.toml).
#include "platform/lifetime.h"
#include "civ3/game/native/audio_static.h"
#include "civ3/engine/native/audio.h"
#include "civ3/engine/native/audio_helpers.h"
#include "civ3/crt/runtime.h"
#include "civ3/crt/host.h"
#include "civ3/guest/override.h"

namespace {
CIV3_GLOBAL(unused_playlist_proxy, unused_playlist_proxy, civ3::SoundPlaylistProxy);
CIV3_GLOBAL(menu_music, menu_music, civ3::SoundProxy);
CIV3_GLOBAL(credits_music, credits_music, civ3::SoundProxy);
CIV3_GLOBAL(unit_sounds, unit_sounds, civ3::embed<civ3::SoundProxy>[5]);
CIV3_GLOBAL(interface_sounds, interface_sounds, civ3::embed<civ3::SoundProxy>[63]);
CIV3_GLOBAL_ELEMENT(advisors_close_sound, interface_sounds, interface_sounds, 21);
CIV3_GLOBAL(diplomacy_sounds, diplomacy_sounds, civ3::embed<civ3::SoundProxy>[3]);
CIV3_GLOBAL(button_hover_sound, button_hover_sound, civ3::SoundProxy);
CIV3_GLOBAL(ok_click_sound, ok_click_sound, civ3::SoundProxy);
CIV3_GLOBAL(diplomacy_music, diplomacy_music, civ3::SoundProxy);
CIV3_GLOBAL(title_music, title_music, civ3::SoundProxy);
} // namespace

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
	civ3::engine::sound_wave_construct(button_hover_sound());
	return platform::lifetime::on_exit(&button_hover_sound_destroy);
}
uint32_t civ3::game::button_hover_sound_destroy() {
	return civ3::engine::sound_wave_destroy(button_hover_sound());
}
uint32_t civ3::game::ok_click_sound_initialize() {
	civ3::engine::sound_wave_construct(ok_click_sound());
	return platform::lifetime::on_exit(&ok_click_sound_destroy);
}
uint32_t civ3::game::ok_click_sound_destroy() {
	return civ3::engine::sound_wave_destroy(ok_click_sound());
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
