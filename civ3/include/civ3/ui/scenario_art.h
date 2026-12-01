// The art and texts that a scenario's load reads anew for the interface
// (civ3/ui/scenario_art.cpp).
#pragma once

#include "civ3/exe_names.h"
#include "civ3/by_value.h"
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
struct CitizenArt {
	static constexpr bool partial = true;

	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	// (flags): the scalar deleting destructor.
	virtual void delete_with(uint32_t flags);
	FixedString<0x104> description_templates[5]; // CitizenArt::load_texts, 0x004abb40
	FixedString<0x104> unhappiness_reasons[9];
	FixedString<0x104> heads_file;
	FixedString<0x104> texts_file;
	Sprite sprites[0x208];
	CIV3_FIELDS(vtable, description_templates, unhappiness_reasons, heads_file, texts_file, sprites)
	static constexpr int32_t sprite_count = std::extent_v<decltype(CitizenArt::sprites)>;

	// 0x004ac290: its sprites, and the two cached paths that the art
	// loaders check emptied.
	CitizenArt();
	virtual ~CitizenArt() = default;
	// The citizens' heads (0x004ab900) and texts (0x004abb40), and both
	// (0x004abc80), of globals::citizen_art.
	void load_heads();
	void load_texts();
	void load();
	// The head selector at 0x004abc90 indexes the same array as the loader.
	Sprite* head_sprite(uint32_t era, uint32_t kind, uint32_t mood, uint32_t variant, int32_t culture);
};
// Original CitizenArt.description_templates = 4.

namespace ui {

// The units' thirty-two palettes (0x00406540, of globals::unit_art): 0, or
// 7 where one fails to read.
int32_t unit_art_load_palettes(UnitArt* self);

} // namespace ui
} // namespace civ3

