// The art and texts that a scenario's load reads anew for the interface
// (civ3/ui/scenario_art.cpp).
#pragma once

#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/ui/advisors_form.h"

namespace civ3 {

// The citizens' art (globals::citizen_art), as far as its loaders write it:
// Text\labels.txt's CITIZEN_DESCRIPTIONS and CITIZEN_UNHAPPY_REASONS, lines
// of 0x104 bytes; the paths of the heads' picture and of the labels that it
// read last; the heads' sprites by era, kind and mood, and the
// specialists'.
struct CitizenArt {
	static constexpr uint32_t descriptions = 0x4, unhappy_reasons = 0x518, heads_path = 0xe3c, texts_path = 0xf40,
	                          heads = 0x1044, specialists = 0x13b4;
};

namespace ui {

// The units' thirty-two palettes (0x00406540, of globals::unit_art): 0, or
// 7 where one fails to read.
int32_t unit_art_load_palettes(rc::Cpu& c, uint32_t self);
// The citizens' heads (0x004ab900) and texts (0x004abb40), and both
// (0x004abc80), of globals::citizen_art.
void citizen_art_load_heads(rc::Cpu& c, uint32_t self);
void citizen_art_load_texts(rc::Cpu& c, uint32_t self);
void citizen_art_load(rc::Cpu& c, uint32_t self);
// The leaders' pictures of the main screen (0x004ec400, of
// globals::main_screen, which it does not read).
void main_screen_load_leaders(rc::Cpu& c, uint32_t self);
// The advisors' texts (0x0049cb60), their art (0x0049cca0) and both with
// each screen's own (0x0049dc70).
void advisors_load_texts(rc::Cpu& c, AdvisorsForm self);
void advisors_load(rc::Cpu& c, AdvisorsForm self);
void advisors_load_all(rc::Cpu& c, AdvisorsForm self);
// The diplomacy form's art and tables (0x00505550).
void diplomacy_form_load_tables(rc::Cpu& c, uint32_t self);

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
