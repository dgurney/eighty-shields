// The art and texts that a scenario's load reads anew for the interface
// (civ3/ui/scenario_art.cpp).
#pragma once

#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/ui/advisors_form.h"

namespace civ3 {

struct DiplomacyForm;
struct MainScreen;
struct UnitArt;

// The citizens' art (globals::citizen_art), as far as its loaders write it:
// Text\labels.txt's CITIZEN_DESCRIPTIONS and CITIZEN_UNHAPPY_REASONS, lines
// of 0x104 bytes; the paths of the heads' picture and of the labels that it
// read last; the heads' sprites by era, kind and mood, and the
// specialists'.
struct CitizenArtLayout {
	static constexpr bool partial = true;

	vptr vtable;
	char description_templates[5][0x104]; // citizen_art_load_texts, 0x004abb40
	char unhappiness_reasons[9][0x104];
	char heads_file[0x104];
	char texts_file[0x104];
	embed<Sprite> sprites[0x208];
};
// Original CitizenArtLayout.description_templates = 4.
// Original CitizenArtLayout.unhappiness_reasons = 0x518.
// Original CitizenArtLayout.heads_file = 0xe3c.
// Original CitizenArtLayout.texts_file = 0xf40.
// Original CitizenArtLayout.sprites = 0x1044.
struct CitizenArt : View<CitizenArt, CitizenArtLayout> {
	using View::View;
	CIV3_FIELDS(vtable, description_templates, unhappiness_reasons, heads_file, texts_file, sprites)
	static constexpr int32_t sprite_count = std::extent_v<decltype(Layout::sprites)>;

};

CIV3_GLOBAL(the_citizen_art, citizen_art, CitizenArt);
CIV3_GLOBAL_ALIAS(unhappiness_cause_names, citizen_art, the_citizen_art(::civ3::GlobalMemory{}).native().unhappiness_reasons);

namespace ui {

// The units' thirty-two palettes (0x00406540, of globals::unit_art): 0, or
// 7 where one fails to read.
int32_t unit_art_load_palettes(rc::Cpu& c, UnitArt self);
// The citizens' heads (0x004ab900) and texts (0x004abb40), and both
// (0x004abc80), of globals::citizen_art.
void citizen_art_load_heads(rc::Cpu& c, CitizenArt self);
void citizen_art_load_texts(rc::Cpu& c, CitizenArt self);
void citizen_art_load(rc::Cpu& c, CitizenArt self);
// The leaders' pictures of the main screen (0x004ec400, of
// globals::main_screen, which it does not read).
void main_screen_load_leaders(rc::Cpu& c, MainScreen self);
// The advisors' texts (0x0049cb60), their art (0x0049cca0) and both with
// each screen's own (0x0049dc70).
void advisors_load_texts(rc::Cpu& c, AdvisorsForm self);
void advisors_load(rc::Cpu& c, AdvisorsForm self);
void advisors_load_all(rc::Cpu& c, AdvisorsForm self);
// The diplomacy form's art and tables (0x00505550).
void diplomacy_form_load_tables(rc::Cpu& c, DiplomacyForm self);

// The head selector at 0x004abc90 indexes the same array as the loader.
Sprite citizen_head_sprite(rc::Cpu& c, CitizenArt self, uint32_t era, uint32_t kind, uint32_t mood,
                          uint32_t variant, int32_t culture);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::unit_art_load_palettes, unit_art_load_palettes);
CIV3_NATIVE(thiscall, civ3::ui::citizen_art_load_heads, citizen_art_load_heads);
CIV3_NATIVE(thiscall, civ3::ui::citizen_art_load_texts, citizen_art_load_texts);
CIV3_NATIVE(thiscall, civ3::ui::citizen_art_load, citizen_art_load);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_load_leaders, main_screen_load_leaders);
CIV3_NATIVE(thiscall, civ3::ui::advisors_load_texts, advisors_load_texts);
CIV3_NATIVE(thiscall, civ3::ui::advisors_load, advisors_load);
CIV3_NATIVE(thiscall, civ3::ui::advisors_load_all, advisors_load_all);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_load_tables, diplomacy_form_load_tables);
CIV3_NATIVE(thiscall, civ3::ui::citizen_head_sprite, citizen_head_sprite);
