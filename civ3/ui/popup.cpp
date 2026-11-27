// The popup (civ3/include/civ3/ui/popup.h): the game's popup form, the
// setters of its text and its list of choices, its constructor, and its
// showing, which lays it out and runs its modal loop. The original inlines
// the getters and setters of one field each, the name lists' constructors,
// the engine's string copies and heap, and the button's setters of its
// colours and settings.

#include "platform/host/autotest.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/ui/native/popup_choices_parts.h"
#include "civ3/ui/native/text_field_group.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/window_skin.h"
#include "civ3/engine/native/window_layout.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/net/layer_globals.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/window_state.h"
#include "civ3/game/scenario.h"
#include "civ3/engine/arena.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/game/audio.h"
#include "civ3/ui/controls.h"
#include "civ3/net/multiplayer.h"
#include "civ3/source_literals.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/source_literals.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/net/mp_screens.h"
#include "civ3/guest/override.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/native/popup_defaults.h"

#include <cstring>


namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The virtual base of the choices' list (the class with a virtual base at
// Popup::choices_at), from its vbtable's second entry.


// The kinds of the choices' list at its 0x204 (its virtual base's), which
// popup_add_choice tells apart: a list box's, and the kinds whose choices
// are its text's lines.
constexpr uint32_t kind_list_box = 2;
// The flags in the choices' list's virtual base that the constructor sets
// [guess: its text drawn and its lines kept].
// The name list's fields that its add takes the item from: its text, its
// alignment and a value.


CIV3_GLOBAL(popup_form, popup_form, Popup);
CIV3_GLOBAL(popup_depth, popup_depth, uint32_t);
CIV3_GLOBAL(popup_last_place, popup_last_place, int32_t[2]);
CIV3_GLOBAL_INIT(popup_cancelled, popup_cancelled, int32_t, -1);
CIV3_GLOBAL(advisor_portraits, advisor_sprites, embed<Sprite>[96]);

// The window's style bits that popup_show adds to the popup's.
enum WindowStyle : uint32_t {
	framed = 0x1,                      // without an owner, unless its frame has no top
	owned = 0x400000,                  // with an owner
	topmost = 0x10000000,              // where the windows' frame has its first sprite (window_frame_defaults) [guess: topmost]
	pictured = 0x10000,                // with a picture
	hidden_style = 0x1000,             // a hidden or not-now popup's
	unframed = 0x80000,                // no_frame, or with an owner
	popup_style_bit = 0x800,           // always
	style_20 = 0x20,                   // the popup's flag 0x20 [guess]
};

// The colour white (an inlined getter's with 255, 255, 255), RGB555's, with
// bit 31 marking the colour as RGB. The originals ask jgl's IsRGB565 (slot
// 0xb4) for it and for the list's frame, which answers 0
// (jgl/include/jgl/surface.h, SurfaceFormat).
constexpr uint32_t white = 0x80007FFFu;

// The name list's cursor before its first node (the last), and its next
// node's name, or none past the list's end.
// Both from `depth` below the entry esp.
void list_seek_last(rc::Cpu& c, uint32_t depth, NameList list) { direct_at<name_list_seek>(c, depth, list, -1); }
gaddr<char> list_next_name(rc::Cpu& c, uint32_t depth, NameList l) {
	direct_at<name_list_next>(c, depth, l);
	return l.cursor() ? name_list_cursor_name(c, l) : nullptr;
}

// The text of an OK or Cancel button: the popup's own, made from the label
// (or the built-in text where the game sets none) where it has none, freed
// where the popup wants no texts.
void button_text(rc::Cpu& c, Popup self, Ptr<Field<int8_t>> text, gaddr<int8_t> label, gaddr<const char> builtin) {
	const bool none = self.flags() & Popup::no_texts;
	if (!text && !none) {
		const gaddr<const char> from = label ? label.as<const char>() : builtin;
		const Bytes source(c, from);
		const gaddr<void> block = direct<crt::malloc>(c, static_cast<uint32_t>(source.str().size()) + 1);
		Bytes(c, block).at<uint8_t>(0).set(0);
		Bytes(c, block).strcpy(source);
		text.set(block.as<int8_t>());
	} else if (text && none) {
		direct<crt::free>(c, text.get());
		text = nullptr;
	}
}

// A button's look from the popup's: its colours (or pictures, where it
// has all three), its fonts, its text's styles and its settings.
void style_button(rc::Cpu& c, Popup self, Button b, const gaddr<Sprite>* pictures) {
	if (pictures && pictures[0] && pictures[1] && pictures[2]) {
		for (uint32_t k = 0; k < 3; ++k) b.images()[k] = pictures[k];
	} else {
		for (uint32_t k = 0; k < 3; ++k) {
			b.state_fills()[k] = self.button_art()[0][k].get().as<SurfaceFrame>();
			for (uint32_t kind = 0; kind < 9; ++kind)
				b.piece_sprites()[kind][k] = self.button_art()[kind + 1][k].get().as<Sprite>();
		}
	}
	civ3::direct<civ3::engine::surface_set_font>(c, b.control().form().surface(),
		civ3::DrawingFont(c, self.button_fonts()[0]), civ3::DrawingFont(c, self.button_fonts()[1]),
		civ3::DrawingFont(c, self.button_fonts()[2]), civ3::DrawingFont::none(c));
	b.as<::civ3::Window>().refresh(c);
	const Control control = b.control();
	const auto style = [&]<auto SetStyle>(uint32_t k) {
		direct<SetStyle>(c, control, self.button_text_colors()[k], u32(self.button_shadow_colors()[k]),
		                 self.button_shadow_dx()[k], self.button_shadow_dy()[k]);
	};
	style.operator()<button_set_text_style0>(0);
	style.operator()<button_set_text_style1>(1);
	style.operator()<button_set_text_style2>(2);
	control.setting_5fc() = self.button_setting_5fc();
	control.setting_600() = self.button_settings()[0];
	control.setting_604() = self.button_settings()[1];
	control.setting_608() = self.button_settings()[2];
	control.setting_60c() = self.button_settings()[3];
	control.setting_610() = self.button_settings()[4];
}

} // namespace

gaddr<Popup> get_popup_form(rc::Cpu& c) { return popup_form(c).ptr().as<Popup>(); }

void popup_drop_picture(rc::Cpu&, Popup popup, Sprite picture) {
	if (popup.unknown_13d8() == picture) popup.unknown_13d8() = nullptr;
}

int32_t popup_set_text_key(rc::Cpu& c, Popup self, gaddr<const char> script, gaddr<const char> key, int32_t a,
                           gaddr<const char> b, uint32_t flags) {
	return self.read_script(c, script, key, a, b, flags, gaddr<Window>(nullptr));
}

int32_t popup_form_set_text(rc::Cpu& c, Popup self, gaddr<const char> script, gaddr<const char> key, int32_t a,
                            gaddr<const char> b, uint32_t flags, gaddr<Window> c6) {
	return self.read_script(c, script, key, a, b, flags, c6);
}

int32_t popup_add_text(rc::Cpu& c, Popup self, gaddr<const char> text, bool first) {
	if (!text) return 3;
	// The prefix of its alignment: "^" alone is 3, "^" and another byte 1,
	// "^^" 2 (the byte after it skipped too if it is a third "^").
	gaddr<const char> t = text;
	int32_t align = 0;
	if (Bytes(c, t).at<uint8_t>(0).get() == '^') {
		const uint8_t next = Bytes(c, t).at<uint8_t>(1).get();
		if (!next) {
			align = 3;
			t += 1;
		} else if (next != '^') {
			align = 1;
			t += 1;
		} else {
			align = 2;
			t += Bytes(c, t).at<uint8_t>(2).get() == '^' ? 3 : 2;
		}
	}
	const NameList texts = self.texts();
	uint32_t added;
	if (first) {
		added = direct<name_list_add_first>(c, texts, gaddr<const char>(t), 0, align, 0);
	} else {
		texts.name().set(t.as<int8_t>());
		texts.unknown_20() = align;
		texts.tag() = 0;
		added = direct<name_list_add>(c, texts, 0);
	}
	return added ? 1 : 0;
}

int32_t popup_add_choice(rc::Cpu& c, gaddr<void> choices, gaddr<const char> text, int32_t value) {
	const PopupChoicesStorage storage = PopupChoicesStorage(c, choices.as<PopupChoicesStorage>());
	switch (storage.kind()) {
	case kind_list_box:
		return civ3::direct<civ3::ui::list_box_add>(c, civ3::ListBox(c, choices.as<civ3::ListBox>()),
			text, value, 0);
	case 1:
	case 4:
	case 8:
	case 16:
		return static_cast<int32_t>(
			civ3::direct<civ3::ui::choice_list_add>(c, storage.list_vbtable().virtual_base<ListBoxBase>(2),
				text, value));
	default:
		return 0;
	}
}

Popup popup_construct(rc::Cpu& c, Popup self) {
	civ3::direct<civ3::engine::form_construct>(c, self.as<civ3::Form>());
	civ3::direct<civ3::engine::arena_construct>(c, self.choices_arena());
	direct<button_construct>(c, self.ok_button());
	direct<button_construct>(c, self.cancel_button());
	civ3::direct<civ3::engine::sprite_construct>(c, self.picture_sprite());
	direct<name_list_construct>(c, self.script_button_labels(), 1);
	direct<name_list_construct>(c, self.texts(), 1);
	direct<popup_choices_construct>(c, self.choices_storage(), 1);
	civ3::direct<civ3::ui::table_construct>(c, self.table());
	const Form form = self.form();
	form.window().vtable() = CIV3_VTABLE(popup_base_vtable);
	form.surface().vtable() = CIV3_VTABLE(popup_part_base_vtable);
	self.unknown_574() = 0;
	self.style() = popup_style(c).get();
	self.choices_hook() = popup_choices_hook(c).get();
	civ3::bytes_of(self.choices_shown()).copy(civ3::bytes_of(popup_choices_shown(c)), 0x118);
	civ3::bytes_of(self.choices_hidden()).copy(civ3::bytes_of(popup_choices_hidden(c)), 0x118);
	for (uint32_t kind = 0; kind < 10; ++kind)
		for (uint32_t k = 0; k < 3; ++k)
			self.button_art()[kind][k] = popup_button_art(c)[kind][k].get();
	self.unknown_1460() = 0;
	self.text_style() = -1;
	self.ok_text() = nullptr;
	self.cancel_text() = nullptr;
	self.ok_tooltip() = nullptr;
	self.cancel_tooltip() = nullptr;
	self.frame().set(self.form());
	self.script_button_count() = 0;
	self.result() = 0;
	self.flags() = 0;
	self.unknown_1f84() = 0;
	self.preset() = -1;
	for (uint32_t k = 0; k < 8; ++k) self.choice_buttons()[k] = nullptr;
	self.title() = 0;
	// The last two the other way round.
	for (uint32_t k = 0; k < 4; ++k)
		self.text_margins()[k] = popup_text_margins(c)[k < 2 ? k : 5 - k].get();
	self.text_flags()[0] = popup_text_flags(c)[0].get();
	self.text_flags()[1] = popup_text_flags(c)[1].get();
	civ3::direct<civ3::engine::sprite_release>(c, self.picture_sprite());
	self.picture() = 0;
	self.unknown_13d8() = 0;
	for (uint32_t k = 0; k < 3; ++k) self.unknown_13dc()[k] = popup_13dc(c)[k].get();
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
	const PopupDefaults defaults = popup_defaults(c);
	for (uint32_t k = 0; k < 3; ++k) self.unknown_1fdc()[k] = defaults.unknown_1fdc()[k].get();
	for (uint32_t k = 0; k < 4; ++k) {
		self.fonts()[k] = popup_fonts(c)[k].get();
		self.text_colors()[k] = defaults.text_colors()[k].get();
		self.shadow_colors()[k] = defaults.text_shadow_colors()[k].get();
		self.shadow_dx()[k] = defaults.text_shadow_dx()[k].get();
		self.shadow_dy()[k] = defaults.text_shadow_dy()[k].get();
	}
	for (uint32_t k = 0; k < 3; ++k) self.unknown_2038()[k] = 0;
	for (uint32_t k = 0; k < 3; ++k) {
		self.button_fonts()[k] = popup_button_fonts(c)[k].get();
		self.button_text_colors()[k] = defaults.button_text_colors()[k].value().get();
		self.button_shadow_colors()[k] = defaults.button_shadow_colors()[k].get();
		self.button_shadow_dx()[k] = defaults.button_shadow_dx()[k].get();
		self.button_shadow_dy()[k] = defaults.button_shadow_dy()[k].get();
	}
	self.button_setting_5fc() = defaults.button_setting_5fc().value().get();
	for (uint32_t k = 0; k < 3; ++k) self.button_settings()[k] = defaults.button_settings()[k].get();
	self.button_settings()[3] = popup_button_settings(c)[0].get();
	self.button_settings()[4] = popup_button_settings(c)[1].get();
	self.default_parent().set(popup_parent(c).get());
	self.owner().set(popup_owner(c).window().get());
	self.owner_x() = static_cast<int32_t>(popup_owner(c).x().get());
	self.owner_y() = static_cast<int32_t>(popup_owner(c).y().get());
	self.owner_width() = static_cast<int32_t>(popup_owner_size(c)[0].get());
	self.owner_height() = static_cast<int32_t>(popup_owner_size(c)[1].get());
	if (self.owner()) {
		direct<popup_set_choice_height>(c, self, self.owner_width());
		direct<popup_set_choice_spacing>(c, self, self.owner_height());
		direct<popup_set_position>(c, self, self.owner_x(), self.owner_y());
		self.choices_part().flags() |= 3;
	}
	return self;
}

int32_t popup_show(rc::Cpu& c, Popup self, int32_t no_run, int32_t a) {
	const platform::host::autotest::WaitSite wait_site(civ3::entries::popup_show);
	if (!self.can_show(c)) return -1;
	const Field<uint32_t> kind = self.choices_storage().kind();
	// The choices' list of lines (in its second virtual base) and of their
	// buttons [guess], by their counts.
	if (!self.choices_part().rows().count()) kind.set(u32(-1));
	if (self.picture_grid().pictures().count().get() > 1 && !self.owner()) kind.set(8);
	if (self.owner() && civ3::direct<civ3::engine::window_shown>(c, civ3::Window(c, self.owner()))) {
		direct<popup_set_choice_height>(c, self, self.owner_width());
		direct<popup_set_choice_spacing>(c, self, self.owner_height());
		direct<popup_set_position>(c, self, self.owner_x(), self.owner_y());
		self.choices_part().flags() |= 3;
	} else {
		self.owner() = 0;
		self.flags() &= ~Popup::in_owner;
	}
	if (const uint32_t error = self.prepare_to_show(c)) return static_cast<int32_t>(error);
	if (no_run || (self.flags() & Popup::quiet)) return 0;

	const Window parent(c, self.owner() ? self.owner().get() : self.default_parent().get());
	const uint32_t flags = self.flags();
	uint32_t style = self.style();
	if (flags & 0x20) style |= style_20;
	style |= self.owner() ? owned : framed;
	if (engine::window_frame_defaults(c)[0].get()) style |= topmost;
	if (self.picture()) style |= pictured;
	if (flags & (Popup::hidden | Popup::not_now)) style |= hidden_style;
	if ((flags & Popup::no_frame) || self.owner()) style |= unframed;
	const Form form = self.form();
	const Window window = form.window();
	const bool own_frame = self.frame() == self.form();
	// The frame's sizes, which window_create reads through their address,
	// and where popup_show's buttons start, which the slot place_buttons
	// may move: locals whose addresses it passes.
	constexpr uint32_t depth = 0x40;

	civ3::storage_t<engine::WindowFrameMetrics> rect_storage{};
	const engine::WindowFrameMetrics rect = civ3::local_view<engine::WindowFrameMetrics>(rect_storage);
	civ3::storage_t<int32_t> at_y_storage{};
	civ3::storage_t<int32_t> at_x_storage{};
	Local<int32_t> at_x = civ3::local_view<int32_t>(at_x_storage), at_y = civ3::local_view<int32_t>(at_y_storage);
	civ3::storage_t<uint32_t> toggle_storage{};
	Local<uint32_t> toggle = civ3::local_view<uint32_t>(toggle_storage);
	if (own_frame) {
		self.layout_window_at(c, depth);
		int32_t width = window.frame_width();
		if (self.picture()) {
			const auto pw = Sprite(c, self.picture().get()).height().get();
			if (width < pw + 2 * window.frame_margin()) width = pw + 2 * window.frame_margin();
		}
		rect.title_height() = width;
		rect.border() = window.frame_top();
		rect.bottom_border() = window.frame_bottom();
		if (!window.frame_top()) style &= ~framed;
		if (const uint32_t error = civ3::direct_at<civ3::engine::window_create>(c, depth, self.as<civ3::Form>(),
			0, 0, self.width(), self.height(), self.title().get().as<const char>(), style | popup_style_bit, parent,
			civ3::Window::none(c), rect))
			return static_cast<int32_t>(error);
		const Surface surface = form.surface();
		for (uint32_t k = 0; k < 4; ++k) {
			surface.text_colors()[k] = static_cast<int32_t>(white);
			surface.shadow_colors()[k] = self.shadow_colors()[k];
			surface.shadow_dx()[k] = self.shadow_dx()[k];
			surface.shadow_dy()[k] = self.shadow_dy()[k];
		}
		civ3::direct_at<civ3::engine::surface_set_font>(c, depth, surface,
			*self.fonts()[0], *self.fonts()[1], *self.fonts()[2], *self.fonts()[3]);
		if (self.title()) civ3::direct_at<civ3::engine::window_set_title>(c, depth, self.as<civ3::Window>(),
			self.title().get().as<const char>());
		self.window_created_at(c, depth);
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
	self.place_window_at(c, depth);

	// The choices' list, of its kind, in the frame, at its line's place.
	int32_t top = static_cast<int32_t>(popup_choices_top(c).get());
	if (self.unknown_1fac()[0]) top += self.button_gap();
	const int32_t left = self.text_style() < 0 ? static_cast<int32_t>(popup_choices_left(c).get()) : self.text_style();
	if (static_cast<int32_t>(kind.get()) != -1) {
		if (self.flags() & Popup::text_framed) {
			self.choices_part().flags() |= 0x1000;
		}
		self.picture_grid().selected_frame() = self.flags() & 0x800;
		direct_at<popup_choices_set_kind>(c, depth, self.choices_storage(), kind.get(), self.frame()->window(), left, top, 0x80000);
		self.choices_window().open_at(c, depth, 0);
	}

	// The buttons, along their row from the left, or from the right where x
	// is negative.
	const int32_t step = self.button_width() + self.button_gap();
	const int32_t first_x = self.button_bottom();
	at_y = self.height() - self.button_bottom() - self.button_height() - self.unknown_1fc4();
	at_x = first_x;
	toggle = 0;
	if (self.ok_pictures()[0] && self.ok_pictures()[1] && self.ok_pictures()[2] && !(self.flags() & Popup::no_ok)) {
		const int32_t fw = form_width(c, depth, form);
		at_x = fw - 3 * (*self.ok_pictures()[0]).width().get();
	}
	self.position_buttons_at(c, depth, at_x.ptr(), at_y.ptr(), toggle.ptr());
	const auto x = [&] { return at_x.get(); };
	const int32_t placed_x = x();
	const int32_t y = at_y.get();
	const uint32_t toggled = toggle.get();
	const auto own_pictures = [&](Array<Ptr<Sprite>, 3> p, gaddr<Sprite>* out) {
		for (uint32_t k = 0; k < 3; ++k) out[k] = p[k];
		return out;
	};
	if (!(self.flags() & (Popup::hidden | Popup::buttons_hidden)) && own_frame) {
		if (!(self.flags() & Popup::no_ok)) {
			int32_t bx = x();
			if (bx < 0) bx -= step;
			else if (!self.ok_pictures()[0]) bx += self.script_button_count() * step;
			at_x = bx;
			button_text(c, self, self.ok_text(), popup_ok_label(c).get(), ::civ3::source_literals::str_ok.ptr());
			int32_t bw = self.button_width(), bh = self.button_height();
			if (self.ok_pictures()[0]) {
				bw = (*self.ok_pictures()[0]).width().get();
				bh = (*self.ok_pictures()[0]).height().get();
			}
			const Button ok = self.ok_button();
			direct_at<button_create>(c, depth, ok, self.ok_text().get().as<const char>(), -1, bx, y, bw, bh,
			                         self.ptr(), toggled);
			gaddr<Sprite> pictures[3];
			style_button(c, self, ok, own_pictures(self.ok_pictures(), pictures));
			const gaddr<int8_t> tip = self.ok_tooltip() ? self.ok_tooltip().get()
			                     : self.ok_text()  ? self.ok_text().get()
			                                       : popup_ok_label(c).get();
			direct_at<button_set_tooltip>(c, depth, ok, tip.as<const char>());
			ok.as<::civ3::Window>().close_at(c, depth);
		}
		int32_t bx = first_x;
		if (first_x < 0) bx = first_x - (self.unknown_1f88() - 1) * step;
		const NameList names = self.script_button_labels();
		list_seek_last(c, depth, names);
		for (int32_t k = 0; k < names.count().get(); ++k) {
			const Button block = Button(c, direct_at<crt::operator_new>(c, depth, Button::size).as<Button>());
			const Button made_button = block ? direct_at<button_construct>(c, depth, block) : Button::none(c);
			self.choice_buttons()[u32(k)].set(made_button);
			const gaddr<char> text = list_next_name(c, depth, names);
			const Button b = made_button;
			direct_at<button_create>(c, depth, b, text, k + 1, bx, y, self.button_width(),
			                         self.button_height(), self.ptr(), toggled);
			style_button(c, self, b, nullptr);
			b.as<::civ3::Window>().close_at(c, depth);
			bx += step;
		}
		if (self.flags() & Popup::cancel) {
			bx = placed_x;
			if (bx >= 0) bx += (self.unknown_1f88() - 1) * step;
			button_text(c, self, self.cancel_text(), popup_cancel_label(c).get(), ::civ3::source_literals::str_cancel.ptr());
			int32_t bw = self.button_width(), bh = self.button_height();
			if (self.cancel_pictures()[0]) {
				const int32_t fw = form_width(c, form);
				bx = fw - 2 * (*self.cancel_pictures()[0]).width().get();
				bw = (*self.cancel_pictures()[0]).width().get();
				bh = (*self.cancel_pictures()[0]).height().get();
			}
			const Button cancel = self.cancel_button();
			direct_at<button_create>(c, depth, cancel, self.cancel_text().get().as<const char>(), -2, bx, y, bw, bh,
			                         self.ptr(), toggled);
			gaddr<Sprite> pictures[3];
			style_button(c, self, cancel, own_pictures(self.cancel_pictures(), pictures));
			const gaddr<int8_t> tip = self.cancel_tooltip() ? self.cancel_tooltip().get()
			                     : self.cancel_text()  ? self.cancel_text().get()
			                                           : popup_cancel_label(c).get();
			direct_at<button_set_tooltip>(c, depth, cancel, tip.as<const char>());
			cancel.as<::civ3::Window>().close_at(c, depth);
		}
	}

	// Shown, with its buttons, and run.
	const auto hook = [&](PopupSound states, uint32_t shown) {
		if (!(self.flags() & Popup::no_hook)) {
			if (const Code<void(gaddr<void>, uint32_t)> callback = self.choices_hook())
				callback.at(c, depth, states.ptr(), shown);
		}
	};
	hook(self.choices_shown(), 1);
	self.as<::civ3::Window>().open_at(c, depth, 3);
	if (!(self.flags() & Popup::buttons_hidden)) {
		if (!(self.flags() & Popup::no_ok)) self.ok_button().as<::civ3::Window>().open_at(c, depth, 0);
		const NameList names = self.script_button_labels();
		list_seek_last(c, depth, names);
		for (int32_t k = 0; k < names.count().get(); ++k)
			::civ3::Window(c, self.choice_buttons()[u32(k)].get().as<::civ3::Window>()).open_at(c, depth, 0);
		if (self.flags() & Popup::cancel) self.cancel_button().as<::civ3::Window>().open_at(c, depth, 0);
	}
	int32_t ran = 0;
	const auto popup_running = net::net_globals::popup_running(c);
	const gaddr<void> running = popup_running.get();
	const uint32_t run_flag = (self.flags() & Popup::modal_flags) ? 1 : 0;
	if (!(self.flags() & (Popup::hidden | Popup::not_now)) && own_frame) {
		++popup_depth(c);
		popup_running.set(self.ptr());
		ran = static_cast<int32_t>(
			::civ3::Window(c, self.owner() ? self.owner().get() : self.as<Window>().ptr()).run_at(c, depth, run_flag, u32(a), 0));
		popup_running.set(running);
		popup_last_place(c)[0] = window.left().get();
		popup_last_place(c)[1] = window.top().get();
	}
	if ((self.flags() & Popup::not_now) && engine::window_system(c).modal_window() && !popup_running.get())
		self.as<::civ3::Window>().run_at(c, depth, run_flag | 2, u32(a), 0);
	if (!(self.flags() & (Popup::hidden | Popup::not_now | Popup::stays_open)) && own_frame) {
		const uint32_t d = popup_depth(c).get() - 1;
		popup_depth(c) = d;
		if (!d) popup_depth_reset(c) = 0;
		self.refresh_answer_at(c, depth);
		self.as<::civ3::Window>().close_at(c, depth);
		hook(self.choices_hidden(), 0);
	}
	// A list of names [guess]: its values as the texts' parameters.
	if (static_cast<int32_t>(kind.get()) == 4)
		for (uint32_t k = 0; k < 8; ++k)
			direct_at<engine::text_param_string>(c, depth, k,
				direct_at<text_field_group_text>(c, depth, self.choices_storage().text_fields(), k), -1, -1);
	if (!ran) return self.result();
	return (self.flags() & Popup::cancel) ? -1 : static_cast<int32_t>(popup_cancelled(c).get());
}

int32_t popup_begin_showing(rc::Cpu& c, GamePopup self) {
	const Popup popup = self.popup();
	constexpr uint32_t depth = 0x110;
	const auto screens_taken = [&] {
		return (the_game(c).preferences() & 0x20000000) ||
		       !direct_at<net::screens_free>(c, depth, the_mp_object(c), true, true);
	};
	if ((static_cast<uint32_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) & 0xff) && screens_taken() && (popup.flags() & Popup::not_now)) {
		// Its lines, a space between them, as far as 0x100 bytes take them.
		civ3::storage_t<char[0x100]> line_storage{};
		const Bytes line = civ3::bytes_of(civ3::local_view<char[0x100]>(line_storage));
		line.at<uint8_t>(0).set(0);
		const NameList texts = popup.texts();
		list_seek_last(c, depth, texts);
		for (int32_t k = 0; k < texts.count().get(); ++k) {
			const Bytes name(c, list_next_name(c, depth, texts));
			const size_t used = line.str().size();
			if (name.str().size() + 1 >= 0x100 - used) break;
			(line + static_cast<uint32_t>(used)).strcpy(name);
			if (k < texts.count().get() - 1)
				line.strcat(Bytes(c, ::civ3::source_literals::str_space.ptr()));
		}
		civ3::direct_at<civ3::ui::message_log_add>(c, depth, civ3::the_main_gui(c), line.ptr().as<const char>(), -1, -1);
		return 0;
	}
	direct<engine::window_frame_set_defaults>(c, engine::window_frame_initial(c).ptr());
	popup.flags() |= Popup::no_texts;
	const uint32_t color = 0x800056b2u;
	const Window list = popup.choices_window();
	direct<engine::window_set_margin>(c, list, 1);
	list.frame_light() = color;
	list.frame_dark() = color;
	if (self.with_advisor()) {
		civ3::direct<civ3::game::play_sound_effect>(c, 0x16);
		if (self.advisor() == GamePopup::no_advisor) return 1;
		const int32_t era = civ3::player(c, u32(civ3::the_main_screen(c).screen_player())).era();
		const Form head = self.head();
		const Sprite sprite = advisor_portraits(c)[u32((era + self.advisor() * 4) * 4 + self.mood())];
		head.window().open(c, 0);
		civ3::direct<civ3::engine::sprite_draw>(c, sprite,
			head.surface(), 0, 0, civ3::Palette::none(c));
		head.window().present(c);
		return 1;
	}
	civ3::direct<civ3::game::play_sound_effect>(c, 0x18);
	if (self.centred()) {
		popup.prepare_to_show(c);
		const int32_t y = (civ3::the_scenario(c).screen_height().get() - popup.height()) / 2;
		const int32_t x = (civ3::the_scenario(c).screen_width().get() - popup.width()) / 2;
		direct<popup_set_position>(c, popup, x, y);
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
