// The popup's layout of its text and its draw of it (docs/re/engine-controls.md,
// "The popup's layout"): the slots that popup_show calls before it makes the
// popup's window (ready, 0x184) and after it places it (place, 0x58). The
// layout measures the text's lines, the picture beside them and the
// buttons' row, and sizes the popup; the draw fills its background, draws
// its picture and its text, and leaves where the choices go.
#include "civ3/engine/flc.h"
#include "civ3/override.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_set_style_braces);
CIV3_HAND_WRITTEN(surface_set_style_brackets);
CIV3_HAND_WRITTEN(surface_set_style1);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(surface_line_height);
CIV3_HAND_WRITTEN(surface_reset_links);
CIV3_HAND_WRITTEN(surface_tile);
CIV3_HAND_WRITTEN(popup_set_choice_height);
CIV3_HAND_WRITTEN(popup_set_choice_spacing);
CIV3_HAND_WRITTEN(popup_set_position);
CIV3_HAND_WRITTEN(list_part_select_id);
CIV3_HAND_WRITTEN(surface_wrap);
CIV3_RECOMPILED(surface_begin_text_measure);
CIV3_RECOMPILED(surface_append_text_measure);
CIV3_RECOMPILED(surface_end_text_measure);
CIV3_RECOMPILED(surface_draw_paragraphs);
CIV3_RECOMPILED(popup_choices_measure);
CIV3_RECOMPILED(picker_selected_text);
CIV3_RECOMPILED(text_field_group_set_limits);
CIV3_RECOMPILED(window_move);
CIV3_RECOMPILED(form_clear);
CIV3_HAND_WRITTEN(sprite_draw);

namespace civ3::ui {
namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
int32_t rdi(const rc::Cpu& c, uint32_t a) { return static_cast<int32_t>(rc::rd32(c.mem, a)); }
int32_t add(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t sub(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t mul(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }

// The popup's vtable's slots that these call [guess: their purposes].
enum Slot : uint32_t {
	own_background = 0x1a0,            // (): non-zero if it draws its own (every popup's returns 0)
	lay_out_buttons = 0x194,           // ()
	laid_out = 0x188,                  // ()
};

// jgl's slot 0x9c, which sets the scale of what is drawn (x, y, divisor)
// [guess], and its screen's width (0xa8).
constexpr uint32_t jgl_scale = 0x9c, jgl_screen_width = 0xa8;
// A jgl surface's width and height (its slots 0xd8 and 0xdc).
constexpr uint32_t jgl_width = 0xd8, jgl_height = 0xdc;

// Members of the popup's choices that the layout gives the popup's answer
// to, or its default choice: the check box's, the list box's and the
// list's notice of a choice (popup_answer_running), the text field's
// default, and the picture grid's draw hook, its two words and its scale.
constexpr uint32_t check_notice_at = 0x14f8, box_notice_at = 0x14c4, list_notice_at = 0x14dc,
                   text_field_at = 0x15e4, grid_hook_at = 0x15c0, grid_words_at = 0x15c4,
                   grid_word2_at = 0x15dc, grid_scale_at = 0x1578;
constexpr uint32_t choices_kind_at = 0x166c;
// The kinds of the choices (popup_choices_set_kind's).
enum Kind : int32_t { none = -1, check_box = 1, list_box = 2, text_field = 4, picture_grid = 8 };
// The choices' list part: its flags (popup.cpp's choices_flags), its
// width and height as laid out, the width and height it wants, and its
// default choice (none for -1).
constexpr uint32_t part_flags = 0x24, part_width = 0x30, part_height = 0x34, part_want_width = 0x60,
                   part_want_height = 0x64, part_selected = 0xf0;
// A line's kind (its item's word +8, popup_add_text's from its leading
// carets): after "^^" a line on its own, which is wrapped, and a lone "^"
// an empty line of a line's height; the others (plain, and after one "^")
// run on with the lines before them.
constexpr int32_t line_wrapped = 2, line_blank = 3;
// The font of the form's title.
constexpr uint32_t form_title_font = 0x164;

// The text's measure (0x005ffab0 to 0x005ffbb0): begun with a first line
// and a width, lines added, and ended with the height of the lines.
struct Measure {
	rc::Cpu& c;
	uint32_t surface;
	void begin(uint32_t text, int32_t width) { call_method(c, civ3_surface_begin_text_measure, surface, {text, u32(width)}); }
	void add(uint32_t text) { call_method(c, civ3_surface_append_text_measure, surface, {text}); }
	int32_t end() { return static_cast<int32_t>(call_method(c, civ3_surface_end_text_measure, surface)); }
};

uint32_t part_of(const rc::Cpu& c, Popup self) {
	const uint32_t choices = self.addr + Popup::choices_at;
	return choices + 4 + rd32(c, rd32(c, choices + 4) + 8);
}

uint32_t surface_of(Popup self) { return self.frame() + Form::surface_at; }

// The text's styles and fonts on the frame's surface.
void set_styles(rc::Cpu& c, Popup self) {
	const uint32_t s = surface_of(self);
	const auto style = [&](rc::HostFn fn, uint32_t k) {
		call_method(c, fn, s,
		            {u32(self.text_colors()[k]), u32(self.shadow_colors()[k]), u32(self.shadow_dx()[k]),
		             u32(self.shadow_dy()[k])});
	};
	style(civ3_surface_set_style0, 0);
	style(civ3_surface_set_style_braces, 1);
	style(civ3_surface_set_style_brackets, 2);
	style(civ3_surface_set_style1, 3);
	call_method(c, civ3_surface_set_font, s, {self.fonts()[0], self.fonts()[1], self.fonts()[2], self.fonts()[3]});
}

// The popup in its owner: its choices' height and spacing (what the owner
// leaves of them), its place the owner's, and the choices' flags 1 and 2.
void place_in_owner(rc::Cpu& c, Popup self, int32_t height, int32_t spacing) {
	call_method(c, civ3_popup_set_choice_height, self.addr, {u32(height)});
	call_method(c, civ3_popup_set_choice_spacing, self.addr, {u32(spacing)});
	call_method(c, civ3_popup_set_position, self.addr, {u32(self.owner_x()), u32(self.owner_y())});
	const uint32_t flags = part_of(c, self) + part_flags;
	rc::wr32(c.mem, flags, rd32(c, flags) | 3);
}

int32_t surface_width(rc::Cpu& c, uint32_t surface) {
	const uint32_t j = rd32(c, surface + 4);
	return j ? static_cast<int32_t>(call_virtual(c, j, jgl_width)) : 0;
}
int32_t surface_height(rc::Cpu& c, uint32_t surface) {
	const uint32_t j = rd32(c, surface + 4);
	return j ? static_cast<int32_t>(call_virtual(c, j, jgl_height)) : 0;
}

void jgl_set_scale(rc::Cpu& c, uint32_t x, uint32_t y, uint32_t divisor) {
	if (const uint32_t jgl = rd32(c, globals::jgl)) call_virtual(c, jgl, jgl_scale, {x, y, divisor});
}

// The width of `text` on `surface`.
int32_t text_width(rc::Cpu& c, uint32_t surface, uint32_t text) {
	return static_cast<int32_t>(call_method(c, civ3_surface_text_width, surface, {text}));
}

} // namespace

// The layout (slot 0x184): the text's styles, the margins (half again on a
// screen 1024 or more wide, unless the popup is big), the picture's place,
// the width (the choices', the title's and a picker's, at the least), the
// choices' default and notices by their kind, the text's height, the
// buttons' size and the popup's. 0, or the choices' layout's error where
// the popup in its owner has the flag 2.
uint32_t popup_prepare(rc::Cpu& c, Popup self) {
	set_styles(c, self);
	const uint32_t flags = self.flags();
	// The rows of buttons: those before the choices, Cancel's and OK's.
	self.unknown_1f88() = self.unknown_1384();
	if (flags & Popup::cancel) self.unknown_1f88() = add(self.unknown_1f88(), 1);
	if (!(flags & (Popup::no_ok | Popup::hidden))) self.unknown_1f88() = add(self.unknown_1f88(), 1);

	// The margins.
	if (self.owner()) {
		self.button_bottom() = 0;
		self.button_gap() = static_cast<int32_t>(self.text_flags()[1]);
	} else if (!(flags & Popup::big) && rd32(c, globals::jgl) &&
	           static_cast<int32_t>(call_virtual(c, rd32(c, globals::jgl), jgl_screen_width)) >= 0x400) {
		self.button_bottom() = mul(static_cast<int32_t>(self.text_flags()[0]), 3) / 2;
		self.button_gap() = mul(static_cast<int32_t>(self.text_flags()[1]), 3) / 2;
	} else {
		self.button_bottom() = static_cast<int32_t>(self.text_flags()[0]);
		self.button_gap() = static_cast<int32_t>(self.text_flags()[1]);
	}
	self.unknown_1fc0() = self.text_margins()[2];
	self.unknown_1fc4() = self.text_margins()[3];
	self.unknown_1fc8()[0] = self.text_margins()[0];
	self.unknown_1fc8()[1] = self.text_margins()[1];

	// The picture beside the text, scaled, and its gap from the text where
	// there is text.
	const NameList lines(c, self.addr + Popup::texts_at);
	if (const uint32_t picture = static_cast<uint32_t>(self.unknown_13d8())) {
		const Sprite p(c, picture);
		const int32_t gap = lines.count() ? self.button_gap() : 0;
		const int32_t num = self.unknown_1fdc()[0], den = self.unknown_1fdc()[1];
		if (!den) divide_error(c, "popup_prepare");
		self.unknown_1fac()[1] = add(add(mul(p.unknown_10(), num) / den, self.button_bottom()), gap);
		self.unknown_1fac()[2] = mul(p.uncut_height(), num) / den;
	} else {
		self.unknown_1fac()[1] = 0;
		self.unknown_1fac()[2] = 0;
	}
	const int32_t button_font_height = rdi(c, self.button_fonts()[0] + 0x10);

	if (self.owner()) {
		const int32_t height = sub(sub(sub(self.owner_width(), add(self.button_bottom(), self.button_bottom())),
		                               self.text_margins()[1]),
		                           self.text_margins()[0]);
		const int32_t buttons = self.unknown_1f88() ? self.button_height() : 0;
		const int32_t spacing =
		    sub(sub(sub(self.owner_height(), self.unknown_1fc4()), self.unknown_1fc0()), buttons);
		place_in_owner(c, self, height, spacing);
	}
	call_method(c, civ3_popup_choices_measure, self.addr + Popup::choices_at);

	// The width: in its owner, the choices'; else the widest of the
	// choices, the picture, the title and a picker's choice, and the margins.
	const uint32_t part = part_of(c, self);
	const auto want = [&](uint32_t want_at, uint32_t laid_at) {
		const int32_t w = rdi(c, part + want_at);
		return w ? w : rdi(c, part + laid_at);
	};
	if (self.owner()) {
		self.width() = want(part_want_width, part_width);
		self.height() = want(part_want_height, part_height);
	} else {
		const int32_t choices = want(part_want_width, part_width);
		self.width() = choices > self.unknown_1fac()[1] ? want(part_want_width, part_width) : self.unknown_1fac()[1];
		if (const uint32_t title_font = rd32(c, self.addr + form_title_font)) {
			const uint32_t own = self.addr + Form::surface_at;
			call_method(c, civ3_surface_set_font, own, {title_font, 0, 0, 0});
			const int32_t width = self.width();
			self.width() = width > text_width(c, own, self.parent()) ? width : text_width(c, own, self.parent());
			call_method(c, civ3_surface_set_font, surface_of(self),
			            {self.fonts()[0], self.fonts()[1], self.fonts()[2], self.fonts()[3]});
		}
		int32_t least = 0;
		const uint32_t picker = rd32(c, globals::text_param_lists);
		if (picker && call_method(c, civ3_picker_selected_text, picker)) {
			const uint32_t own = self.addr + Form::surface_at;
			int32_t w = text_width(c, own, call_method(c, civ3_picker_selected_text, picker));
			w = w < 200 ? 200 : text_width(c, own, call_method(c, civ3_picker_selected_text, picker));
			least = add(add(w, self.unknown_1fac()[1]), 50);
		}
		const int32_t w = self.width() > least ? self.width() : least;
		self.width() = self.text_style() == -1 ? add(w, add(self.button_bottom(), self.button_bottom()))
		                                       : add(add(self.button_bottom(), self.text_style()), w);
	}
	self.unknown_1f9c()[0] = rdi(c, part + part_want_height);

	// The choices' default and the notice of a choice, by their kind.
	const uint32_t choices = self.addr + Popup::choices_at;
	const int32_t preset = self.unknown_5c4();
	switch (rdi(c, self.addr + choices_kind_at)) {
	case Kind::none:
		break;
	case Kind::check_box:
		rc::wr32(c.mem, self.addr + check_notice_at, entries::popup_answer_running);
		break;
	case Kind::list_box:
		if (preset != -1) direct<list_box_select>(c, ListBox(c, choices), preset);
		else direct<list_box_select_row>(c, ListBox(c, choices), 0, 1);
		rc::wr32(c.mem, self.addr + box_notice_at, entries::popup_answer_running);
		break;
	case Kind::text_field:
		if (preset != -1) call_method(c, civ3_text_field_group_set_limits, self.addr + text_field_at, {u32(preset)});
		break;
	case Kind::picture_grid:
		rc::wr32(c.mem, self.addr + grid_words_at, u32(self.unknown_2038()[0]));
		rc::wr32(c.mem, self.addr + grid_word2_at, u32(self.unknown_2038()[1]));
		rc::wr32(c.mem, self.addr + grid_hook_at, u32(self.unknown_2038()[2]));
		rc::wr32(c.mem, self.addr + grid_scale_at, u32(self.unknown_1fdc()[0]));
		rc::wr32(c.mem, self.addr + grid_scale_at + 4, u32(self.unknown_1fdc()[1]));
		break;
	default:
		if (preset != -1) call_method(c, civ3_list_part_select_id, part, {u32(preset)});
		else rc::wr32(c.mem, part + part_selected, 0);
		rc::wr32(c.mem, self.addr + list_notice_at, entries::popup_answer_running);
		break;
	}

	// The text's height, its lines measured in runs between the lines that
	// wrap or are blank, in the width the margins and the picture leave.
	if (sub(lines.count(), 1) >= 0) {
		lines.index() = 0;
		lines.cursor() = lines.first().get();
	}
	const int32_t width = sub(sub(sub(self.width(), add(self.button_bottom(), self.button_bottom())),
	                              self.unknown_1460()),
	                          self.unknown_1fac()[1]);
	const auto item = [&] { return NameItem(c, NameNode(c, lines.cursor().get()).item().get()); };
	const auto name = [&] { return lines.first() ? item().name().get() : 0u; };
	Measure measure{c, surface_of(self)};
	const auto grow = [&](int32_t h) { self.unknown_1fac()[0] = add(self.unknown_1fac()[0], h); };
	self.unknown_1fac()[0] = 0;
	const int32_t kind = lines.first() ? static_cast<int32_t>(item().unknown_8()) : 0;
	if (kind == line_blank || kind == line_wrapped) {
		const int32_t h = kind == line_blank
		                      ? static_cast<int32_t>(call_method(c, civ3_surface_line_height, surface_of(self)))
		                      : static_cast<int32_t>(call_method(c, civ3_surface_wrap, surface_of(self),
		                                                         {name(), u32(width), 0, 0}));
		grow(h);
		measure.begin(0, width);
	} else {
		measure.begin(name(), width);
	}
	for (int32_t i = 0; i < sub(lines.count(), 1); ++i) {
		if (lines.first()) {
			lines.cursor() = NameNode(c, lines.cursor().get()).next().get();
			lines.index() = add(lines.index(), 1);
			if (lines.index() == lines.count()) lines.index() = 0;
		}
		const uint32_t text = lines.cursor() ? name() : 0;
		const int32_t k = lines.first() ? static_cast<int32_t>(item().unknown_8()) : 0;
		if (!k) {
			measure.add(name());
			continue;
		}
		grow(measure.end());
		if (k == line_wrapped || k == line_blank) {
			const int32_t h =
			    k == line_wrapped
			        ? static_cast<int32_t>(call_method(c, civ3_surface_wrap, self.addr + Form::surface_at,
			                                           {text, u32(width), 0, 0}))
			        : static_cast<int32_t>(call_method(c, civ3_surface_line_height, surface_of(self)));
			grow(h);
			measure.begin(0, width);
		} else {
			measure.begin(name(), width);
		}
	}
	grow(measure.end());
	const int32_t text_height = self.unknown_1fac()[0];

	// The buttons: a row's height, and their width in what the margins and
	// the gaps between them leave.
	const int32_t rows = self.unknown_1f88();
	if (rows) {
		self.button_height() = mul(button_font_height, 7) / 4;
		const int32_t room = sub(add(-add(self.button_bottom(), self.button_bottom()), self.width()),
		                         mul(sub(rows, 1), self.button_gap()));
		self.button_width() = room / rows;
	} else {
		self.button_height() = 0;
		self.button_width() = 0;
	}
	if (self.owner() && (self.flags() & 2)) {
		call_method(c, civ3_popup_set_choice_spacing, self.addr,
		            {u32(sub(sub(sub(self.owner_height(), add(self.button_gap(), self.button_gap())), text_height),
		                     self.button_height()))});
		if (const uint32_t error = call_method(c, civ3_popup_choices_measure, choices)) return error;
	}
	call_virtual(c, self.addr, lay_out_buttons);
	if (self.flags() & Popup::hidden) self.button_height() = 0;

	// The popup's size: its owner's, or the text's (or the picture's,
	// whichever is higher), the choices' and the buttons' with the gaps and
	// the margins.
	const auto tallest = [&] {
		return self.unknown_1fac()[0] > self.unknown_1fac()[2] ? self.unknown_1fac()[0] : self.unknown_1fac()[2];
	};
	if (self.owner()) {
		const int32_t height = sub(sub(sub(self.owner_width(), add(self.button_bottom(), self.button_bottom())),
		                               self.unknown_1fc8()[1]),
		                           self.unknown_1fc8()[0]);
		const int32_t text = tallest();
		const int32_t buttons = self.unknown_1f88() ? self.button_height() : 0;
		const int32_t spacing =
		    sub(sub(sub(sub(self.owner_height(), self.unknown_1fc4()), buttons), text), self.unknown_1fc0());
		place_in_owner(c, self, height, spacing);
	}
	if (self.owner()) {
		self.width() = self.owner_width();
		self.height() = self.owner_height();
		if (rdi(c, self.addr + choices_kind_at) == Kind::none) {
			self.unknown_1f9c()[0] = 0;
			rc::wr32(c.mem, part + part_want_height, 0);
		}
	} else {
		int32_t h = add(add(add(tallest(), add(self.button_bottom(), self.button_bottom())), self.unknown_1f9c()[0]),
		                self.button_height());
		self.height() = h;
		if (self.unknown_1f9c()[0]) self.height() = add(self.button_gap(), h);
		if (self.button_height()) self.height() = add(self.height(), self.button_gap());
		self.height() = add(self.height(), add(self.unknown_1fc4(), self.unknown_1fc0()));
		self.width() = add(self.width(), add(self.unknown_1fc8()[1], self.unknown_1fc8()[0]));
	}

	// Where the choices go (popup_show's), in the frame.
	const bool framed = self.frame() != self.addr;
	rc::wr32(c.mem, globals::popup_choices_left,
	         u32(add(add(add(self.button_bottom(), framed ? self.x() : 0), self.unknown_1fc8()[0]),
	                 self.unknown_1fac()[1])));
	rc::wr32(c.mem, globals::popup_choices_top,
	         u32(add(add(add(self.unknown_1fac()[0], framed ? self.y() : 0), self.unknown_1fc0()),
	                 self.button_bottom())));
	call_virtual(c, self.addr, laid_out);
	return 0;
}

// The draw of the text (slot 0x58): in its own window, the window moved to
// its place and its background tiled (popup_13dc's surface, or the
// window's state where it has none or an owner); in a frame, at its place
// in the frame. Then its picture beside the text, scaled, and the text's
// lines in their styles, in the width the margins leave; where the
// choices go after them.
void popup_draw_text(rc::Cpu& c, Popup self) {
	jgl_set_scale(c, 1, 1, 1);
	const uint32_t own = self.addr + Form::surface_at;
	call_method(c, civ3_surface_reset_links, own);
	int32_t x = add(add(self.button_bottom(), self.unknown_1fc8()[0]), self.unknown_1460());
	int32_t y = add(self.button_bottom(), self.unknown_1fc0());
	const int32_t top = y;
	if (self.frame() == self.addr) {
		call_method(c, civ3_window_move, self.addr, {u32(self.x()), u32(self.y())});
		if (!call_virtual(c, self.addr, own_background)) {
			// The tiled background; popup_13dc's other two words, which no
			// code sets, are always null.
			const uint32_t background = u32(self.unknown_13dc()[0]);
			if (background && !self.owner()) {
				const int32_t h = surface_height(c, own);
				const int32_t w = surface_width(c, own);
				call_method(c, civ3_surface_tile, own, {background, 0, 0, 0, 0, u32(w), u32(h)});
			} else {
				call_method(c, civ3_form_clear, self.addr, {u32(self.unknown_1fdc()[2])});
			}
		}
	} else {
		call_virtual(c, self.addr, own_background);
		x = add(x, self.x());
		y = add(y, self.y());
	}
	// The picture, scaled by unknown_1fdc's two words, at its origin; the
	// draw hook (unknown_2038's third word) is always null, as the
	// constructor and the reset leave it.
	if (const uint32_t picture = u32(self.unknown_13d8())) {
		const int32_t num = self.unknown_1fdc()[0], den = self.unknown_1fdc()[1];
		jgl_set_scale(c, u32(num), u32(num), u32(den));
		rc::wr32(c.mem, globals::popup_drawing, self.addr);
		const Sprite p(c, picture);
		const uint32_t surface = self.frame() ? surface_of(self) : 0;
		if (!den) divide_error(c, "popup_draw_text");
		const int32_t py = sub(y, mul(p.origin_y(), num) / den);
		const int32_t px = sub(x, mul(p.origin_x(), num) / den);
		call_method(c, civ3_sprite_draw, picture, {surface, u32(px), u32(py), 0});
		rc::wr32(c.mem, globals::popup_drawing, 0);
		jgl_set_scale(c, 1, 1, 1);
	}
	x = add(x, self.unknown_1fac()[1]);
	const auto finish = [&](int32_t bottom) {
		rc::wr32(c.mem, globals::popup_choices_left, u32(sub(sub(x, self.unknown_1fac()[1]), self.unknown_1460())));
		const int32_t least = add(self.unknown_1fac()[2], top);
		rc::wr32(c.mem, globals::popup_choices_top, u32(bottom > least ? bottom : least));
	};
	if (!self.unknown_1fac()[0]) return finish(y);
	set_styles(c, self);
	const int32_t width = sub(sub(sub(sub(sub(self.width(), self.unknown_1fc8()[1]),
	                                      add(self.button_bottom(), self.button_bottom())),
	                                  self.unknown_1fc8()[0]),
	                              self.unknown_1fac()[1]),
	                          self.unknown_1460());
	const int32_t bottom = static_cast<int32_t>(call_method(
	    c, civ3_surface_draw_paragraphs, surface_of(self), {self.addr + Popup::texts_at, u32(x), u32(y), u32(width), 0}));
	finish(bottom);
}

} // namespace civ3::ui

CIV3_ADAPTER(popup_prepare, civ3::ui::popup_prepare);
CIV3_ADAPTER(popup_draw_text, civ3::ui::popup_draw_text);
