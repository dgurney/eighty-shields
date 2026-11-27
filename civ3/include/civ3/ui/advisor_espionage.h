#pragma once

#include "civ3/game/city.h"
#include "civ3/game/player.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/scroll_bar.h"

// Espionage screen: uses an offscreen hit_surface with control indices as pixel colors.
namespace civ3::ui {

struct EspionageState;
EspionageState espionage_screen_delete(EspionageState self, uint32_t flags);
EspionageState espionage_screen_base_delete(Surface surface, uint32_t flags);
uint32_t window_scroll_notice(Window self, uint32_t bar, uint32_t position);

struct EspionageStateLayout {
	static constexpr bool partial = true;
	embed<Form> form;
	embed<Sprite> background;
	embed<Button> ok_button;
	embed<Button> close_button;
	embed<Sprite> row_sprites[3];
	embed<Sprite> city_sprites[4];
	embed<Sprite> button_sprites[4]; // off, hover, on, plain
	embed<Sprite> intelligence_icons[2];
	int32_t first_shown[2];
	embed<ScrollBar> bars[2];
	int32_t civ_count;
	int32_t civs[32];
	int32_t row_cities[13];
	int32_t city_count;
	embed<Surface> hit_surface;
	int32_t hover;
	int32_t selected;
	int32_t target;
	int32_t mission;
	int32_t level;
	int32_t agent;
	uint8_t cursor_set;
	uint8_t restart;
	uint8_t before_chosen[0x2];
	int32_t chosen;
	uint8_t open;
};
struct EspionageState : View<EspionageState, EspionageStateLayout> {
	using View::View;
	CIV3_FIELDS(form, background, ok_button, close_button, row_sprites, city_sprites, button_sprites,
	            intelligence_icons, first_shown, bars, civ_count, civs, row_cities, city_count,
	            hit_surface, hover, selected, target, mission, level, agent, cursor_set, restart, chosen, open)

	Sprite plain_button() const { return button_sprites()[3]; }
	Sprite embassy_icon() const { return intelligence_icons()[0]; }
	Sprite spy_icon() const { return intelligence_icons()[1]; }
};

void espionage_screen_open(EspionageState self, int32_t row);
void espionage_screen_setup(EspionageState self, int32_t row);
void espionage_screen_draw(EspionageState self);
// Returns 1 (hovered), 2 (target), 0 (available), or 3 (unselectable).
int32_t espionage_screen_city_state(EspionageState self, City city, int32_t row);
void espionage_screen_close(EspionageState self);
void espionage_screen_on_button(EspionageState self, int32_t id);
int32_t espionage_screen_on_key(EspionageState self, int32_t unused, int32_t key);
void espionage_screen_scrolled(EspionageState self, int32_t bar, int32_t position);
void espionage_screen_on_wheel(EspionageState self, int32_t delta, int32_t x, int32_t y);
void espionage_screen_on_move(EspionageState self, int32_t x, int32_t y);
void espionage_screen_on_right(EspionageState self, int32_t x, int32_t y);
void espionage_screen_on_left(EspionageState self, int32_t x, int32_t y);
bool player_knows_building_with_flags(Player self, uint32_t flags);
EspionageState espionage_screen_construct(EspionageState a);
uint32_t espionage_screen_destruct(EspionageState a);

} // namespace civ3::ui
