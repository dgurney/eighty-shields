// The diplomacy screen's pictures and names (civ3/include/civ3/ui/diplomacy_window.h).

#include "civ3/ui/diplomacy_window.h"

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_from_surface);
CIV3_HAND_WRITTEN(text_open);
CIV3_HAND_WRITTEN(text_read_line);
CIV3_HAND_WRITTEN(text_read_field_pooled);
CIV3_HAND_WRITTEN(text_close);

namespace civ3::ui {

void diplomacy_form_load_art(rc::Cpu& c, DiplomacyForm self) {
	// The pictures' surface, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x2dc;
	const uint32_t surface = c.esp - 0x2c4;
	const auto resolve = [&](uint32_t name) {
		return direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario), gaddr<const char>(name), true).addr;
	};
	// A picture read where the scenario resolves it to another path than
	// the one kept.
	const auto read = [&](uint32_t name, DiplomacyForm::Path kept) {
		const uint32_t path = resolve(name), last = self.paths()[kept].addr;
		if (crt::same_ignoring_case(c, path, last)) return false;
		copy_str(c, last, path);
		method_at(c, depth, civ3_pcx_read, surface, {path, 0, 0, 0x100, 2});
		return true;
	};
	const auto cut = [&](Sprite sprite, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
		method_at(c, depth, civ3_sprite_from_surface, sprite.addr, {surface, x, y, w, h, 1, 1});
	};
	const auto done = [&] { method_at(c, depth, civ3_surface_release, surface); };
	const auto jgl_size = [&](uint32_t slot) {
		const uint32_t jgl = Surface(c, surface).jgl_surface();
		return jgl ? virtual_at(c, depth, jgl, slot) : 0;
	};
	// A sprite of the whole picture, its height asked first.
	const auto whole = [&](uint32_t name, DiplomacyForm::Path kept, Sprite sprite) {
		if (!read(name, kept)) return;
		const uint32_t h = jgl_size(jgl_surface::height), w = jgl_size(jgl_surface::width);
		cut(sprite, 0, 0, w, h);
		done();
	};
	const auto arrow = [&](uint32_t name, DiplomacyForm::Path kept, Sprite sprite) {
		if (!read(name, kept)) return;
		cut(sprite, 0, 0, 0x1a, 0x18);
		done();
	};
	method_at(c, depth, civ3_surface_construct, surface);
	whole(globals::str_art_diplomacy_talk_offer, DiplomacyForm::talk_art_path, self.talk_art());
	whole(globals::str_art_diplomacy_consider, DiplomacyForm::proposal_art_path, self.proposal_art());
	whole(globals::str_art_diplomacy_counter, DiplomacyForm::trade_art_path, self.trade_art());
	arrow(globals::str_art_diplomacy_up_arrow, DiplomacyForm::up_arrow_path, self.up_arrow());
	arrow(globals::str_art_diplomacy_down_arrow, DiplomacyForm::down_arrow_path, self.down_arrow());
	whole(globals::str_art_diplomacy_mp_counter, DiplomacyForm::person_art_path, self.person_art());
	if (read(globals::str_art_diplomacy_icons, DiplomacyForm::icons_path)) {
		// Each category's two icons: the large in the picture's first
		// column, the small in a column of their own.
		for (uint32_t k = 0; k < 11; ++k) {
			cut(self.expanded_icons()[k], 0, 0x27 * k, 0x25, 0x25);
			cut(self.icons()[k], 0xe6, 0x13 * k, 0x12, 0x12);
		}
		done();
	}
	whole(globals::str_art_diplomacy_box, DiplomacyForm::advice_box_path, self.advice_box());
	// The names, each section of Text\diplomacy.txt until one is missing:
	// the AI's moods, the categories, and the items of those whose items
	// have names of their own (one name for all of the players' three).
	const uint32_t words = resolve(globals::str_diplomacy_file);
	copy_str(c, self.paths()[DiplomacyForm::words_path].addr, words);
	const auto open = [&](uint32_t section) { return call_at(c, depth, civ3_text_open, {words, section}) == 0; };
	const auto name = [&] {
		call_at(c, depth, civ3_text_read_line);
		return call_at(c, depth, civ3_text_read_field_pooled);
	};
	// A list made anew of `count` items, each with its line's name, or all
	// with one line's.
	const auto list = [&](auto items, uint32_t count, bool one) {
		if (items.get()) direct_at<crt::operator_delete>(c, depth, gaddr<void>(items.get()));
		items.set(direct_at<crt::operator_new>(c, depth, count * static_cast<uint32_t>(sizeof(TradableItemLayout))).addr);
		if (one) {
			const uint32_t shared = name();
			for (uint32_t k = 0; k < count; ++k) items[k].label().set(shared);
		} else {
			for (uint32_t k = 0; k < count; ++k) items[k].label().set(name());
		}
	};
	const auto names = [&] {
		if (!open(globals::str_anger_at_levels)) return;
		for (uint32_t k = 0; k < 5; ++k) self.moods()[k].set(name());
		if (!open(globals::str_headings)) return;
		list(self.categories(), 11, false);
		if (!open(globals::str_agreements)) return;
		list(self.items()[0], 3, false);
		if (!open(globals::str_alliances)) return;
		list(self.items()[1], 32, true);
		if (!open(globals::str_embargoes)) return;
		list(self.items()[2], 32, true);
		if (!open(globals::str_maps)) return;
		list(self.items()[3], 2, false);
		if (!open(globals::str_communications)) return;
		list(self.items()[4], 32, true);
		if (!open(globals::str_gold)) return;
		list(self.items()[7], 2, false);
		call_at(c, depth, civ3_text_close);
	};
	names();
	method_at(c, depth, civ3_surface_destruct, surface);
}

} // namespace civ3::ui

CIV3_ADAPTER(diplomacy_form_load_art, civ3::ui::diplomacy_form_load_art);
