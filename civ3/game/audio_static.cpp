// The static sound headers and their CRT exit registrations. What the
// destructors return no caller reads (overrides.toml).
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
CIV3_GLOBAL(diplomacy_sounds, diplomacy_sounds, civ3::embed<civ3::SoundProxy>[3]);
CIV3_GLOBAL(button_hover_sound, button_hover_sound, civ3::SoundProxy);
CIV3_GLOBAL(ok_click_sound, ok_click_sound, civ3::SoundProxy);
CIV3_GLOBAL(diplomacy_music, diplomacy_music, civ3::SoundProxy);
CIV3_GLOBAL(title_music, title_music, civ3::SoundProxy);
} // namespace

uint32_t civ3::game::unused_playlist_initialize(rc::Cpu& c) {
	civ3::direct<civ3::engine::sound_playlist_proxy_construct>(c,
		unused_playlist_proxy(c));
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&unused_playlist_destroy>().addr));
}
CIV3_ADAPTER(unused_playlist_initialize, civ3::game::unused_playlist_initialize);
uint32_t civ3::game::unused_playlist_destroy(rc::Cpu& c) {
	return civ3::direct<civ3::engine::sound_playlist_proxy_destroy>(c,
		unused_playlist_proxy(c));
}
CIV3_ADAPTER(unused_playlist_destroy, civ3::game::unused_playlist_destroy);

uint32_t civ3::game::menu_sound_initialize(rc::Cpu& c) {
	civ3::direct<civ3::engine::sound_wave_construct>(c, menu_music(c));
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&menu_sound_destroy>().addr));
}
CIV3_ADAPTER(menu_sound_initialize, civ3::game::menu_sound_initialize);
uint32_t civ3::game::menu_sound_destroy(rc::Cpu& c) {
	return civ3::direct<civ3::engine::sound_wave_destroy>(c, menu_music(c).addr);
}
CIV3_ADAPTER(menu_sound_destroy, civ3::game::menu_sound_destroy);

uint32_t civ3::game::credits_sound_initialize(rc::Cpu& c) {
	civ3::direct<civ3::engine::sound_wave_construct>(c, credits_music(c));
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&credits_sound_destroy>().addr));
}
CIV3_ADAPTER(credits_sound_initialize, civ3::game::credits_sound_initialize);
uint32_t civ3::game::credits_sound_destroy(rc::Cpu& c) {
	return civ3::direct<civ3::engine::sound_wave_destroy>(c, credits_music(c).addr);
}
CIV3_ADAPTER(credits_sound_destroy, civ3::game::credits_sound_destroy);

uint32_t civ3::game::unit_sounds_initialize(rc::Cpu& c) {
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, civ3::gaddr<void>{unit_sounds(c).addr}, sizeof(civ3::SoundProxyLayout), 5,
		civ3::code_of<&civ3::engine::sound_wave_construct>().addr, civ3::code_of<&civ3::engine::sound_wave_destroy>().addr);
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&unit_sounds_destroy>().addr));
}
CIV3_ADAPTER(unit_sounds_initialize, civ3::game::unit_sounds_initialize);
uint32_t civ3::game::unit_sounds_destroy(rc::Cpu& c) {
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>{unit_sounds(c).addr}, sizeof(civ3::SoundProxyLayout), 5,
		civ3::code_of<&civ3::engine::sound_wave_destroy>().addr);
	return 0;
}
CIV3_ADAPTER(unit_sounds_destroy, civ3::game::unit_sounds_destroy);

uint32_t civ3::game::interface_sounds_initialize(rc::Cpu& c) {
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, civ3::gaddr<void>{interface_sounds(c).addr}, sizeof(civ3::SoundProxyLayout), 63,
		civ3::code_of<&civ3::engine::sound_wave_construct>().addr, civ3::code_of<&civ3::engine::sound_wave_destroy>().addr);
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&interface_sounds_destroy>().addr));
}
CIV3_ADAPTER(interface_sounds_initialize, civ3::game::interface_sounds_initialize);
uint32_t civ3::game::interface_sounds_destroy(rc::Cpu& c) {
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>{interface_sounds(c).addr}, sizeof(civ3::SoundProxyLayout), 63,
		civ3::code_of<&civ3::engine::sound_wave_destroy>().addr);
	return 0;
}
CIV3_ADAPTER(interface_sounds_destroy, civ3::game::interface_sounds_destroy);

uint32_t civ3::game::diplomacy_sounds_initialize(rc::Cpu& c) {
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, civ3::gaddr<void>{diplomacy_sounds(c).addr}, sizeof(civ3::SoundProxyLayout), 3,
		civ3::code_of<&civ3::engine::sound_wave_construct>().addr, civ3::code_of<&civ3::engine::sound_wave_destroy>().addr);
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&diplomacy_sounds_destroy>().addr));
}
CIV3_ADAPTER(diplomacy_sounds_initialize, civ3::game::diplomacy_sounds_initialize);
uint32_t civ3::game::diplomacy_sounds_destroy(rc::Cpu& c) {
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>{diplomacy_sounds(c).addr}, sizeof(civ3::SoundProxyLayout), 3,
		civ3::code_of<&civ3::engine::sound_wave_destroy>().addr);
	return 0;
}
CIV3_ADAPTER(diplomacy_sounds_destroy, civ3::game::diplomacy_sounds_destroy);

uint32_t civ3::game::button_hover_sound_initialize(rc::Cpu& c) {
	civ3::direct<civ3::engine::sound_wave_construct>(c, button_hover_sound(c));
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&button_hover_sound_destroy>().addr));
}
CIV3_ADAPTER(button_hover_sound_initialize, civ3::game::button_hover_sound_initialize);
uint32_t civ3::game::button_hover_sound_destroy(rc::Cpu& c) {
	return civ3::direct<civ3::engine::sound_wave_destroy>(c, button_hover_sound(c).addr);
}
CIV3_ADAPTER(button_hover_sound_destroy, civ3::game::button_hover_sound_destroy);

uint32_t civ3::game::ok_click_sound_initialize(rc::Cpu& c) {
	civ3::direct<civ3::engine::sound_wave_construct>(c, ok_click_sound(c));
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&ok_click_sound_destroy>().addr));
}
CIV3_ADAPTER(ok_click_sound_initialize, civ3::game::ok_click_sound_initialize);
uint32_t civ3::game::ok_click_sound_destroy(rc::Cpu& c) {
	return civ3::direct<civ3::engine::sound_wave_destroy>(c, ok_click_sound(c).addr);
}
CIV3_ADAPTER(ok_click_sound_destroy, civ3::game::ok_click_sound_destroy);

uint32_t civ3::game::diplomacy_sound_initialize(rc::Cpu& c) {
	civ3::direct<civ3::engine::sound_wave_construct>(c, diplomacy_music(c));
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&diplomacy_sound_destroy>().addr));
}
CIV3_ADAPTER(diplomacy_sound_initialize, civ3::game::diplomacy_sound_initialize);
uint32_t civ3::game::diplomacy_sound_destroy(rc::Cpu& c) {
	return civ3::direct<civ3::engine::sound_wave_destroy>(c, diplomacy_music(c).addr);
}
CIV3_ADAPTER(diplomacy_sound_destroy, civ3::game::diplomacy_sound_destroy);

uint32_t civ3::game::title_sound_initialize(rc::Cpu& c) {
	civ3::direct<civ3::engine::sound_wave_construct>(c, title_music(c));
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&title_sound_destroy>().addr));
}
CIV3_ADAPTER(title_sound_initialize, civ3::game::title_sound_initialize);
uint32_t civ3::game::title_sound_destroy(rc::Cpu& c) {
	return civ3::direct<civ3::engine::sound_wave_destroy>(c, title_music(c).addr);
}
CIV3_ADAPTER(title_sound_destroy, civ3::game::title_sound_destroy);

