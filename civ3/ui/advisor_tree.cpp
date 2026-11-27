// The tech tree (civ3/include/civ3/ui/advisor_tree.h).

#include "platform/lifetime.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/ui/native/choice_grid.h"
#include "civ3/ui/image_strings.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/received.h"
#include "civ3/crt/host.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/text_helpers.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/biq/era.h"
#include "civ3/engine/native/drawing_helpers.h"
#include "civ3/game/unit_state.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/game/audio.h"
#include "civ3/guest/code.h"
#include "civ3/ui/native/screen_statics.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/ui/native/error_message.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/native/advisor_tree.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/paths.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/civilopedia_entry.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/popup.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_LITERAL(str_art_non_required, char[260], "art\\Advisors\\non_required.pcx");
CIV3_LITERAL(str_art_non_required_shadow, char[260], "art\\Advisors\\non_required_shadow.pcx");
CIV3_LITERAL(str_art_science_nav, char[260], "art\\tech chooser\\scienceNAV.pcx");
CIV3_LITERAL(str_art_tech_boxes, char[260], "art\\Advisors\\techboxes.pcx");
CIV3_STRING(str_tech_already_learned, "TECH_ALREADY_LEARNED");
CIV3_STRING(str_tech_already_learned_stealing, "TECH_ALREADY_LEARNED_STEALING");
CIV3_STRING(str_tech_button_labels, "TECH_BUTTON_LABELS");
CIV3_STRING(str_tech_debug_player, "%d:<%s> ");
CIV3_STRING(str_tech_has_not_learned, "TECH_HAS_NOT_LEARNED");
CIV3_STRING(str_tech_must_select_for_research, "TECH_MUST_SELECT_FOR_RESEARCH");
CIV3_STRING(str_tech_must_select_for_stealing, "TECH_MUST_SELECT_FOR_STEALING");
CIV3_STRING(str_tech_theft_confirmation, "TECH_THEFT_CONFIRMATION");

} // namespace source_literals
} // namespace

#include "platform/input.h"
#include "civ3/net/layer.h"
#include "platform/timer.h"
#include "civ3/crt/format.h"
#include "civ3/net/senders.h"
#include "civ3/ui/advisor_tree.h"

#include "civ3/engine/flc.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/game_popup.h"

#include <charconv>
#include <cstring>

namespace civ3::ui {

namespace {

enum TreeFont : uint32_t { title_font, era_font, research_font, flagged_research_font, flagged_font, tech_font, heading_font };

CIV3_GLOBAL(explosion_filter, explosion_shade_tables, gaddr<uint8_t>);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// A game's slots of the form that says which advisor it is, and its
// surface's jgl surface, whose slots give its sizes and colours.
// The global advisors' window's surface and two strings of its own: the
// leader's name and the country's, set when it opens [guess].

Player shown(TechTree self) { return player(self.player().get()); }

bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }

// The debug bit, which a network game ignores (and clears, where it asks
// again).
bool debugging() { return !multiplayer() && (the_game().debug_bits() & 4) == 4; }

Bytes string_end(Bytes text) {
	uint32_t n = 0;
	while (text.at<uint8_t>(n)) ++n;
	return text + n;
}

void append(gaddr<char> to, const char* s) { string_end(Bytes(to)).strcpy(s); }
void append_guest(gaddr<char> to, gaddr<char> from) { string_end(Bytes(to)).strcpy(Bytes(from)); }

// Each byte is read before its write, even if the strings overlap.
void copy_string(gaddr<char> to, gaddr<char> from) {
	const Bytes source(from), target(to);
	for (uint32_t k = 0;; ++k) {
		const uint8_t b = source.at<uint8_t>(k);
		target.at<uint8_t>(k) = b;
		if (!b) return;
	}
}

uint32_t length(gaddr<const char> s) { return static_cast<uint32_t>(Bytes(s).str().size()); }

// _stricmp's in the C locale, which the game never leaves: whether they differ.
bool differ_ignoring_case(gaddr<char> a, gaddr<char> b) {
	const auto lower = [](uint8_t ch) { return ch >= 'A' && ch <= 'Z' ? static_cast<uint8_t>(ch + 0x20) : ch; };
	for (uint32_t k = 0;; ++k) {
		const uint8_t x = Bytes(a).at<uint8_t>(k), y = Bytes(b).at<uint8_t>(k);
		if (lower(x) != lower(y)) return true;
		if (!x) return false;
	}
}

// A picture's path, if it isn't the one read last into the buffer at `last`.
gaddr<char> changed_path(gaddr<const char> name, Text<0x104> last) {
	const gaddr<char> path = civ3::paths::scenario_resolve(the_scenario(), name, true);
	if (!differ_ignoring_case(path, last.ptr())) return nullptr;
	copy_string(last.ptr(), path);
	return path;
}

// The label of the era before or after the one shown: a
// label of the game's, a space and the name.
void label_button(TechTree self, Button button, int32_t era_step) {
	const gaddr<const char> label = text_labels()[0x318 / sizeof(uint32_t)].get();
	const gaddr<char> text = civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), label);
	civ3::temp_str().bytes()[0] = 0;
	append_guest(civ3::temp_str().ptr(), text);
	append(civ3::temp_str().ptr(), " ");
	append_guest(civ3::temp_str().ptr(), the_scenario().eras()[self.era().get() + u32(era_step)].name().ptr());
	button_set_text(button.control(), temp_str().ptr().as<const char>());
	button.control().form().window().refresh();
}

// The era buttons' labels: the previous era's, the next's.
void label_back(TechTree self) { label_button(self, self.era_buttons()[0], -1); }
void label_next(TechTree self) { label_button(self, self.era_buttons()[1], 1); }

// A player's leader's title, by government and gender.
void leader_title_param(uint32_t index, Player p) {
	const uint32_t gender = static_cast<uint32_t>(civ3::players::leader_gender(p));
	const gaddr<char> title = civ3::biq::government::leader_title(leader_titles().ptr(), p.government(), static_cast<int32_t>(gender));
	civ3::engine::text_param_string(index, title, -1, -1);
}

// The popup's picture: the tech's icon, which it also keeps where it has no
// list [guess].
void popup_icon(Popup popup, gaddr<Sprite> icon) {
	const Popup form = popup;
	const ChoiceGrid grid = form.choices_storage().grid();
	form.unknown_13d8() = grid.pictures().count() ? gaddr<Sprite>(nullptr) : icon;
	popup_picture_set(grid, icon, gaddr<const char>(nullptr), 0);
}

gaddr<Sprite> tech_icon(TechTree self, int32_t tech) { return self.icons().get().plus(static_cast<int32_t>(tech)); }

// The goals emptied, and the rows' marks of them.
void clear_goals(TechTree self) {
	const TechTree tree = self;
	const Ring ring(tree.ring().get());
	tree.queued() = 0;
	ring.start() = 0;
	ring.count() = 0;
	ring.changed() = 1;
	const auto n = the_scenario().tech_count().get();
	for (int32_t k = 0; k < n; ++k) tree.rows()[u32(k)].goal() = 0;
}

// What its era's buttons need after the era changed.
void era_changed(TechTree self) {
	civ3::ui::tech_tree_sync_rows(self);
	civ3::ui::window_refresh(civ3::the_advisors().form());
}

void step_labels(TechTree self) {
	if (self.era().get()) label_back(self);
	if (static_cast<int32_t>(self.era().get()) < 3) label_next(self);
}

} // namespace

// The original's frame: the surface at 0x2c4 below its entry esp.

void tech_tree_load_art(TechTree tree) {
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	const auto read = [&](gaddr<const char> path) { civ3::engine::pcx_read(surface, path, civ3::Palette::none(), 0, 0x100, 2); };
	const auto cut = [&](Sprite sprite, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t a) {
		civ3::engine::sprite_from_surface(sprite, surface, static_cast<int32_t>(x), static_cast<int32_t>(y), static_cast<int32_t>(w), static_cast<int32_t>(h), 1, a);
	};
	const auto done = [&] { civ3::engine::surface_release(surface); };
	civ3::engine::surface_construct(surface);
	if (const gaddr<char> path = changed_path(::source_literals::str_art_science_nav.ptr(), tree.art_paths()[0])) {
		read(path);
		for (uint32_t k = 0; k < 3; ++k) cut(tree.nav_sprites()[k], 1, 1 + k * 0x22, 0x80, 0x21, 1);
		cut(tree.nav_sprites()[3], 1, 0x67, 0x2c, 9, 1);
		cut(tree.nav_sprites()[4], 0x2e, 0x67, 0x2c, 9, 1);
		done();
	}
	if (const gaddr<char> path = changed_path(::source_literals::str_art_tech_boxes.ptr(), tree.art_paths()[1])) {
		read(path);
		// Four eras, of four kinds of box, each in four states.
		for (uint32_t era = 0; era < 4; ++era) {
			const uint32_t y = 0x54 + era * 0x165;
			for (uint32_t kind = 0; kind < 4; ++kind) {
				const uint32_t at = era + kind * 4, x = 1 + kind * 0xbd;
				cut(tree.boxes()[at], x, y - 0x53, 0xbd, 0x53, 1);
				cut(tree.boxes()[at + 16], x, y, 0xbd, 0x53, 1);
				cut(tree.boxes()[at + 32], x, y + 0x53, 0xbd, 0x6b, 1);
				cut(tree.boxes()[at + 48], x, y + 0xbe, 0xbd, 0x53, 1);
			}
		}
		done();
	}
	if (const gaddr<char> path = changed_path(::source_literals::str_art_non_required.ptr(), tree.art_paths()[2])) {
		read(path);
		cut(tree.nav_sprites()[5], 1, 1, 0x1a, 0x1a, 0);
		done();
	}
	if (const gaddr<char> path = changed_path(::source_literals::str_art_non_required_shadow.ptr(), tree.art_paths()[3])) {
		read(path);
		const engine::WindowSurface picture = civ3::cast<civ3::engine::WindowSurface>(surface.jgl_surface().get());
		const uint32_t h = picture ? picture.height() : 0;
		const uint32_t w = surface.jgl_surface().get() ? civ3::cast<civ3::engine::WindowSurface>(surface.jgl_surface().get()).width() : 0;
		cut(tree.nav_sprites()[6], 1, 1, w - 1, h - 1, 0);
		done();
	}
	civ3::engine::surface_destruct(surface);
}

void tech_tree_build(TechTree tree) {
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::engine::surface_construct(surface);
	if (const gaddr<TechRow> rows = tree.rows().get()) {
		civ3::crt::operator_delete(rows);
		tree.rows().set(0);
	}
	const auto techs = [&] { return the_scenario().tech_count().get(); };
	if (const int32_t n = techs()) {
		const gaddr<void> rows = civ3::crt::operator_new(u32(n) * sizeof(TechRowLayout));
		if (rows) {
			for (int32_t k = 0; k < n; ++k) {
				const TechRow row = TechRow(rows.as<TechRow>().plus(k));
				row.off_chart() = 1;
				row.hovered() = 0;
				row.goal() = 0;
				row.units() = 0;
				row.order() = -1;
				row.player() = ~0u;
				row.rows().set(nullptr);
				row.tech() = ~0u;
			}
		}
		tree.rows().set(rows.as<TechRow>());
	}
	civ3::ui::tech_tree_count_rows(tree);
	if (const Sprite icons = *tree.icons()) {
		icons.delete_vector(3);
		tree.icons().set(nullptr);
	}
	if (const int32_t n = techs()) {
		const gaddr<void> block = civ3::crt::operator_new(u32(n) * Sprite::size + civ3::SpriteArray::header_size);
		gaddr<Sprite> icons = nullptr;
		if (block) {
			// The array's count, before its sprites, for its vector delete.
			deref(block.as<uint32_t>()) = u32(n);
			icons = (block.as<uint8_t>() + civ3::SpriteArray::header_size).as<Sprite>();
			civ3::crt::eh_vector_constructor_iterator(icons, Sprite::size, n, ::civ3::code_of<&civ3::engine::sprite_construct>(), ::civ3::code_of<&civ3::engine::sprite_destruct>());
		}
		tree.icons().set(icons);
	}
	if (tree.icons().get()) {
		// Each tech's icon, from the file its PediaIcons entry names.
		for (int32_t k = 0; k < techs(); ++k) {
			const gaddr<char> list = civ3::paths::scenario_resolve(the_scenario(), ::civ3::source_literals::str_pedia_icons.ptr(), true);
			const gaddr<char> entry = the_scenario().techs()[u32(k)].civilopedia().ptr();
			if (!civ3::engine::text_open(list, entry)) {
				const gaddr<char> line = civ3::engine::text_read_line();
				const gaddr<char> path = civ3::paths::scenario_resolve(the_scenario(), line, true);
				civ3::engine::pcx_read(surface, path, civ3::Palette::none(), 0, 0x100, 2);
				civ3::engine::sprite_from_surface(tree.icons()[u32(k)], surface, 0, 0, 0x20, 0x20, 1, 1);
			} else {
				const gaddr<char> file = civ3::paths::scenario_resolve(the_scenario(), ::civ3::source_literals::str_pedia_icons.ptr(), true);
				civ3::engine::text_param_string(0, file, -1, -1);
				civ3::engine::text_param_string(1, the_scenario().techs()[u32(k)].civilopedia().ptr(), -1, -1);
				civ3::ui::error_message(::civ3::source_literals::str_pedia_icons_missing_entry.ptr(), 1);
			}
		}
		civ3::engine::surface_release(surface);
	}
	civ3::ui::tech_tree_load_art(tree);
	civ3::engine::surface_destruct(surface);
}

void tech_tree_read_labels(TechTree tree) {
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::engine::text_reader_construct(reader);
	if (const gaddr<char> path = changed_path(::civ3::image_strings::tech_labels_file().get(), tree.art_paths()[4])) {
		civ3::engine::text_reader_init(reader, 0x104);
		civ3::engine::text_reader_open(reader, path, ::source_literals::str_tech_button_labels.ptr());
		for (uint32_t k = 0; k < 4; ++k) {
			const gaddr<char> line = civ3::engine::text_reader_read_line(reader);
			civ3::crt::strncpy_msvc(tree.labels()[k].ptr(), line, 0x103);
			tree.labels()[k].bytes()[0x103] = 0;
		}
		civ3::engine::text_reader_close(reader);
	}
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	civ3::engine::text_reader_base_destruct(reader);
}

void tech_tree_make_buttons(TechTree tree) {
	const TechTree self = tree;
	static constexpr struct { uint32_t x, y; } places[2] = {{0xe5, 0x2d8}, {0x2a0, 0x2d8}};
	for (uint32_t k = 0; k < 2; ++k) {
		const Button button = tree.era_buttons()[k];
		const Sprite size = tree.nav_sprites()[k];
		button_create(button, tree.labels()[k * 2].ptr().as<const char>(), static_cast<int32_t>(k), static_cast<int32_t>(places[k].x), static_cast<int32_t>(places[k].y), size.width().get(), size.height().get(), self.ptr(), 0u);
		for (uint32_t i = 0; i < 3; ++i) button.images()[i] = tree.nav_sprites()[i];
		engine::surface_set_font(button.control().form().surface(), *tree.fonts()[title_font], DrawingFont::none(), DrawingFont::none(), DrawingFont::none());
		button.control().form().window().refresh();
		button_set_tooltip(button, tree.labels()[k * 2 + 1].ptr().as<const char>());
		button.control().form().window().close();
	}
	const Button close = tree.close();
	button_create(close, gaddr<const char>(nullptr), 0x17, 0x3b8, 0x2ce, 0x48, 0x30, self.ptr(), 0u);
	for (uint32_t i = 0; i < 3; ++i) close.images()[i] = advisor_close_sprites()[i];
	const gaddr<const char> label = text_labels()[0x6f0 / sizeof(uint32_t)].get();
	civ3::temp_str().bytes()[0] = 0;
	append_guest(civ3::temp_str().ptr(), civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), label));
	civ3::ui::button_set_tooltip(close, civ3::temp_str().ptr());
	close.control().form().window().close();
}

bool tech_tree_can_close(TechTree tree) {
	const Popup popup(civ3::ui::get_popup_form());
	civ3::engine::tooltip_hide();
	const auto thief = [&] { return tree.thief().get(); };
	const auto ring = [&] { return Ring(tree.ring().get()); };
	const auto all_known = [&](Player p) { return p.tech_count() >= the_scenario().dated_tech_count().get(); };
	bool ask = false;
	if (!multiplayer()) {
		if (thief() != -1) {
			ask = !tree.stole().get() && !all_known(player(u32(thief())));
		} else if (ring().count() == 0 && !all_known(shown(tree))) {
			ask = static_cast<uint32_t>(civ3::players::research_income(shown(tree))) != 0;
		}
	}
	if (ask) {
		const auto flags = [&] { return multiplayer() ? 0x4000u : 0u; };
		gaddr<const char> key;
		if (thief() == -1) {
			const Player me = shown(tree);
			leader_title_param(0, me);
			const gaddr<char> era = civ3::biq::researcher_name(the_scenario(), u32(me.era()));
			civ3::engine::text_param_string(1, era, -1, -1);
			key = ::source_literals::str_tech_must_select_for_research.ptr();
		} else {
			leader_title_param(0, player(u32(thief())));
			civ3::engine::text_param_string(1, tree.target_city()->name().ptr(), -1, -1);
			key = ::source_literals::str_tech_must_select_for_stealing.ptr();
		}
		civ3::ui::popup_form_set_text(popup, civ3::script_path().ptr(), key, -1, gaddr<const char>(nullptr), flags(), gaddr<Window>(nullptr));
		civ3::ui::popup_show(popup, 0, 0);
		return false;
	}
	if (thief() != -1) {
		tree.shown_player() = ~0u;
		tree.thief() = -1;
		tree.target_city() = nullptr;
		return true;
	}
	// Goals it has come to know are dropped.
	for (int32_t k = 0; k < ring().count(); ++k) {
		const int32_t tech = ring().items()[u32((ring().start() + k) % 256)];
		if (civ3::players::has_tech(shown(tree), tech)) {
			ring_remove_at(ring(), k);
			--k;
		}
	}
	if (ring().count() != 0) {
		const int32_t first = ring().items()[u32(ring().start() % 256)];
		if (first != shown(tree).research())
			civ3::players::set_research(shown(tree), first);
	}
	if (!ring().changed()) return true;
	if (multiplayer()) civ3::ui::mp_send_goals(civ3::the_mp_object(), static_cast<int32_t>(tree.player().get()));
	ring().changed() = 0;
	return true;
}

bool tech_tree_show(TechTree tree) {
	const Advisor self = tree.as<Advisor>();
	tree.stole() = 0;
	const uint32_t wanted = tree.shown_player().get();
	tree.player() = wanted == ~0u ? static_cast<uint32_t>(civ3::the_main_screen().screen_player().get()) : wanted;
	civ3::ui::tech_tree_count_rows(tree);
	const Player me = shown(tree);
	tree.ring().set(me.research_goals());
	me.research_goals().changed() = 0;
	tree.era() = u32(me.era());
	tech_tree_read_labels(tree);
	tech_tree_make_buttons(tree);
	step_labels(tree);
	civ3::ui::tech_tree_sync_rows(tree);
	if (static_cast<int32_t>(self.kind()) != 6) {
		civ3::game::play_sound_effect(0x15);
		tree.advisor().said_at() = platform::timer::milliseconds();
		tree.advisor().fading() = 0;
		civ3::ui::advisor_advice(civ3::the_advisor_words(), static_cast<int32_t>(self.kind()));
	}
	return static_cast<int32_t>(self.kind()) != 6;
}

void tech_tree_paint(TechTree tree) {
	const Form self = tree.as<Form>();
	// The rectangles and the two texts, where the original's frame has them.

	civ3::storage_t<char[0x104]> text_storage{};
	civ3::storage_t<char[0x104]> entry_storage{};
	const Text<0x104> text = civ3::local_view<char[0x104]>(text_storage), entry = civ3::local_view<char[0x104]>(entry_storage);
	civ3::storage_t<Clip> line_storage{};
	civ3::storage_t<Clip> heading_storage{};
	const Clip line = civ3::local_view<Clip>(line_storage), heading = civ3::local_view<Clip>(heading_storage);
	const Surface surface = self.surface();
	const auto rect = [](Clip area, int32_t top, int32_t bottom) {
		area.left() = 0xf7;
		area.top() = top;
		area.right() = 0x309;
		area.bottom() = bottom;
	};
	const auto font = [&](TreeFont index) {
		civ3::engine::surface_set_font(surface, *tree.fonts()[index], civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
		civ3::engine::surface_set_style0(surface, tree.text_colour().get(), ~0u, 2, 2);
	};
	const engine::WindowSurface jgl = civ3::cast<engine::WindowSurface>(surface.jgl_surface().get());
	engine::form_clear(self, jgl ? jgl.clear_colour() : 0xff);
	for (int32_t k = 0; k < the_scenario().tech_count().get(); ++k)
		if (!tree.rows()[u32(k)].off_chart().get())
			civ3::ui::tech_tree_draw_box(tree, k);
	font(heading_font);
	// The heading, its two names in the language's order, upper case and
	// spread out.
	text.bytes()[0] = 0;
	const gaddr<char> name = civ3::the_advisors().tab_names()[5].ptr(), country = civ3::the_advisors().tab_names()[6].ptr();
	if (snippet_state::language().get() == 4) {
		append(text.ptr(), " ");
		append_guest(text.ptr(), country);
		append(text.ptr(), ":  ");
		append_guest(text.ptr(), name);
	} else {
		append_guest(text.ptr(), name);
		append(text.ptr(), " ");
		append_guest(text.ptr(), country);
	}
	for (uint32_t at = 0; const uint8_t ch = text.bytes()[at]; ++at)
		if (ch >= 'a' && ch <= 'z') text.bytes()[at] = static_cast<uint8_t>(ch - 0x20);
	civ3::engine::text_spread(text.ptr(), 0x104, 0x20, 2);
	rect(heading, 0x15, 0x2f);
	const Surface background = the_advisors().form().surface();
	const engine::WindowSurface back = civ3::cast<engine::WindowSurface>(background.jgl_surface().get());
	const uint32_t back_width = back ? back.width() : 0;
	civ3::engine::surface_copy_same_area(background, surface, 0, 0x15, back_width, 0x1a);
	engine::surface_draw_text_in_rect(surface, text.ptr().as<const char>(), heading, static_cast<int32_t>(length(text.ptr())));
	// With the debug bit, the players in the game, eight to a line.
	if (debugging()) {
		int32_t p = 1;
		uint32_t top = 0x33;
		do {
			rect(line, top, top + 0x1a);
			text.bytes()[0] = 0;
			append(text.ptr(), "Players:");
			int32_t listed = 0;
			for (; p < 32; ++p) {
				const Player other = player(u32(p));
				if (!(the_game().player_bits() & (1u << (other.id() & 31)))) continue;
				if (++listed > 8) break;
				const biq::Civilization civ = the_scenario().civilizations()[u32(other.race())];
				const gaddr<const char> noun = civ.get_noun();
				civ3::crt::format(entry.ptr(), ::source_literals::str_tech_debug_player.ptr(), static_cast<int32_t>(u32(p)), civ3::crt::string_arg(noun));
				append_guest(text.ptr(), entry.ptr());
			}
			font(title_font);
			engine::surface_draw_text_in_rect(surface, text.ptr().as<const char>(), line, static_cast<int32_t>(length(text.ptr())));
			top += 0x1e;
		} while (p < 32);
	}
	// The era's name, centred on its background.
	font(era_font);
	const gaddr<char> era_name = the_scenario().eras()[tree.era().get()].name().ptr();
	const engine::WindowSurface mine = civ3::cast<civ3::engine::WindowSurface>(surface.jgl_surface().get());
	const int32_t width = mine ? static_cast<int32_t>(mine.width()) : 0;
	const uint32_t height = civ3::engine::surface_baseline_height(surface);
	const uint32_t text_width = civ3::engine::surface_text_width(surface, civ3::gaddr<const char>(era_name));
	const auto half = (width - static_cast<int32_t>(civ3::engine::surface_text_width(surface, civ3::gaddr<const char>(era_name)))) / 2;
	civ3::engine::surface_copy_same_area(background, surface, u32(half), 0x2d8, text_width, height * 2);
	engine::surface_draw_text_centered(surface, gaddr<const char>(era_name), 0, 0x2d8, 0x400, static_cast<int32_t>(length(era_name)));
	const auto show = [&](Button button, bool on) {
		if (on)
			button.control().form().window().open(0);
		else
			button.control().form().window().close();
	};
	show(tree.era_buttons()[1], static_cast<int32_t>(tree.era().get()) < 3);
	show(tree.era_buttons()[0], static_cast<int32_t>(tree.era().get()) > 0);
	show(tree.close(), true);
	if (civ3::engine::window_shown(tree.era_buttons()[0].control().form().window())) {
		const uint32_t x = 0xe5 - u32(tree.nav_sprites()[3].width());
		civ3::engine::sprite_draw(tree.nav_sprites()[3], surface, x, 0x2e4, civ3::Palette::none());
	}
	if (civ3::engine::window_shown(tree.era_buttons()[1].control().form().window()))
		civ3::engine::sprite_draw(tree.nav_sprites()[4], surface, u32(tree.nav_sprites()[0].width()) + 0x2a0, 0x2e4, civ3::Palette::none());
	civ3::ui::advisor_draw(self.as<civ3::Advisor>());
}

int32_t tech_tree_key(TechTree tree, int32_t character, int32_t key) {
	const auto refresh = [&] {
		era_changed(tree);
		return 1;
	};
	if (debugging() && (character == '+' || character == '=')) {
		if (u32(tree.thief().get()) != ~0u) return 1;
		clear_goals(tree);
		const Player me = shown(tree);
		civ3::players::set_research(me, -1);
		for (int32_t k = 0; k < the_scenario().tech_count().get(); ++k) {
			if (tree.rows()[u32(k)].off_chart().get()) continue;
			if (civ3::players::has_tech(me, k)) continue;
			civ3::players::unlock_technology(me, k, 0, 1, 1);
		}
		return refresh();
	}
	switch (key) {
	case 0x25: // VK_LEFT
	case 100:  // VK_NUMPAD4
		if (!civ3::engine::window_shown(tree.era_buttons()[0].control().form().window())) return 1;
		if (!tree.era().get()) return 1;
		break;
	case 0x27: // VK_RIGHT
	case 0x66: // VK_NUMPAD6
		if (!civ3::engine::window_shown(tree.era_buttons()[1].control().form().window())) return 1;
		if (tree.era().get() == u32(the_scenario().era_count())) return 1;
		break;
	default:
		return 0;
	}
	tree.era() = tree.era().get() + (key == 0x25 || key == 100 ? ~0u : 1u);
	step_labels(tree);
	return refresh();
}

void tech_tree_click(TechTree tree, int32_t x, int32_t y) {
	const Advisor self = tree.as<Advisor>();
	// The theft's confirmation, on the stack where the original's frame has it.
	const Popup popup(civ3::ui::get_popup_form());
	civ3::ui::advisor_click(self, x, y);
	const auto hit = civ3::ui::tech_tree_hit(tree, x, y);
	if (hit == -1) return;
	civ3::engine::tooltip_hide();
	civ3::game::play_sound_effect(0x1e);
	const uint32_t tech = u32(hit);
	const auto thief_at = [&] { return u32(tree.thief().get()); };
	const auto has = [&] { return static_cast<uint8_t>(civ3::players::has_tech(shown(tree), static_cast<int32_t>(tech))) != 0; };
	const auto flags = [&] { return static_cast<uint8_t>(civ3::net::is_multiplayer()) ? 0x4000u : 0u; };
	const auto title = [&](Player p) {
		const uint32_t gender = static_cast<uint32_t>(civ3::players::leader_gender(p));
		const gaddr<char> name = civ3::biq::government::leader_title(leader_titles().ptr(), p.government(), static_cast<int32_t>(gender));
		civ3::engine::text_param_string(0, name, -1, -1);
	};
	const auto refuse = [&](gaddr<const char> key, bool directly) {
		const uint32_t f = flags();
		if (directly)
			civ3::ui::popup_form_set_text(popup, civ3::script_path().ptr(), key, -1, gaddr<const char>(nullptr), f, gaddr<Window>(nullptr));
		else
			popup.set_script_text(civ3::script_path().ptr(), key, -1, 0, f, 0);
		popup_icon(popup, tech_icon(tree, hit));
		civ3::ui::popup_show(popup, 0, 0);
	};
	if (thief_at() == ~0u) {
		if (has()) {
			title(shown(tree));
			refuse(::source_literals::str_tech_already_learned.ptr(), true);
			return;
		}
		if (static_cast<int32_t>(tree.era().get()) > shown(tree).era()) return;
		if (!(platform::input::asynchronous_key_state(0x10) >> 8 & 0xff)) clear_goals(tree);
		tech_row_queue(tree.rows()[tech], tree.queued().ptr().as<uint32_t>(), *tree.ring());
		civ3::ui::window_refresh(civ3::the_advisors().form());
		return;
	}
	const auto can = [&] { return static_cast<uint32_t>(civ3::players::can_research(player(thief_at()), static_cast<int32_t>(tech))) != 0; };
	if (!(can() && has())) {
		const Player thief = player(thief_at());
		const bool known = has();
		title(thief);
		if (known) {
			refuse(::source_literals::str_tech_already_learned_stealing.ptr(), false);
			return;
		}
		const Player victim = shown(tree);
		engine::text_param_string(1u, players::leader_title(victim).as<const char>(), -1, -1);
		engine::text_param_string(2u, players::leader_name(victim).as<const char>(), -1, -1);
		refuse(::source_literals::str_tech_has_not_learned.ptr(), false);
		return;
	}
	civ3::storage_t<GamePopup> ask_storage{};
	const GamePopup ask = civ3::local_view<GamePopup>(ask_storage);
	construct_game_popup(ask);
	const uint32_t link = static_cast<uint32_t>(civ3::ui::civilopedia_link(civ3::the_civilopedia(), static_cast<int32_t>(tech), 6));
	civ3::engine::text_param_link(0, the_scenario().techs()[tech].name().ptr(), static_cast<int32_t>(link));
	title(player(thief_at()));
	ask.as<Popup>().set_script_text(civ3::script_path().ptr(), ::source_literals::str_tech_theft_confirmation.ptr(), -1, 0, 0x40, 0);
	popup_icon(ask.as<Popup>(), tech_icon(tree, hit));
	if (civ3::ui::popup_show(ask.as<civ3::Popup>(), 0, 0) >= 0) {
		const uint32_t index = thief_at();
		tree.stole() = 1;
		if (civ3::engine::window_shown(civ3::the_advisors().form().window()) &&
		    static_cast<uint8_t>(civ3::ui::advisors_can_close(civ3::the_advisors()))) {
			::civ3::the_advisors().form().window().end_modal();
			civ3::ui::window_close(civ3::the_advisors().form().window());
		}
		const Player thief = player(index);
		if (static_cast<uint32_t>(thief.research()) == tech) {
			// The TECH_ACQUIRED popup (0x005625d0) names the civilization
			// from which it stole the advance it was researching.
			thief.tech_acquired_pending().set(1);
			const gaddr<char> noun = civ3::players::civ_noun(shown(tree));
			copy_string(thief.tech_acquired_first_source().ptr(), noun);
			thief.tech_acquired_second_source().bytes()[0] = 0;
			thief.acquired_tech().set(static_cast<int32_t>(tech));
		}
		if (civ3::net::is_multiplayer())
			net::unlock_technology(the_mp_object(), index, tech, 0, 1, 1);
		else
			civ3::players::unlock_technology(thief, static_cast<int32_t>(tech), 0, 1, 1);
	}
	destroy_game_popup(ask);
}

void tech_tree_right_click(TechTree tree, int32_t x, int32_t y) {
	civ3::engine::tooltip_hide();
	const auto hit = civ3::ui::tech_tree_hit(tree, x, y);
	if (hit == -1) return;
	const uint32_t tech = u32(hit);
	if ((platform::input::asynchronous_key_state(0x10) >> 8 & 0xff) && debugging()) {
		const Player me = shown(tree);
		if (civ3::players::has_tech(me, static_cast<int32_t>(tech))) return;
		civ3::players::unlock_technology(me, static_cast<int32_t>(tech), 0, 1, 1);
		civ3::ui::window_refresh(civ3::the_advisors().form());
		return;
	}
	const uint32_t link = static_cast<uint32_t>(civ3::ui::civilopedia_link(civ3::the_civilopedia(), static_cast<int32_t>(tech), 6));
	civ3::ui::civilopedia_show_entry(civ3::the_civilopedia(), static_cast<int32_t>(link), 1);
}

void tech_tree_describe(TechTree tree, int32_t tech) {
	const Form self = tree.as<Form>();
	// The tip's rectangle, where the original's frame has it.
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	const uint32_t index = u32(tech);
	const Text<0x400> tip_text = tree.tip();
	const gaddr<char> tip = tip_text.ptr();
	const TechRow row = [&] { return tree.rows()[index]; }();
	tip_text.bytes()[0] = 0;
	if (row.goal().get()) {
		char digits[12];
		*std::to_chars(digits, digits + sizeof digits - 1, row.order().get()).ptr = 0;
		append(tip, digits);
		append(tip, ".");
	}
	const biq::Tech record = the_scenario().techs()[index];
	append_guest(tip, record.name().ptr());
	if (u32(tree.thief().get()) == ~0u && static_cast<uint32_t>(civ3::players::can_research(shown(tree), static_cast<int32_t>(index)))) {
		const TechRow now = tree.rows()[index];
		if (!now.goal().get() || now.order().get() == 1) {
			append(tip, " ");
			append(tip, "(");
			civ3::players::research_turns_text(shown(tree), tip, static_cast<int32_t>(index), true);
			append(tip, ")");
		}
	}
	// The box's style, by how many things the tech gives.
	const auto things = tree.rows()[index].units().get();
	const uint32_t style = things <= 1 ? 0 : things <= 3 ? 1 : things == 4 ? 3 : 2;
	static constexpr int32_t room[4] = {0x58, 0x8a, 0x8c, 0xae};
	const auto wide = static_cast<int32_t>(engine::surface_text_width(self.surface(), gaddr<const char>(tip)));
	if (wide + 10 <= room[style]) return;
	const uint32_t box = (style << 4) + tree.era().get();
	const int32_t w = tree.boxes()[box].width().get(), h = tree.boxes()[box].height().get();
	const int32_t top = (civ3::the_scenario().screen_height().get() - 0x300) / 2 + record.y().get();
	const int32_t left = (civ3::the_scenario().screen_width().get() - 0x400) / 2 + record.x().get();
	rect.left() = left;
	rect.top() = top;
	rect.right() = left + w;
	rect.bottom() = top + h;
	civ3::engine::window_show_tip(self.as<civ3::Window>(), tip, rect);
}

void tech_tree_move(TechTree tree, int32_t x, int32_t y) {
	const Form self = tree.as<Form>();
	civ3::ui::advisor_mouse_move(self.as<civ3::Advisor>(), x, y);
	const auto hit = civ3::ui::tech_tree_hit(tree, x, y);
	const auto mark = [&](int32_t tech, uint8_t on) {
		tree.rows()[u32(tech)].hovered() = on;
		civ3::ui::tech_tree_draw_box(tree, tech);
		engine::window_blit(self);
	};
	if (hit != tree.hovered().get()) {
		civ3::engine::tooltip_hide();
		if (const int32_t old = tree.hovered().get(); old != -1) mark(old, 0);
		if (hit != -1) {
			if (static_cast<uint32_t>(civ3::players::can_research(shown(tree), hit)) || debugging()) {
				civ3::temp_str().bytes()[0] = 0;
				append(civ3::temp_str().ptr(), "SCIENCEADVICETECH");
				char digits[12];
				*std::to_chars(digits, digits + sizeof digits - 1, hit).ptr = 0;
				append(civ3::temp_str().ptr(), digits);
				tree.advisor().said_at() = platform::timer::milliseconds();
				tree.advisor().fading() = 0;
				civ3::ui::advisor_say_key(civ3::the_advisor_words(), static_cast<int32_t>(self.as<Advisor>().kind()), civ3::temp_str().ptr());
				civ3::ui::window_refresh(self);
			}
			tech_tree_describe(tree, hit);
			civ3::game::play_sound_effect(0xf);
			if (engine::feedback_on()) engine::feedback_play(::civ3::source_literals::str_mouseoverleftright.ptr());
			mark(hit, 1);
		}
		tree.hovered() = hit;
	}
	civ3::ui::advisors_hover_tabs(civ3::the_advisors(), x, y);
}

void ring_remove_at(Ring ring, int32_t index) {
	for (int32_t k = index; k < ring.count(); ++k)
		ring.items()[u32((ring.start() + k) % 256)] = ring.items()[u32((ring.start() + k + 1) % 256)].get();
	ring.changed() = 1;
	ring.count() = ring.count() - 1;
}

void tech_tree_button(TechTree tree, int32_t id) {
	const Window self = tree.as<Window>();
	if (id == 0x17) {
		self.parent()->window().invoke_button(0);
		return;
	}
	if (id != 0 && id != 1) return;
	civ3::game::play_sound_effect(0xc);
	const uint32_t era = tree.era().get();
	if (era != (id == 0 ? 0 : u32(the_scenario().era_count()))) {
		tree.era() = id == 0 ? era - 1 : era + 1;
		step_labels(tree);
		era_changed(tree);
	}
	self.refresh();
}

void tech_tree_free(TechTree tree) {
	if (const Sprite icons = *tree.icons()) {
		icons.delete_vector(3);
		tree.icons().set(0);
	}
	if (const gaddr<TechRow> rows = tree.rows().get()) {
		civ3::crt::operator_delete(rows);
		tree.rows().set(0);
	}
}

void tech_tree_reset(TechTree tree) {
	tree.advisor().said_at() = 0;
	tree.advisor().faded_at() = 0;
	tree.advisor().fade() = 0;
	tree.advisor().fading() = 0;
	// RGB555's colours: the original asks jgl's IsRGB565 (slot 0xb4) for
	// each, even black, which answers 0 (jgl/include/jgl/surface.h,
	// SurfaceFormat).
	tree.hover_colour() = 0x80005960;
	tree.text_colour() = 0x80000000;
	tree.colours()[1] = 0x800018a5;
	tree.colours()[3] = 0x800014d2;
	tree.colours()[2] = engine::color_from_rgb(0x82u, 0x7bu, 0u);
	tree.colours()[4] = engine::color_from_rgb(0u, 0x73u, 0xb9u);
	static constexpr struct { TreeFont index; uint32_t size, style; } fonts[] = {
	    {title_font, 0xc, 0}, {era_font, 0x18, 0}, {research_font, 0xa, 1}, {flagged_research_font, 0xa, 3},
	    {flagged_font, 0xa, 2}, {tech_font, 0xa, 0}, {heading_font, 0x18, 0}};
	for (const auto& f : fonts) tree.fonts()[f.index] = font_get(f.size, f.style);
}

void tech_row_queue(TechRow row, gaddr<uint32_t> order, Ring ring) {
	if (row.goal().get()) return;
	const uint32_t tech = row.tech().get();
	const Player p = player(row.player().get());
	if (civ3::players::has_tech(p, static_cast<int32_t>(tech))) return;
	row.goal() = 1;
	for (uint32_t k = 0; k < 4; ++k) {
		const int32_t need = the_scenario().techs()[tech].prerequisites()[k].get();
		if (need != -1) tech_row_queue(row.rows()[u32(need)], order, ring);
	}
	ring.items()[u32((ring.start() + ring.count()) % 256)] = static_cast<int32_t>(tech);
	ring.count() = ring.count() + 1;
	ring.changed() = 1;
	Local<uint32_t> queued = deref(order);
	const uint32_t next = queued.get() + 1;
	queued = next;
	row.order() = static_cast<int32_t>(next);
}

void mp_send_goals(MpObject self, int32_t p) {
	// The message, where the original's frame has it. Its kind (0x14) goes out
	// only where the session has others to tell.
	civ3::storage_t<net::GoalsMessage> message_storage{};
	const net::GoalsMessage message = civ3::local_view<net::GoalsMessage>(message_storage);
	const Ring ring = player(u32(p)).research_goals();
	net::message_make(message.head(), net::GoalsMessage::kind, uint32_t{sizeof(net::GoalsMessageLayout)}, 0u, int32_t{net::to_all});
	message.player() = p;
	message.ring_type() = civ3::globals::ring_vtable;
	message.changed() = 1;
	message.start() = ring.start().get();
	message.count() = ring.count().get();
	civ3::bytes_of(message.items()).copy(civ3::bytes_of(ring.items()), sizeof(RingLayout::items));
	if (self.started()) net::message_send(0, message.head(), 8u);
}

int32_t tech_tree_advisor(TechTree) { return 5; }

// The advisors' base, two arrows (0x12e8), a button (0x2090) and two arrays
// of sprites (7 at 0x27b0 and the techs' 64 at 0x28e4), and its vtables;
// its texts empty, its rows' dwords none, its pointers null.
TechTree tech_tree_construct(TechTree tree) {
	const Form self = tree.as<Form>();
	construct_advisor_base(self.as<Advisor>());
	crt::eh_vector_constructor_iterator(tree.era_buttons().ptr(), Button::size, 2, ::civ3::code_of<&civ3::ui::button_construct>(), ::civ3::code_of<&civ3::ui::button_destruct>());
	construct_button(tree.close());
	crt::eh_vector_constructor_iterator(tree.nav_sprites().ptr(), Sprite::size, tree.nav_sprites().count, ::civ3::code_of<&civ3::engine::sprite_construct>(), ::civ3::code_of<&civ3::engine::sprite_destruct>());
	crt::eh_vector_constructor_iterator(tree.boxes().ptr(), Sprite::size, tree.boxes().count, ::civ3::code_of<&civ3::engine::sprite_construct>(), ::civ3::code_of<&civ3::engine::sprite_destruct>());
	self.window().vfptr() = CIV3_VTABLE(tech_tree_vtable);
	self.surface().vfptr() = CIV3_VTABLE(tech_tree_part_vtable);
	tree.stole() = 0;
	for (uint32_t k = 0; k < 4; ++k) tree.labels()[k].bytes()[0] = 0;
	for (uint32_t k = 0; k < 4; ++k) tree.art_paths()[k].bytes()[0] = 0;
	tree.shown_player() = ~0u;
	tree.hover_colour() = ~0u;
	tree.hovered() = -1;
	for (uint32_t k = 0; k < 5; ++k) tree.colours()[k] = ~0u;
	tree.thief() = -1;
	tree.player() = ~0u;
	tree.art_paths()[4].bytes()[0] = 0;
	tree.target_city() = nullptr;
	tree.queued() = 0;
	tree.rows() = nullptr;
	tree.ring() = nullptr;
	tree.icons() = nullptr;
	return tree;
}
void tech_tree_destruct(TechTree tree) {
	const Form self = tree.as<Form>();
	self.window().vfptr() = CIV3_VTABLE(tech_tree_vtable);
	self.surface().vfptr() = CIV3_VTABLE(tech_tree_part_vtable);
	if (const Ptr<Sprite> icons = tree.icons()) {
		icons->delete_vector(3);
		tree.icons() = nullptr;
	}
	if (const gaddr<TechRow> block = tree.rows().get()) {
		crt::operator_delete(gaddr<void>(block));
		tree.rows() = nullptr;
	}
	crt::eh_vector_destructor_iterator(tree.boxes().ptr(), Sprite::size, tree.boxes().count, ::civ3::code_of<&civ3::engine::sprite_destruct>());
	crt::eh_vector_destructor_iterator(tree.nav_sprites().ptr(), Sprite::size, tree.nav_sprites().count, ::civ3::code_of<&civ3::engine::sprite_destruct>());
	destruct_button_inline(tree.close());
	crt::eh_vector_destructor_iterator(tree.era_buttons().ptr(), Button::size, 2, ::civ3::code_of<&civ3::ui::button_destruct>());
	destruct_advisor_base(self.as<Advisor>());
}

TechTree tech_tree_delete(TechTree tree, uint32_t flags) {
	const TechTree self = tree;
	tech_tree_destruct(tree);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return tree;
}

TechTree tech_tree_delete_from_surface(Surface surface, uint32_t flags) {
	return tech_tree_delete(Form::from_surface(surface).as<TechTree>(), flags);
}

Ring player_ring_of(Player player) { return player.research_goals(); }

void tech_tree_sync_rows(TechTree tree) {
	const auto techs = civ3::the_scenario().techs();
	const int32_t count = civ3::the_scenario().tech_count();
	for (int32_t t = 0; t < count; ++t) {
		const gaddr<TechRow> rows = tree.rows().get(), row = rows.plus(static_cast<int32_t>(t));
		TechRow(row).off_chart() = 1;
		TechRow(row).hovered() = 0;
		TechRow(row).goal() = 0;
		TechRow(row).order() = -1;
		TechRow(row).tech() = u32(t);
		TechRow(row).player() = tree.player().get();
		TechRow(row).rows().set(rows);
		const Player shown = player(tree.player().get());
		if (techs[u32(t)].era() == static_cast<int32_t>(tree.era().get()) &&
		    players::tech_reachable(shown, t))
			tree.rows()[u32(t)].off_chart() = 0;
	}
	// The goals, by their order in the player's ring.
	const auto ring = [&] { return Ring(tree.ring().get()); };
	if (!ring().count()) return;
	int32_t k = 0;
	for (; k < ring().count(); ++k) {
		const int32_t tech = ring().items()[u32((ring().start() + k) % 256)];
		if (tech < 0 || tech >= count) continue;
		const TechRow row = tree.rows()[u32(tech)];
		row.order() = u32(k + 1);
		row.goal() = 1;
	}
	tree.queued() = u32(k);
}

void tech_tree_count_rows(TechTree tree) {
	const auto types = civ3::the_scenario().unit_types();
	const auto buildings = civ3::the_scenario().buildings();
	const auto jobs = civ3::the_scenario().worker_jobs();
	for (int32_t t = 0; t < civ3::the_scenario().tech_count(); ++t) {
		// What the tech brings: the unit types of their own that the shown
		// player may build, the buildings it allows, the thirteen worker
		// jobs it allows and the buildings it makes obsolete.
		int32_t n = 0;
		for (int32_t u = 0; u < civ3::the_scenario().unit_type_count(); ++u) {
			if (types[u32(u)].base_type() != -1) continue;
			const Player shown = player(tree.player().get());
			if (players::may_build_unit_type(shown, u, 0) && types[u32(u)].required_tech() == t) ++n;
		}
		const int32_t built = civ3::the_scenario().building_count();
		for (int32_t b = 0; b < built; ++b)
			if (buildings[u32(b)].required_tech() == t) ++n;
		for (uint32_t j = 0; j < 13; ++j)
			if (jobs[j].required_tech() == t) ++n;
		for (int32_t b = 0; b < built; ++b)
			if (buildings[u32(b)].obsolete_by() == t) ++n;
		tree.rows()[u32(t)].units() = u32(n);
	}
}

int32_t tech_tree_hit(TechTree tree, int32_t x, int32_t y) {
	const auto techs = civ3::the_scenario().techs();
	for (int32_t t = 0; t < civ3::the_scenario().tech_count(); ++t) {
		const TechRow row = tree.rows()[u32(t)];
		if (row.off_chart().get()) continue;
		// The box's sprite: by how much the tech brings and the era.
		const auto units = static_cast<int32_t>(row.units().get());
		const int32_t style = units < 2 ? 0 : units < 4 ? 1 : (units == 4) + 2;
		const Sprite box = tree.boxes()[u32(style * 16 + static_cast<int32_t>(tree.era().get()))];
		const int32_t left = techs[u32(t)].x(), top = techs[u32(t)].y();
		if (x < left || x > box.width() + left || y > box.height() + top || y < top) continue;
		const JglSprite jgl = drawing_sprite(box);
		const gaddr<uint8_t> pixels = jgl.pixels();
		if (!pixels) continue;
		// Over the box where its picture is not transparent (0xff).
		const int32_t px = x - techs[u32(t)].x() - box.origin_x(), py = y - techs[u32(t)].y() - box.origin_y();
		const bool over = px >= 0 && px < static_cast<int32_t>(jgl.width()) && py >= 0 &&
		                  py < static_cast<int32_t>(jgl.height()) &&
		                  Bytes(pixels).at<uint8_t>(jgl.pitch() * u32(py) + u32(px)).get() != 0xff;
		jgl.written(1);
		if (over) return t;
	}
	return -1;
}

void tech_tree_draw_icon(TechTree tree, Sprite sprite, UiRect place, int32_t slot, int32_t tech, bool crossed) {
	// Four to a line in a box of four, else three.
	const int32_t per_line = tree.rows()[u32(tech)].units().get() == 4 ? 4 : 3;
	const int32_t x = (slot % per_line) * 0x20 + place.left().get() + slot + 0x32;
	const int32_t y = (slot / per_line + 1) * 0x20 + place.top().get();
	const Surface surface = tree.form().surface();
	civ3::engine::sprite_draw(sprite, surface, u32(x), u32(y), civ3::Palette::none());
	if (!crossed) return;
	// Red, RGB555's: the original asks jgl's IsRGB565 (slot 0xb4) for each
	// line, which answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
	constexpr uint32_t red = 0x80007c00u;
	civ3::engine::surface_draw_line(surface, u32(x), u32(y), u32(x + 0x1f), u32(y + 0x1f), red);
	civ3::engine::surface_draw_line(surface, u32(x), u32(y + 0x1f), u32(x + 0x1f), u32(y), red);
}

void tech_tree_draw_icons(TechTree tree, int32_t tech, UiRect place) {
	const TechTree self = tree;
	// The surface a unit's own picture is read into, where the original's
	// frame has it; the calls go below its frame.
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::engine::surface_construct(surface);
	const Surface target = self ? tree.form().surface() : Surface::none();
	civ3::engine::sprite_draw(tree.icons()[u32(tech)], target, u32(place.left().get() + 0xc), u32(place.top().get() + 0x20), civ3::Palette::none());
	int32_t slot = 0;
	const auto room = [&] { return slot < tree.rows()[u32(tech)].units().get() && slot < 6; };
	const auto icon = [&](Sprite sprite, bool crossed) {
		tech_tree_draw_icon(tree, sprite, place, slot, tech, crossed);
		++slot;
	};
	const auto types = civ3::the_scenario().unit_types();
	const auto buildings = civ3::the_scenario().buildings();
	// The units of their own that the shown player may build: their
	// Civilopedia entry's own picture, else their icon.
	for (int32_t u = 0; u < civ3::the_scenario().unit_type_count(); ++u) {
		if (!room()) break;
		if (types[u32(u)].base_type() != -1) continue;
		if (!static_cast<uint8_t>(civ3::players::may_build_unit_type(shown(tree), u, 0))) continue;
		if (types[u32(u)].required_tech() != tech) continue;
		const auto picture = [&] {
			const uint32_t link = static_cast<uint32_t>(civ3::ui::civilopedia_link(civ3::the_civilopedia(), u, 9));
			const CivilopediaEntry entry = the_civilopedia().entry(static_cast<int32_t>(link));
			return civ3::ui::civilopedia_entry_small_picture(entry);
		};
		if (!Bytes(picture()).at<uint8_t>(0)) {
			icon(the_unit_icons()[u32(types[u32(u)].icon())], false);
			continue;
		}
		const gaddr<void> block = civ3::crt::operator_new(Sprite::size);
		const Sprite sprite = block ? civ3::engine::sprite_construct(Sprite(block.as<Sprite>())) : Sprite::none();
		const gaddr<char> path = civ3::paths::scenario_resolve(the_scenario(), picture(), true);
		civ3::engine::pcx_read(surface, path, civ3::Palette::none(), 0, 0x100, 1);
		const engine::WindowSurface jgl = civ3::cast<civ3::engine::WindowSurface>(surface.jgl_surface().get());
		const uint32_t height = jgl ? jgl.height() : 0;
		const uint32_t width = jgl ? civ3::cast<civ3::engine::WindowSurface>(surface.jgl_surface().get()).width() : 0;
		civ3::engine::sprite_copy_surface(sprite, surface, 0, 0, static_cast<int32_t>(width), static_cast<int32_t>(height), 1, 1);
		icon(sprite, false);
		if (sprite) sprite.delete_vector(1);
	}
	// The buildings it allows, in the colours of the thief or the player.
	const auto owner = [&] {
		const int32_t thief = tree.thief().get();
		return u32(thief != -1 ? thief : static_cast<int32_t>(tree.player().get()));
	};
	const auto building_icon = [&](int32_t b) {
		return civ3::ui::improvement_art_load_icon(the_improvement_art()[u32(b)], static_cast<int32_t>(owner()), false);
	};
	const int32_t built = civ3::the_scenario().building_count();
	for (int32_t b = 0; b < built; ++b) {
		if (!room()) break;
		if (buildings[u32(b)].required_tech() == tech) icon(building_icon(b), false);
	}
	// The worker jobs it allows, and the buildings it makes obsolete,
	// crossed out, past the room their first one finds.
	const auto jobs = civ3::the_scenario().worker_jobs();
	if (room())
		for (int32_t j = 0; j < 13; ++j)
			if (jobs[u32(j)].required_tech() == tech)
				icon(civ3::ui::main_gui_job_icon(civ3::the_main_gui(), j), false);
	if (room())
		for (int32_t b = 0; b < built; ++b)
			if (buildings[u32(b)].obsolete_by() == tech) icon(building_icon(b), true);
	civ3::engine::surface_destruct(surface);
}

void tech_tree_draw_box(TechTree tree, int32_t tech) {
	// Its frame's locals: the box's place (left, top, right, bottom) and two
	// texts of 0x100 bytes; the calls go below its frame.

	civ3::storage_t<UiRect> place_storage{};
	const UiRect place = civ3::local_view<UiRect>(place_storage);
	civ3::storage_t<char[0x100]> cut_text_storage{};
	civ3::storage_t<char[0x100]> kept_text_storage{};
	const Text<0x100> cut_text = civ3::local_view<char[0x100]>(cut_text_storage), kept_text = civ3::local_view<char[0x100]>(kept_text_storage);
	const TechRow row = tree.rows()[u32(tech)];
	if (row.off_chart().get()) return;
	const auto units = static_cast<int32_t>(row.units().get());
	const int32_t style = units < 2 ? 0 : units < 4 ? 1 : (units == 4) + 2;
	// The width its text may take, by its style.
	static constexpr int32_t text_room[4] = {0x58, 0x8a, 0x8c, 0xae};
	const int32_t room = text_room[style];
	const uint32_t box = u32(style * 16 + static_cast<int32_t>(tree.era().get()));
	const auto techs = civ3::the_scenario().techs();
	const int32_t left = techs[u32(tech)].x(), top = techs[u32(tech)].y();
	place.left() = left;
	place.top() = top;
	place.right() = left + tree.boxes()[box].width().get();
	place.bottom() = top + tree.boxes()[box].height().get();
	const Surface surface = tree.form().surface();
	const Player shown = player(tree.player().get());
	const auto has = [&](Player p) { return static_cast<uint8_t>(civ3::players::has_tech(p, tech)) != 0; };
	const auto researchable = [&](Player p) { return static_cast<uint32_t>(civ3::players::can_research(p, tech)) != 0; };
	// Its box by what the player knows of it: known, a goal, researchable or
	// out of reach, in the colour its text takes; a thief's chart shows
	// what the thief may research that the player knows as known.
	uint32_t sprite, colour;
	const int32_t thief = tree.thief().get();
	enum { known, goal, open, closed } kind;
	if (thief == -1)
		kind = has(shown) ? known : row.goal().get() ? goal : researchable(shown) ? open : closed;
	else
		kind = researchable(player(u32(thief))) && has(shown) ? known : closed;
	switch (kind) {
	case known: sprite = 0, colour = 3; break;
	case goal: sprite = 4, colour = 4; break;
	case open: sprite = 8, colour = 2; break;
	default: sprite = 12, colour = 1; break;
	}
	civ3::engine::sprite_draw(tree.boxes()[sprite + box], surface, u32(left), u32(top), civ3::Palette::none());
	civ3::engine::surface_set_style0(surface, tree.colours()[colour].get(), ~0u, 2, 2);
	tech_tree_draw_icons(tree, tech, place);
	// The font: the one researched, and the marker of a tech flagged 0x20000.
	const bool flagged = (techs[u32(tech)].flags() & 0x20000) == 0x20000;
	const bool researched = shown.research() == tech;
	const TreeFont font = flagged ? (researched ? flagged_research_font : flagged_font) : (researched ? research_font : tech_font);
	civ3::engine::surface_set_font(surface, *tree.fonts()[font], civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
	if (flagged) {
		static constexpr int32_t marker_x[4] = {0x58, 0x91, 0x91, 0xac}, marker_y[4] = {0, -4, -4, -4};
		const uint32_t mx = u32(left + marker_x[style]), my = u32(top + marker_y[style]);
		civ3::engine::sprite_draw(tree.nav_sprites()[5], surface, mx, my, civ3::Palette::none());
		civ3::engine::sprite_draw_filtered(tree.nav_sprites()[6], surface, mx, my, explosion_filter().get(), civ3::Palette::none());
	}
	// Its text: its goal's number, its name, in debug mode the players in
	// the game that know it, and where the player may research it, its turns.
	const gaddr<char> temp = civ3::temp_str().ptr();
	temp_str().bytes()[0] = 0;
	const auto number = [&](int32_t v) {
		char digits[16];
		*std::to_chars(digits, digits + 15, v).ptr = 0;
		append(temp, digits);
	};
	if (row.goal().get()) {
		number(row.order().get());
		append(temp, ".");
	}
	append_guest(temp, techs[u32(tech)].name().ptr());
	if (debugging()) {
		append(temp, " ");
		for (int32_t q = 1; q < 32; ++q) {
			const Player other = player(u32(q));
			if (!(the_game().player_bits() & (1u << (u32(other.id()) & 31))) || !has(other)) continue;
			number(q);
			append(temp, ",");
		}
	}
	if (thief == -1 && researchable(shown) && (!row.goal().get() || row.order().get() == 1)) {
		append(temp, " ");
		append(temp, "(");
		civ3::players::research_turns_text(shown, temp, tech, true);
		append(temp, ")");
	}
	if (row.hovered().get())
		civ3::engine::surface_set_style0(surface, tree.hover_colour().get(), ~0u, 2, 2);
	// Cut to the room with an ellipsis, but in debug mode.
	const auto width = [&](gaddr<char> text) { return static_cast<int32_t>(engine::surface_text_width(surface, gaddr<const char>(text))); };
	if (!debugging() && width(temp) + 0xa > room) {
		bool cut = false;
		for (uint32_t k = 0; !cut; ++k) {
			const uint32_t n = k + 1;
			if (length(temp) < n) {
				copy_string(kept_text.ptr(), temp);
				break;
			}
			for (uint32_t j = 0; j < n; ++j) cut_text.bytes()[j] = temp_str().bytes()[j].get();
			cut_text.bytes()[n] = 0;
			if (width(cut_text.ptr()) + 0xa > room) {
				cut = true;
			} else {
				for (uint32_t j = 0; j < n; ++j) kept_text.bytes()[j] = cut_text.bytes()[j].get();
				kept_text.bytes()[n] = 0;
			}
		}
		temp_str().bytes()[0] = 0;
		append_guest(temp, kept_text.ptr());
		if (cut) append(temp, "...");
	}
	engine::surface_draw_text(surface, gaddr<const char>(temp), u32(left + 0xf), u32(top + 0x12), static_cast<int32_t>(length(temp)));
}

} // namespace civ3::ui

// The static form's constructor, and its destructor registered.
namespace civ3 {
CIV3_GLOBAL(tech_tree_object, tech_tree, ui::TechTree);
CIV3_GLOBAL_ALIAS(science_advisor_page, tech_tree, tech_tree_object().native().era);
CIV3_GLOBAL_ALIAS(tech_icons, tech_tree, tech_tree_object().native().icons);
CIV3_GLOBAL_ALIAS(advisor_spy, tech_tree, tech_tree_object().native().thief);
CIV3_GLOBAL_ALIAS(advisor_victim, tech_tree, tech_tree_object().native().shown_player);
Form the_tech_tree() { return tech_tree_object().as<Form>(); }
}

uint32_t civ3::ui::tech_tree_static_init() {
	civ3::ui::tech_tree_construct(civ3::tech_tree_object());
	return platform::lifetime::on_exit(&civ3::ui::tech_tree_static_destruct);
}
