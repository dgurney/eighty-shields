// The popup (civ3/include/civ3/ui/popup.h, docs/re/interface.md, "The
// popup"): the game's popup form, the setters of its text and its list of
// choices, its constructor, and its showing, which lays it out and runs its
// modal loop. The same code in both releases but for the compilers':
// Steam's is compiled without optimisation, with getters and setters of
// one field each that GOG's inlines, as it inlines the name lists'
// constructors (written out here for both), the engine's string copies and heap, and the button's
// setters of its colours and settings.

#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/override.h"
#include "civ3/ui/popup.h"

#include <cstring>

CIV3_RECOMPILED(popup_part_construct);
CIV3_RECOMPILED(popup_5a4_construct);
CIV3_RECOMPILED(popup_13a8_construct);
CIV3_RECOMPILED(popup_13a8_destruct);
CIV3_RECOMPILED(name_list_add);
CIV3_RECOMPILED(name_list_add_first);
CIV3_RECOMPILED(popup_choices_construct);
CIV3_RECOMPILED(table_construct);
CIV3_RECOMPILED(popup_set_choice_height);
CIV3_RECOMPILED(popup_set_choice_spacing);
CIV3_RECOMPILED(popup_set_position);
CIV3_RECOMPILED(list_box_add);
CIV3_RECOMPILED(choice_list_add);
CIV3_RECOMPILED(cursor_busy);
CIV3_RECOMPILED(window_create);
CIV3_RECOMPILED(window_set_title);
CIV3_RECOMPILED(surface_set_font);
CIV3_RECOMPILED(popup_choices_set_kind);
CIV3_RECOMPILED(popup_choices_value);
CIV3_RECOMPILED(button_set_text_style0);
CIV3_RECOMPILED(button_set_text_style1);
CIV3_RECOMPILED(button_set_text_style2);
CIV3_RECOMPILED(text_param_string);
CIV3_RECOMPILED(screens_busy);
CIV3_RECOMPILED(name_list_next);
CIV3_RECOMPILED(message_log_add);
CIV3_RECOMPILED(text_colors_set);
CIV3_RECOMPILED(window_set_margin);
CIV3_RECOMPILED(play_sound_effect);
CIV3_RECOMPILED(sprite_draw);
CIV3_HAND_WRITTEN(is_multiplayer);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

// The popup's text slot (Popup's text), thiscall (script, key, a, b, flags,
// c): the text from the script's entry.
constexpr uint32_t text_slot = 0x170;

// The virtual base of the choices' list (the class with a virtual base at
// Popup::choices_at), from its vbtable's second entry.
uint32_t choices_base(const rc::Cpu& c, uint32_t choices) { return choices + 4 + rd32(c, rd32(c, choices + 4) + 8); }

// The kinds of the choices' list at its 0x204 (its virtual base's), which
// popup_add_choice tells apart: a list box's, and the kinds whose choices
// are its text's lines.
constexpr uint32_t choices_kind = 0x204;
constexpr uint32_t kind_list_box = 2;
// The flags in the choices' list's virtual base that the constructor sets
// [guess: its text drawn and its lines kept].
constexpr uint32_t choices_flags = 0x24;
// The name list's fields that its add takes the item from: its text, its
// alignment and a value.
constexpr uint32_t list_text = 0x1c, list_align = 0x20, list_value = 0x24;

// A name list's constructor (name_list_construct, with its flag of a
// complete object), which GOG's popup_construct inlines: its vbtable and the
// arena object at 0x28, which takes the arena of the object being made
// (object_arena, then cleared), its base's vtables and fields, then its
// own vtables.
void construct_name_list(rc::Cpu& c, uint32_t list) {
	wr32(c, list + 4, globals::name_list_vbtable);
	wr32(c, list + 0x28, globals::arena_object_vtable);
	wr32(c, list + 0x2c, rd32(c, globals::object_arena));
	wr32(c, globals::object_arena, 0);
	const uint32_t base = list + 4 + rd32(c, rd32(c, list + 4) + 4);
	wr32(c, list, globals::name_list_base_vtable);
	wr32(c, base, globals::name_list_base_vbase_vtable);
	for (uint32_t at = 8; at <= 0x18; at += 4) wr32(c, list + at, 0);
	wr32(c, list, globals::name_list_vtable);
	wr32(c, base, globals::name_list_vbase_vtable);
}

// The slots of the popup's vtable that popup_show calls besides the
// window's, all thiscall [guess: their purposes].
enum PopupSlot : uint32_t {
	place = 0x58,                      // (): its place set
	ready = 0x184,                     // (): 0, or an error that stops the showing
	lay_out = 0x18c,                   // (): before its window is made
	made = 0x190,                      // (): after its window is made
	place_buttons = 0x198,             // (&x, &y, &toggle): where its buttons start
	can_show = 0x19c,                  // (): 0 if it cannot be shown
	closed = 0x174,                    // (): after its modal loop
};
// The window's style bits that popup_show adds to the popup's.
enum WindowStyle : uint32_t {
	framed = 0x1,                      // without an owner, unless its frame has no top
	owned = 0x400000,                  // with an owner
	topmost = 0x10000000,              // where window_topmost is set [guess]
	pictured = 0x10000,                // with a picture
	hidden_style = 0x1000,             // a hidden or not-now popup's
	unframed = 0x80000,                // no_frame, or with an owner
	popup_style_bit = 0x800,           // always
	style_20 = 0x20,                   // the popup's flag 0x20 [guess]
};

// The colour white in the screen's pixel format (Steam 0x00491900 with 255,
// 255, 255): jgl's slot 0xb4 gives the format, 1 for RGB565, with bit 31
// marking the colour as RGB.
uint32_t white(rc::Cpu& c) {
	return call_virtual(c, rd32(c, globals::jgl), 0xb4) == 1 ? 0x8000FFFFu : 0x80007FFFu;
}

// The name list's cursor (Steam's 0x004023a0, 0x00402460 and 0x00402490,
// which GOG's popup_show inlines): set to the node before the first, `back`
// steps from it; moved on to the next node, whose item it gives, and the
// item's name.
constexpr uint32_t list_first = 0x08, list_cursor = 0x0c, list_count = 0x10, list_index = 0x14;
constexpr uint32_t node_item = 0x08, node_next = 0x0c, node_prev = 0x10, item_name = 0x04;
void list_seek_last(rc::Cpu& c, uint32_t list) {
	// seek(-1): the node before the first, the last, where the list has
	// one; with none it stays as it was, the index -1 + 0.
	const auto count = static_cast<int32_t>(rd32(c, list + list_count));
	if (-1 > count - 1) return;
	wr32(c, list + list_cursor, rd32(c, list + list_first));
	if (1 > count) return;
	wr32(c, list + list_cursor, rd32(c, rd32(c, list + list_cursor) + node_prev));
	wr32(c, list + list_index, u32(count - 1));
}
uint32_t list_next_name(rc::Cpu& c, uint32_t list) {
	if (!rd32(c, list + list_first)) return 0;
	wr32(c, list + list_cursor, rd32(c, rd32(c, list + list_cursor) + node_next));
	const uint32_t index = rd32(c, list + list_index) + 1;
	wr32(c, list + list_index, index == rd32(c, list + list_count) ? 0 : index);
	const uint32_t cursor = rd32(c, list + list_cursor);
	return cursor ? rd32(c, rd32(c, cursor + node_item) + item_name) : 0;
}

// The text of an OK or Cancel button: the popup's own, made from the label
// (or the built-in text where the game sets none) where it has none, freed
// where the popup wants no texts.
void button_text(rc::Cpu& c, Popup self, Ptr<Field<int8_t>> text, uint32_t label, uint32_t builtin) {
	const bool none = self.flags() & Popup::no_texts;
	if (!text && !none) {
		const uint32_t from = rd32(c, label) ? rd32(c, label) : builtin;
		const uint32_t block = direct<crt::malloc>(c, static_cast<uint32_t>(std::strlen(ptr(c, from))) + 1).addr;
		rc::wr8(c.mem, block, 0);
		copy_str(c, block, from);
		text.set(block);
	} else if (text && none) {
		direct<crt::free>(c, gaddr<void>(text.get()));
		text = nullptr;
	}
}

// A button's look from the popup's: its colours (or pictures, where it
// has all three), its fonts, its text's styles and its settings.
void style_button(rc::Cpu& c, Popup self, Button b, const int32_t* pictures) {
	if (pictures && pictures[0] && pictures[1] && pictures[2]) {
		for (uint32_t k = 0; k < 3; ++k) b.unknown_654()[k] = pictures[k];
	} else {
		for (uint32_t k = 0; k < 3; ++k) {
			b.colors0()[k] = self.button_colors()[0][k];
			for (uint32_t kind = 0; kind < 9; ++kind) b.colors()[kind][k] = self.button_colors()[kind + 1][k];
		}
	}
	call_method(c, civ3_surface_set_font, b.addr + Form::surface_at,
	            {self.button_fonts()[0], self.button_fonts()[1], self.button_fonts()[2], 0});
	call_virtual(c, b.addr, Window::refresh);
	const rc::HostFn styles[3] = {civ3_button_set_text_style0, civ3_button_set_text_style1,
	                              civ3_button_set_text_style2};
	for (uint32_t k = 0; k < 3; ++k)
		call_method(c, styles[k], b.addr,
		            {self.button_text_colors()[k], u32(self.button_shadow_colors()[k]), u32(self.button_shadow_dx()[k]),
		             u32(self.button_shadow_dy()[k])});
	const Control control = b.control();
	control.setting_5fc() = self.button_setting_5fc();
	control.setting_600() = self.button_settings()[0];
	control.setting_604() = self.button_settings()[1];
	control.setting_608() = self.button_settings()[2];
	control.setting_60c() = self.button_settings()[3];
	control.setting_610() = self.button_settings()[4];
}

} // namespace

gaddr<Popup> get_popup_form(rc::Cpu&) { return gaddr<Popup>(globals::popup_form); }

int32_t popup_set_text_key(rc::Cpu& c, Popup self, gaddr<const char> script, gaddr<const char> key, int32_t a,
                           int32_t b, uint32_t flags) {
	return static_cast<int32_t>(call_virtual(c, self.addr, text_slot, {script.addr, key.addr, u32(a), u32(b), flags, 0}));
}

int32_t popup_form_set_text(rc::Cpu& c, Popup self, gaddr<const char> script, gaddr<const char> key, int32_t a,
                            int32_t b, uint32_t flags, int32_t c6) {
	return static_cast<int32_t>(
		call_virtual(c, self.addr, text_slot, {script.addr, key.addr, u32(a), u32(b), flags, u32(c6)}));
}

int32_t popup_add_text(rc::Cpu& c, Popup self, gaddr<const char> text, bool first) {
	if (!text.addr) return 3;
	// The prefix of its alignment: "^" alone is 3, "^" and another byte 1,
	// "^^" 2 (the byte after it skipped too if it is a third "^").
	uint32_t t = text.addr;
	int32_t align = 0;
	if (rc::rd8(c.mem, t) == '^') {
		const uint8_t next = rc::rd8(c.mem, t + 1);
		if (!next) {
			align = 3;
			t += 1;
		} else if (next != '^') {
			align = 1;
			t += 1;
		} else {
			align = 2;
			t += rc::rd8(c.mem, t + 2) == '^' ? 3 : 2;
		}
	}
	const uint32_t texts = self.addr + Popup::texts_at;
	uint32_t added;
	if (first) {
		added = call_method(c, civ3_name_list_add_first, texts, {t, 0, u32(align), 0});
	} else {
		wr32(c, texts + list_text, t);
		wr32(c, texts + list_align, u32(align));
		wr32(c, texts + list_value, 0);
		added = call_method(c, civ3_name_list_add, texts, {0});
	}
	return added ? 1 : 0;
}

int32_t popup_add_choice(rc::Cpu& c, gaddr<void> choices, gaddr<const char> text, int32_t value) {
	switch (rd32(c, choices.addr + choices_kind)) {
	case kind_list_box:
		return static_cast<int32_t>(call_method(c, civ3_list_box_add, choices.addr, {text.addr, u32(value), 0}));
	case 1:
	case 4:
	case 8:
	case 16:
		return static_cast<int32_t>(
			call_method(c, civ3_choice_list_add, choices_base(c, choices.addr), {text.addr, u32(value)}));
	default:
		return 0;
	}
}

Popup popup_construct(rc::Cpu& c, Popup self) {
	call_method(c, civ3_popup_part_construct, self.addr);
	call_method(c, civ3_popup_5a4_construct, self.addr + Popup::unknown_5a4_at);
	direct<button_construct>(c, self.ok_button());
	direct<button_construct>(c, self.cancel_button());
	call_method(c, civ3_popup_13a8_construct, self.addr + Popup::unknown_13a8_at);
	construct_name_list(c, self.addr + Popup::name_list_13e8_at);
	construct_name_list(c, self.addr + Popup::texts_at);
	call_method(c, civ3_popup_choices_construct, self.addr + Popup::choices_at, {1});
	call_method(c, civ3_table_construct, self.addr + Popup::table_at);
	const Form form = self.form();
	form.window().vtable() = globals::popup_base_vtable;
	form.surface().vtable() = globals::popup_part_base_vtable;
	self.unknown_574() = 0;
	self.style() = rd32(c, globals::popup_style);
	self.choices_hook() = rd32(c, globals::popup_choices_hook);
	std::memcpy(ptr(c, self.addr + offsetof(PopupLayout, choices_shown)), ptr(c, globals::popup_choices_shown), 0x118);
	std::memcpy(ptr(c, self.addr + offsetof(PopupLayout, choices_hidden)), ptr(c, globals::popup_choices_hidden),
	            0x118);
	for (uint32_t kind = 0; kind < 10; ++kind)
		for (uint32_t k = 0; k < 3; ++k)
			self.button_colors()[kind][k] = static_cast<int32_t>(rd32(c, globals::popup_button_colors + 12 * kind + 4 * k));
	self.unknown_1460() = 0;
	self.text_style() = -1;
	self.ok_text() = nullptr;
	self.cancel_text() = nullptr;
	self.ok_tooltip() = nullptr;
	self.cancel_tooltip() = nullptr;
	self.frame().set(self.addr);
	self.unknown_1384() = 0;
	self.result() = 0;
	self.flags() = 0;
	self.unknown_1f84() = 0;
	self.unknown_5c4() = -1;
	for (uint32_t k = 0; k < 8; ++k) self.choice_buttons()[k] = nullptr;
	self.parent() = 0;
	// The last two the other way round.
	for (uint32_t k = 0; k < 4; ++k)
		self.text_margins()[k] = static_cast<int32_t>(rd32(c, globals::popup_text_margins + 4 * (k < 2 ? k : 5 - k)));
	self.text_flags()[0] = rd32(c, globals::popup_text_flags);
	self.text_flags()[1] = rd32(c, globals::popup_text_flags + 4);
	call_method(c, civ3_popup_13a8_destruct, self.addr + Popup::unknown_13a8_at);
	self.picture() = 0;
	self.unknown_13d8() = 0;
	for (uint32_t k = 0; k < 3; ++k) self.unknown_13dc()[k] = static_cast<int32_t>(rd32(c, globals::popup_13dc + 4 * k));
	self.unknown_1f88() = 0;
	self.x() = 0;
	self.y() = 0;
	self.width() = 0;
	self.height() = 0;
	for (uint32_t k = 0; k < 2; ++k) self.unknown_1f9c()[k] = 0;
	self.button_width() = 0;
	self.button_height() = 0;
	for (uint32_t k = 0; k < 3; ++k) self.unknown_1fac()[k] = 0;
	self.button_bottom() = 0;
	self.button_gap() = 0;
	self.unknown_1fc0() = 0;
	self.unknown_1fc4() = 0;
	for (uint32_t k = 0; k < 2; ++k) self.unknown_1fc8()[k] = 0;
	self.want_x() = Popup::centred;
	self.want_y() = Popup::centred;
	self.unknown_1fd8() = 0;
	// The defaults in the exe's data (popup_defaults), by their offsets from
	// popup_owner_size, which the exe's data has before them.
	const auto def = [&](uint32_t at) {
		return rd32(c, at < 8 ? globals::popup_owner_size + at : globals::popup_defaults + at - 0x14);
	};
	for (uint32_t k = 0; k < 3; ++k) self.unknown_1fdc()[k] = static_cast<int32_t>(def(0x14 + 4 * k));
	for (uint32_t k = 0; k < 4; ++k) {
		self.fonts()[k] = rd32(c, globals::popup_fonts + 4 * k);
		self.text_colors()[k] = static_cast<int32_t>(def(0x20 + 4 * k));
		self.shadow_colors()[k] = static_cast<int32_t>(def(0x30 + 4 * k));
		self.shadow_dx()[k] = static_cast<int32_t>(def(0x40 + 4 * k));
		self.shadow_dy()[k] = static_cast<int32_t>(def(0x50 + 4 * k));
	}
	for (uint32_t k = 0; k < 3; ++k) self.unknown_2038()[k] = 0;
	for (uint32_t k = 0; k < 3; ++k) {
		self.button_fonts()[k] = rd32(c, globals::popup_button_fonts + 4 * k);
		self.button_text_colors()[k] = rc::rd8(c.mem, globals::popup_defaults + 0x60 - 0x14 + 4 * k);
		self.button_shadow_colors()[k] = static_cast<int32_t>(def(0x6c + 4 * k));
		self.button_shadow_dx()[k] = static_cast<int32_t>(def(0x78 + 4 * k));
		self.button_shadow_dy()[k] = static_cast<int32_t>(def(0x84 + 4 * k));
	}
	self.button_setting_5fc() = rc::rd8(c.mem, globals::popup_defaults + 0x90 - 0x14);
	for (uint32_t k = 0; k < 3; ++k) self.button_settings()[k] = static_cast<int32_t>(def(0x94 + 4 * k));
	self.button_settings()[3] = static_cast<int32_t>(rd32(c, globals::popup_button_settings));
	self.button_settings()[4] = static_cast<int32_t>(rd32(c, globals::popup_button_settings + 4));
	self.default_parent().set(rd32(c, globals::popup_parent));
	self.owner().set(rd32(c, globals::popup_owner));
	self.owner_x() = static_cast<int32_t>(rd32(c, globals::popup_owner + 4));
	self.owner_y() = static_cast<int32_t>(rd32(c, globals::popup_owner + 8));
	self.owner_width() = static_cast<int32_t>(def(0));
	self.owner_height() = static_cast<int32_t>(def(4));
	if (self.owner()) {
		call_method(c, civ3_popup_set_choice_height, self.addr, {u32(self.owner_width())});
		call_method(c, civ3_popup_set_choice_spacing, self.addr, {u32(self.owner_height())});
		call_method(c, civ3_popup_set_position, self.addr, {u32(self.owner_x()), u32(self.owner_y())});
		const uint32_t flags = choices_base(c, self.addr + Popup::choices_at) + choices_flags;
		wr32(c, flags, rd32(c, flags) | 3);
	}
	return self;
}

int32_t popup_show(rc::Cpu& c, Popup self, int32_t no_run, int32_t a) {
	if (!call_virtual(c, self.addr, can_show)) return -1;
	const uint32_t choices = self.addr + Popup::choices_at;
	const uint32_t kind_at = choices + choices_kind;
	// The choices' list of lines (in its second virtual base) and of their
	// buttons [guess], by their counts.
	if (!rd32(c, choices_base(c, choices) + 0xc0 + list_count)) wr32(c, kind_at, u32(-1));
	if (static_cast<int32_t>(rd32(c, choices + 0xa0 + 0x78 + list_count)) > 1 && !self.owner()) wr32(c, kind_at, 8);
	if (self.owner() && call_method(c, civ3_cursor_busy, self.owner())) {
		call_method(c, civ3_popup_set_choice_height, self.addr, {u32(self.owner_width())});
		call_method(c, civ3_popup_set_choice_spacing, self.addr, {u32(self.owner_height())});
		call_method(c, civ3_popup_set_position, self.addr, {u32(self.owner_x()), u32(self.owner_y())});
		const uint32_t flags = choices_base(c, choices) + choices_flags;
		wr32(c, flags, rd32(c, flags) | 3);
	} else {
		self.owner() = 0;
		self.flags() &= ~Popup::in_owner;
	}
	if (const uint32_t error = call_virtual(c, self.addr, ready)) return static_cast<int32_t>(error);
	if (no_run || (self.flags() & Popup::quiet)) return 0;

	const uint32_t parent = self.owner() ? self.owner().get() : self.default_parent().get();
	const uint32_t flags = self.flags();
	uint32_t style = self.style();
	if (flags & 0x20) style |= style_20;
	style |= self.owner() ? owned : framed;
	if (rd32(c, globals::window_topmost)) style |= topmost;
	if (self.picture()) style |= pictured;
	if (flags & (Popup::hidden | Popup::not_now)) style |= hidden_style;
	if ((flags & Popup::no_frame) || self.owner()) style |= unframed;
	const Form form = self.form();
	const Window window = form.window();
	const bool own_frame = self.frame() == self.addr;
	// The frame's sizes, which window_create reads through their address,
	// and where popup_show's buttons start, which the slot place_buttons
	// may move: locals whose addresses it passes.
	constexpr uint32_t depth = 0x40;
	const uint32_t rect = c.esp - 0x3c, at_x = c.esp - 0x1c, at_y = c.esp - 0x20, toggle = c.esp - 0x2c;
	if (own_frame) {
		virtual_at(c, depth, self.addr, lay_out);
		int32_t width = window.frame_width();
		if (self.picture()) {
			const auto pw = static_cast<int32_t>(rd32(c, self.picture().get() + 0x1c));
			if (width < pw + 2 * window.frame_margin()) width = pw + 2 * window.frame_margin();
		}
		wr32(c, rect, u32(width));
		wr32(c, rect + 4, u32(window.frame_top()));
		wr32(c, rect + 8, u32(window.frame_bottom()));
		if (!window.frame_top()) style &= ~framed;
		if (const uint32_t error = method_at(c, depth, civ3_window_create, self.addr,
		                                    {0, 0, u32(self.width()), u32(self.height()), self.parent(),
		                                     style | popup_style_bit, parent, 0, rect}))
			return static_cast<int32_t>(error);
		const Surface surface = form.surface();
		for (uint32_t k = 0; k < 4; ++k) {
			surface.text_colors()[k] = static_cast<int32_t>(white(c));
			surface.shadow_colors()[k] = self.shadow_colors()[k];
			surface.shadow_dx()[k] = self.shadow_dx()[k];
			surface.shadow_dy()[k] = self.shadow_dy()[k];
		}
		method_at(c, depth, civ3_surface_set_font, surface.addr,
		          {self.fonts()[0], self.fonts()[1], self.fonts()[2], self.fonts()[3]});
		if (self.parent()) method_at(c, depth, civ3_window_set_title, self.addr, {self.parent()});
		virtual_at(c, depth, self.addr, made);
	}
	// Its place: centred, from the right or bottom, or where it is asked to
	// be, on the screen (or in the window it is drawn in) or in its frame.
	const auto place_x = [&](int32_t room, int32_t size) {
		const int32_t want = self.want_x();
		return want == Popup::centred ? (room - size) >> 1 : want < 0 ? room + want - size : want;
	};
	const auto place_y = [&](int32_t room, int32_t size) {
		const int32_t want = self.want_y();
		return want == Popup::centred ? 100 : want < 0 ? room + want - size : want;
	};
	// The sizes it is placed by are its frame's (itself, unless it is
	// drawn in another).
	const Form frame(c, self.frame());
	if (own_frame) {
		if (!(frame.window().style() & Window::child)) {
			if (self.want_x() == Popup::centred || self.want_x() < 0) {
				const int32_t screen = screen_width(c);
				self.x() = place_x(screen, form_width(c, frame));
			} else {
				self.x() = self.want_x();
			}
			if (self.want_y() != Popup::centred && self.want_y() < 0) {
				const int32_t screen = screen_height(c);
				self.y() = place_y(screen, form_height(c, frame));
			} else {
				self.y() = place_y(0, 0);
			}
		} else {
			const Window w = frame.window();
			if (self.want_x() == Popup::centred || self.want_x() < 0) {
				const int32_t screen = screen_width(c);
				self.x() = place_x(screen, w.right() - w.left());
			} else {
				self.x() = self.want_x();
			}
			if (self.want_y() != Popup::centred && self.want_y() < 0) {
				const int32_t screen = screen_height(c);
				self.y() = place_y(screen, w.bottom() - w.top());
			} else {
				self.y() = place_y(0, 0);
			}
		}
	} else {
		if (self.want_x() == Popup::centred || self.want_x() < 0) self.x() = place_x(form_width(c, frame), self.width());
		else self.x() = self.want_x();
		if (self.want_y() != Popup::centred && self.want_y() < 0) self.y() = place_y(form_height(c, frame), self.height());
		else self.y() = place_y(0, 0);
	}
	virtual_at(c, depth, self.addr, place);

	// The choices' list, of its kind, in the frame, at its line's place.
	int32_t line_x = static_cast<int32_t>(rd32(c, globals::popup_line_x));
	if (self.unknown_1fac()[0]) line_x += self.button_gap();
	const int32_t line_y = self.text_style() < 0 ? static_cast<int32_t>(rd32(c, globals::popup_line_y)) : self.text_style();
	if (static_cast<int32_t>(rd32(c, kind_at)) != -1) {
		if (self.flags() & Popup::text_framed) {
			const uint32_t f = choices_base(c, choices) + choices_flags;
			wr32(c, f, rd32(c, f) | 0x1000);
		}
		wr32(c, choices + 0xa0 + 4, self.flags() & 0x800);
		method_at(c, depth, civ3_popup_choices_set_kind, choices,
		          {rd32(c, kind_at), self.frame(), u32(line_y), u32(line_x), 0x80000});
		const uint32_t first_base = choices + 4 + rd32(c, rd32(c, choices + 4) + 4);
		virtual_at(c, depth, first_base, Window::draw, {0});
	}

	// The buttons, along their row from the left, or from the right where x
	// is negative.
	const int32_t step = self.button_width() + self.button_gap();
	const int32_t first_x = self.button_bottom();
	wr32(c, at_y, u32(self.height() - self.button_bottom() - self.button_height() - self.unknown_1fc4()));
	wr32(c, at_x, u32(first_x));
	wr32(c, toggle, 0);
	if (self.ok_pictures()[0] && self.ok_pictures()[1] && self.ok_pictures()[2] && !(self.flags() & Popup::no_ok)) {
		const int32_t fw = form_width(c, form);
		wr32(c, at_x, u32(fw - 3 * static_cast<int32_t>(rd32(c, u32(self.ok_pictures()[0]) + 0x18))));
	}
	virtual_at(c, depth, self.addr, place_buttons, {at_x, at_y, toggle});
	const auto x = [&] { return static_cast<int32_t>(rd32(c, at_x)); };
	const int32_t placed_x = x();
	const int32_t y = static_cast<int32_t>(rd32(c, at_y));
	const uint32_t toggled = rd32(c, toggle);
	const auto own_pictures = [&](Array<Field<int32_t>, 3> p, int32_t* out) {
		for (uint32_t k = 0; k < 3; ++k) out[k] = p[k];
		return out;
	};
	if (!(self.flags() & (Popup::hidden | Popup::buttons_hidden)) && own_frame) {
		if (!(self.flags() & Popup::no_ok)) {
			int32_t bx = x();
			if (bx < 0) bx -= step;
			else if (!self.ok_pictures()[0]) bx += self.unknown_1384() * step;
			wr32(c, at_x, u32(bx));
			button_text(c, self, self.ok_text(), globals::popup_ok_label, globals::str_ok);
			int32_t bw = self.button_width(), bh = self.button_height();
			if (self.ok_pictures()[0]) {
				bw = static_cast<int32_t>(rd32(c, u32(self.ok_pictures()[0]) + 0x18));
				bh = static_cast<int32_t>(rd32(c, u32(self.ok_pictures()[0]) + 0x1c));
			}
			const Button ok = self.ok_button();
			direct_at<button_create>(c, depth, ok, gaddr<const char>(self.ok_text().get()), -1, bx, y, bw, bh,
			                         gaddr<void>(self.addr), toggled);
			int32_t pictures[3];
			style_button(c, self, ok, own_pictures(self.ok_pictures(), pictures));
			const uint32_t tip = self.ok_tooltip() ? self.ok_tooltip().get()
			                     : self.ok_text()  ? self.ok_text().get()
			                                       : rd32(c, globals::popup_ok_label);
			direct_at<button_set_tooltip>(c, depth, ok, gaddr<const char>(tip));
			virtual_at(c, depth, ok.addr, Window::hide);
		}
		int32_t bx = first_x;
		if (first_x < 0) bx = first_x - (self.unknown_1f88() - 1) * step;
		const uint32_t names = self.addr + Popup::name_list_13e8_at;
		list_seek_last(c, names);
		for (int32_t k = 0; k < static_cast<int32_t>(rd32(c, names + list_count)); ++k) {
			const uint32_t block = direct_at<crt::operator_new>(c, depth, Button::size).addr;
			const uint32_t made_button = block ? direct_at<button_construct>(c, depth, Button(c, block)).addr : 0;
			self.choice_buttons()[u32(k)].set(made_button);
			const uint32_t text = list_next_name(c, names);
			const Button b(c, made_button);
			direct_at<button_create>(c, depth, b, gaddr<const char>(text), k + 1, bx, y, self.button_width(),
			                         self.button_height(), gaddr<void>(self.addr), toggled);
			style_button(c, self, b, nullptr);
			virtual_at(c, depth, b.addr, Window::hide);
			bx += step;
		}
		if (self.flags() & Popup::cancel) {
			bx = placed_x;
			if (bx >= 0) bx += (self.unknown_1f88() - 1) * step;
			button_text(c, self, self.cancel_text(), globals::popup_cancel_label, globals::str_cancel);
			int32_t bw = self.button_width(), bh = self.button_height();
			if (self.cancel_pictures()[0]) {
				const int32_t fw = form_width(c, form);
				bx = fw - 2 * static_cast<int32_t>(rd32(c, u32(self.cancel_pictures()[0]) + 0x18));
				bw = static_cast<int32_t>(rd32(c, u32(self.cancel_pictures()[0]) + 0x18));
				bh = static_cast<int32_t>(rd32(c, u32(self.cancel_pictures()[0]) + 0x1c));
			}
			const Button cancel = self.cancel_button();
			direct_at<button_create>(c, depth, cancel, gaddr<const char>(self.cancel_text().get()), -2, bx, y, bw, bh,
			                         gaddr<void>(self.addr), toggled);
			int32_t pictures[3];
			style_button(c, self, cancel, own_pictures(self.cancel_pictures(), pictures));
			const uint32_t tip = self.cancel_tooltip() ? self.cancel_tooltip().get()
			                     : self.cancel_text()  ? self.cancel_text().get()
			                                           : rd32(c, globals::popup_cancel_label);
			direct_at<button_set_tooltip>(c, depth, cancel, gaddr<const char>(tip));
			virtual_at(c, depth, cancel.addr, Window::hide);
		}
	}

	// Shown, with its buttons, and run.
	const auto hook = [&](uint32_t states, uint32_t shown) {
		if (!(self.flags() & Popup::no_hook) && self.choices_hook())
			call_indirect_at(c, depth, self.choices_hook(), {states, shown});
	};
	hook(self.addr + offsetof(PopupLayout, choices_shown), 1);
	virtual_at(c, depth, self.addr, Window::draw, {3});
	if (!(self.flags() & Popup::buttons_hidden)) {
		if (!(self.flags() & Popup::no_ok)) virtual_at(c, depth, self.ok_button().addr, Window::draw, {0});
		const uint32_t names = self.addr + Popup::name_list_13e8_at;
		list_seek_last(c, names);
		for (int32_t k = 0; k < static_cast<int32_t>(rd32(c, names + list_count)); ++k)
			virtual_at(c, depth, self.choice_buttons()[u32(k)].get(), Window::draw, {0});
		if (self.flags() & Popup::cancel) virtual_at(c, depth, self.cancel_button().addr, Window::draw, {0});
	}
	int32_t ran = 0;
	const uint32_t running = rd32(c, globals::popup_running);
	const uint32_t run_flag = (self.flags() & Popup::modal_flags) ? 1 : 0;
	if (!(self.flags() & (Popup::hidden | Popup::not_now)) && own_frame) {
		wr32(c, globals::popup_depth, rd32(c, globals::popup_depth) + 1);
		wr32(c, globals::popup_running, self.addr);
		ran = static_cast<int32_t>(
			virtual_at(c, depth, self.owner() ? self.owner().get() : self.addr, Window::run, {run_flag, u32(a), 0}));
		wr32(c, globals::popup_running, running);
		wr32(c, globals::popup_last_place, u32(window.left()));
		wr32(c, globals::popup_last_place + 4, u32(window.top()));
	}
	if ((self.flags() & Popup::not_now) && rd32(c, globals::ui_defaults + 0x8c) && !rd32(c, globals::popup_running))
		virtual_at(c, depth, self.addr, Window::run, {run_flag | 2, u32(a), 0});
	if (!(self.flags() & (Popup::hidden | Popup::not_now | Popup::stays_open)) && own_frame) {
		const uint32_t d = rd32(c, globals::popup_depth) - 1;
		wr32(c, globals::popup_depth, d);
		if (!d) wr32(c, globals::popup_depth_reset, 0);
		virtual_at(c, depth, self.addr, closed);
		virtual_at(c, depth, self.addr, Window::hide);
		hook(self.addr + offsetof(PopupLayout, choices_hidden), 0);
	}
	// A list of names [guess]: its values as the texts' parameters.
	if (static_cast<int32_t>(rd32(c, kind_at)) == 4)
		for (uint32_t k = 0; k < 8; ++k)
			call_at(c, depth, civ3_text_param_string,
			        {k, method_at(c, depth, civ3_popup_choices_value, choices + 0x17c, {k}), u32(-1), u32(-1)});
	if (!ran) return self.result();
	return (self.flags() & Popup::cancel) ? -1 : static_cast<int32_t>(rd32(c, globals::popup_cancelled));
}

int32_t popup_begin_showing(rc::Cpu& c, GamePopup self) {
	const Popup popup = self.popup();
	constexpr uint32_t depth = 0x110;
	const auto quiet_screens = [&] {
		return (the_game(c).preferences() & 0x20000000) ||
		       !(method_at(c, depth, civ3_screens_busy, globals::mp_object, {1, 1}) & 0xff);
	};
	if ((call_at(c, depth, civ3_is_multiplayer) & 0xff) && quiet_screens() && (popup.flags() & Popup::not_now)) {
		// Its lines, a space between them, as far as 0x100 bytes take them.
		const uint32_t line = c.esp - 0x100;
		rc::wr8(c.mem, line, 0);
		const uint32_t texts = popup.addr + Popup::texts_at;
		list_seek_last(c, texts);
		for (int32_t k = 0; k < static_cast<int32_t>(rd32(c, texts + list_count)); ++k) {
			method_at(c, depth, civ3_name_list_next, texts);
			const uint32_t cursor = rd32(c, texts + list_cursor);
			// None past the last node; a list without a first node has no
			// items, so the read of its item's name is from address 0.
			const uint32_t item = rd32(c, texts + list_first) ? rd32(c, cursor + node_item) : 0;
			const uint32_t name = cursor ? rd32(c, item + item_name) : 0;
			const size_t used = std::strlen(ptr(c, line));
			if (std::strlen(ptr(c, name)) + 1 >= 0x100 - used) break;
			copy_str(c, line + static_cast<uint32_t>(used), name);
			if (k < static_cast<int32_t>(rd32(c, texts + list_count)) - 1)
				copy_str(c, line + static_cast<uint32_t>(std::strlen(ptr(c, line))), globals::str_space);
		}
		method_at(c, depth, civ3_message_log_add, globals::message_log, {line, u32(-1), u32(-1)});
		return 0;
	}
	call(c, civ3_text_colors_set, {globals::text_colors});
	popup.flags() |= Popup::no_texts;
	const uint32_t color = call_virtual(c, rd32(c, globals::jgl), 0xb4) == 1 ? 0x8000ad72u : 0x800056b2u;
	const uint32_t choices = popup.addr + Popup::choices_at;
	const uint32_t list = choices + 4 + rd32(c, rd32(c, choices + 4) + 4);
	call_method(c, civ3_window_set_margin, list, {1});
	wr32(c, list + 0x18c, color);
	wr32(c, list + 0x190, color);
	if (self.with_advisor()) {
		call(c, civ3_play_sound_effect, {0x16});
		if (self.advisor() == GamePopup::no_advisor) return 1;
		const auto era = static_cast<int32_t>(
			rd32(c, globals::players_era + static_cast<uint32_t>(sizeof(PlayerLayout)) * rd32(c, globals::screen_player)));
		const uint32_t head = self.addr + GamePopup::head_at;
		const uint32_t sprite = globals::advisor_sprites + 0x2c * u32((era + self.advisor() * 4) * 4 + self.mood());
		call_virtual(c, head, Window::draw, {0});
		call_method(c, civ3_sprite_draw, sprite, {self.addr + GamePopup::head_surface_at, 0, 0, 0});
		call_virtual(c, head, 0x128);
		return 1;
	}
	call(c, civ3_play_sound_effect, {0x18});
	if (self.centred()) {
		call_virtual(c, popup.addr, ready);
		const int32_t y = (static_cast<int32_t>(rd32(c, globals::screen_height)) - popup.height()) / 2;
		const int32_t x = (static_cast<int32_t>(rd32(c, globals::screen_width)) - popup.width()) / 2;
		call_method(c, civ3_popup_set_position, popup.addr, {u32(x), u32(y)});
	}
	return 1;
}

} // namespace civ3::ui

CIV3_ADAPTER(popup_begin_showing, civ3::ui::popup_begin_showing);
CIV3_ADAPTER(get_popup_form, civ3::ui::get_popup_form);
CIV3_ADAPTER(popup_set_text_key, civ3::ui::popup_set_text_key);
CIV3_ADAPTER(popup_form_set_text, civ3::ui::popup_form_set_text);
CIV3_ADAPTER(popup_add_text, civ3::ui::popup_add_text);
CIV3_ADAPTER(popup_add_choice, civ3::ui::popup_add_choice);
CIV3_ADAPTER(popup_construct, civ3::ui::popup_construct);
CIV3_ADAPTER(popup_show, civ3::ui::popup_show);
