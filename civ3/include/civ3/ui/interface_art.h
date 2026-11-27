#pragma once

#include "civ3/engine/flc.h"
#include "civ3/guest/native.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/view.h"

// The art and texts the interface loads at the start, and again after a
// scenario loads (0x0059a760 calls interface_load_art and main_gui_load_art
// for both): the popups' and title's, the explosions' shade tables, the
// controls' and cursors', the cities', units' and advisors' pictures, the
// buildings' Civilopedia icons and the main screen's interface's.
namespace civ3 {

// A building's art (0x40 bytes, by its index in improvement_art), as its
// entry #ICON_<key> of Text\PediaIcons.txt gives it: its kind, a number
// [what for: not known; the entry's own, or the building's index where it
// has none], the sprite the city screen loads into, and the paths of its
// large and small pictures, one of each for a single one, by era for one per
// era and by culture group for one per culture group; each string is
// operator new's. A record no entry has, or whose entry is of none of the
// kinds, keeps the constructor's -1s and null arrays.
struct ImprovementArtLayout {
	int32_t kind;                      // 0x00, single, by_era or by_culture; -1 none
	int32_t number;                    // 0x04
	int32_t unknown_08;                // 0x08, -1; 0 for a single picture [what: not known]
	embed<Sprite> sprite;              // 0x0c
	gaddr<gaddr<char>> small;          // 0x38
	gaddr<gaddr<char>> large;          // 0x3c
};
struct ImprovementArt : View<ImprovementArt, ImprovementArtLayout> {
	using View::View;
	CIV3_FIELDS(kind, number, unknown_08, sprite, small, large)

	static constexpr uint32_t size = sizeof(ImprovementArtLayout);
	static constexpr int32_t single = 0, by_era = 1, by_culture = 2;
	// The pictures of each by_culture record: one per culture group.
	static constexpr uint32_t cultures = 5;
};

CIV3_GLOBAL(the_city_sprites, city_sprites, embed<Sprite>[80]);
CIV3_GLOBAL(the_city_icons, city_icon_sprites, embed<Sprite>[3]);
CIV3_GLOBAL(the_unit_icons, unit_icons, gaddr<Sprite>);
// The domestic sheet stops before the separate happy icon at 0x007469c8.
CIV3_GLOBAL(domestic_icons, domestic_icons, embed<Sprite>[18]);
CIV3_GLOBAL_ELEMENT(tourism_icon, domestic_icons, domestic_icons, 13);
CIV3_GLOBAL_ELEMENT(maintenance_icon, domestic_icons, domestic_icons, 16);
CIV3_GLOBAL_ELEMENT(culture_icon, domestic_icons, domestic_icons, 17);
CIV3_GLOBAL_ELEMENT(happy_icon, domestic_icons, domestic_icons, 18);
CIV3_GLOBAL(happy_icon, happy_icon, Sprite);
CIV3_GLOBAL(the_improvement_art, improvement_art, gaddr<ImprovementArt>);

namespace ui {

// The art that the start-up loads before the main menu (0x0054b9a0): the
// title's and popups' (title_load_art), the explosions' shade tables made
// anew from Art\ExplosionPalette.pcx, the shared controls' and the cursors'.
void startup_load_art();

// The interface's art (0x0054b9f0), loaded at the start and after a scenario
// loads: startup_load_art's, then the cities', the domestic advisor's
// treasury icon, the cities' icons, the units' movement LEDs, the foreign
// advisor's, the buildings' Civilopedia icons (of Text\PediaIcons.txt), the
// map's slot 0x120 [what: not known], and the units'.
void interface_load_art();

// The cities' pictures (0x005497d0), for each of the five culture groups:
// Art\Cities\r<group>.pcx's three sizes by four eras and <group>WALL.pcx's
// walls by era; and Art\Cities\destroy.pcx's three.
void cities_load_art();

// The units' (0x0054a2c0): the icons of Art\units\units_32.PCX, 33 pixels
// apart, made anew where the scenario has unit types; and the six pictures
// each of planes.pcx and s_planes.pcx [what: not known].
void units_load_art();

// The domestic advisor's treasury icon (0x0054ac00), of
// art\Advisors\domestic_icons_aux.pcx.
void domestic_load_aux_icon();

// The foreign advisor's (0x0054acd0): its three tabs of foreignTAB.pcx and
// the three states of MoreCivs_but.pcx.
void foreign_advisor_load_art();

// The three icons of art\Cities\city icons.pcx (0x0054b780) [what: not
// known].
void cities_load_icons();

// The units' movement LEDs' three states (0x0054b890), of
// art\interface\MovementLED.pcx, cut only where it is read.
void movement_leds_load();

// The buildings' art (0x0054bef0) made anew from `file` (Text\PediaIcons.txt
// where it is null), a record per building: its #ICON_<key> entry's kind
// (SINGLE, ERA or CULTURE), its number where the next line starts with a
// digit, and its large then small pictures' paths, a line each (a line that
// starts with '#' or is empty, none). An entry not found is an error box
// (PEDIAICONS_MISSING_ENTRY, of Text\PediaIcons.txt whatever `file` is) and
// a single record without pictures.
void improvement_art_load(gaddr<const char> file);

// A record's set-up for `kind` (0x0054bba0): its kind and number, its
// unknown_08 -1, and for the three kinds its arrays of names of one, of the
// scenario's eras and of the culture groups, null; an era's array is
// allocated only where the scenario has eras.
void improvement_art_init(ImprovementArt self, int32_t kind, int32_t number);
// Its destructor (0x0054bac0): the names of its kind's arrays freed (one, the
// scenario's eras' or the culture groups'), the arrays, then its sprite.
void improvement_art_destruct(ImprovementArt self);

// A record's icon for `player` (0x0054bde0): the picture its path for the
// player's era or culture group names (improvement_art_path), the large
// one of 128 by 128 or the small one of 32 by 32, cut into its sprite,
// which it returns. The surface it is read into is at its place in the
// original's frame.
Sprite improvement_art_load_icon(ImprovementArt self, int32_t player, bool large);
// The path of an improvement's picture for a player (0x0054bcc0), its large
// one with `large`: the empty text where it has none.
gaddr<const char> improvement_art_path(ImprovementArt self, int32_t player, bool large);

// The main screen's interface's art (0x00556670): Text\labels.txt's
// #INTERFACE_LABELS and #UNIT_ACTIONS, and the pictures of
// art\interface and art\multiplayer it cuts into its sprites, each read
// only where the scenario resolves it to another path than the one it read
// last, but the game's end's and the console's buttons, read each time.
void main_gui_load_art(MainGui self);
// The sprite of a worker job's (a TFRM record's) command button
// (0x00558720), or none past the thirteen.
Sprite main_gui_job_icon(MainGui self, int32_t job);

} // namespace ui
} // namespace civ3

namespace civ3::ui {

uint32_t font_table_static_initialize();
void font_table_static_destroy();

} // namespace civ3::ui

namespace civ3::ui {

civ3::ImprovementArt improvement_art_construct(civ3::ImprovementArt art);

} // namespace civ3::ui
