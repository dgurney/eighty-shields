// The popup's layout of its text and its draw of it: the slots that popup_show
// calls before it makes the popup's window (ready, 0x184) and after it
// places it (place, 0x58). The layout measures the text's lines, the picture
// beside them and the buttons' row, and sizes the popup; the draw fills its
// background, draws its picture and its text, and leaves where the choices
// go.
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/surface_tiles.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/window_manager.h"
#include "civ3/engine/snippets.h"
#include "civ3/ui/native/picker.h"
#include "civ3/ui/native/popup_choices_parts.h"
#include "civ3/ui/native/popup_defaults.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/ui/native/text_field_group.h"

namespace civ3::ui {
namespace {

using Choices = PopupChoicesStorage;
CIV3_GLOBAL(popup_drawing, popup_drawing, gaddr<Popup>);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t add(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t sub(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t mul(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }

// A line's kind (its item's word +8, popup_add_text's from its leading
// carets): after "^^" a line on its own, which is wrapped, and a lone "^"
// an empty line of a line's height; the others (plain, and after one "^")
// run on with the lines before them.
constexpr int32_t line_wrapped = 2, line_blank = 3;
// The text's measure (0x005ffab0 to 0x005ffbb0) keeps its accumulated
// height between runs of lines.
struct Measure {
	rc::Cpu& c;
	Surface surface;
	void begin(gaddr<const char> text, int32_t width) {
		direct<engine::surface_begin_text_measure>(c, surface, text, width);
	}
	void add(gaddr<const char> text) { direct<engine::surface_append_text_measure>(c, surface, text); }
	int32_t end() { return static_cast<int32_t>(direct<engine::surface_end_text_measure>(c, surface)); }
};

void set_fonts(rc::Cpu& c, Surface surface, Popup self) {
	direct<engine::surface_set_font>(c, surface, DrawingFont(c, self.fonts()[0]), DrawingFont(c, self.fonts()[1]),
	                                 DrawingFont(c, self.fonts()[2]), DrawingFont(c, self.fonts()[3]));
}

// The text's styles and fonts on the frame's surface.
void set_styles(rc::Cpu& c, Popup self) {
	const Surface surface = self.drawing_frame().surface();
	const auto set_style = [&]<auto method>(uint32_t k) {
		direct<method>(c, surface, u32(self.text_colors()[k]), u32(self.shadow_colors()[k]),
		              u32(self.shadow_dx()[k]), u32(self.shadow_dy()[k]));
	};
	set_style.operator()<engine::surface_set_style0>(0);
	set_style.operator()<engine::surface_set_style_braces>(1);
	set_style.operator()<engine::surface_set_style_brackets>(2);
	set_style.operator()<engine::surface_set_style1>(3);
	set_fonts(c, surface, self);
}

// The popup in its owner keeps the owner's available space.
void place_in_owner(rc::Cpu& c, Popup self, int32_t height, int32_t spacing) {
	direct<popup_set_choice_height>(c, self, height);
	direct<popup_set_choice_spacing>(c, self, spacing);
	direct<popup_set_position>(c, self, self.owner_x(), self.owner_y());
	self.choices_part().flags() |= ListBoxBase::fixed_height | ListBoxBase::fixed_width;
}

void jgl_set_scale(rc::Cpu& c, uint32_t x, uint32_t y, uint32_t divisor) {
	if (const Ptr<JglObject> jgl = jgl_object_ptr(c)) jgl->set_sprite_scale(c, x, y, divisor);
}

int32_t text_width(rc::Cpu& c, Surface surface, gaddr<const char> text) {
	return static_cast<int32_t>(direct<engine::surface_text_width>(c, surface, text));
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
	self.unknown_1f88() = self.script_button_count();
	if (flags & Popup::cancel) self.unknown_1f88() = add(self.unknown_1f88(), 1);
	if (!(flags & (Popup::no_ok | Popup::hidden))) self.unknown_1f88() = add(self.unknown_1f88(), 1);

	// The margins.
	if (self.owner()) {
		self.button_bottom() = 0;
		self.button_gap() = static_cast<int32_t>(self.text_flags()[1]);
	} else if (!(flags & Popup::big) && jgl_object_ptr(c) && jgl_object_ptr(c)->screen_width(c) >= 0x400) {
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
	const NameList lines = self.texts();
	if (const Sprite picture = *self.unknown_13d8()) {
		const Sprite p = picture;
		const int32_t gap = lines.count() ? self.button_gap() : 0;
		const int32_t num = self.unknown_1fdc()[0], den = self.unknown_1fdc()[1];
		if (!den) divide_error(c, "popup_prepare");
		self.unknown_1fac()[1] = add(add(mul(p.trimmed_width(), num) / den, self.button_bottom()), gap);
		self.unknown_1fac()[2] = mul(p.trimmed_height(), num) / den;
	} else {
		self.unknown_1fac()[1] = 0;
		self.unknown_1fac()[2] = 0;
	}
	const int32_t button_font_height = DrawingFont(c, self.button_fonts()[0]).baseline_height();

	if (self.owner()) {
		const int32_t height = sub(sub(sub(self.owner_width(), add(self.button_bottom(), self.button_bottom())),
		                               self.text_margins()[1]),
		                           self.text_margins()[0]);
		const int32_t buttons = self.unknown_1f88() ? self.button_height() : 0;
		const int32_t spacing =
		    sub(sub(sub(self.owner_height(), self.unknown_1fc4()), self.unknown_1fc0()), buttons);
		place_in_owner(c, self, height, spacing);
	}
	civ3::direct<civ3::ui::popup_choices_measure>(c, self.choices_storage());

	// The width: in its owner, the choices'; else the widest of the
	// choices, the picture, the title and a picker's choice, and the margins.
	const Choices choices = self.choices_storage();
	const ListBoxBase part = choices.virtual_part();
	const Surface own = self.form().surface();
	const auto choice_width = [&] { return part.window_width() ? part.window_width().get() : part.width().get(); };
	if (self.owner()) {
		self.width() = choice_width();
		self.height() = part.window_height() ? part.window_height().get() : part.height().get();
	} else {
		const int32_t measured = choice_width();
		self.width() = measured > self.unknown_1fac()[1] ? choice_width() : self.unknown_1fac()[1];
		const DrawingFont title_font(c, self.form().window().title_font());
		if (title_font) {
			const DrawingFont no_font(c, 0);
			direct<engine::surface_set_font>(c, own, title_font, no_font, no_font, no_font);
			const int32_t width = self.width();
			self.width() = width > text_width(c, own, self.title().get().as<const char>()) ? width : text_width(c, own, self.title().get().as<const char>());
			set_fonts(c, self.drawing_frame().surface(), self);
		}
		int32_t least = 0;
		const Picker picker(c, snippet_state::lists(c)[0].picker().get());
		if (picker && direct<picker_selected_text>(c, picker)) {
			int32_t width = text_width(c, own, direct<picker_selected_text>(c, picker));
			width = width < 200 ? 200 : text_width(c, own, direct<picker_selected_text>(c, picker));
			least = add(add(width, self.unknown_1fac()[1]), 50);
		}
		const int32_t w = self.width() > least ? self.width() : least;
		self.width() = self.text_style() == -1 ? add(w, add(self.button_bottom(), self.button_bottom()))
		                                       : add(add(self.button_bottom(), self.text_style()), w);
	}
	self.unknown_1f9c()[0] = part.window_height().get();

	// Each control gives its selected value to the running popup.
	const Code<uint32_t(), Convention::cdecl> answer = code_of<&popup_answer_running>();
	const int32_t preset = self.preset();
	switch (choices.kind().get()) {
	case uint32_t(-1):
		break;
	case Choices::check_kind:
		choices.check_box().on_choose() = answer.as<uint32_t(uint32_t)>();
		break;
	case Choices::list_kind:
		if (preset != -1) direct<list_box_select>(c, choices.list_box(), preset);
		else direct<list_box_select_row>(c, choices.list_box(), 0, 1);
		choices.list_box().on_chosen() = answer.as<void(int32_t)>();
		break;
	case Choices::text_kind:
		if (preset != -1) direct<text_field_group_set_limits>(c, choices.text_fields(), u32(preset));
		break;
	case Choices::grid_kind: {
		const ChoiceGrid grid = choices.grid();
		grid.select_picture() = self.unknown_2038()[0].get();
		grid.press_handlers()[5] = self.unknown_2038()[1].get();
		grid.draw_picture() = self.unknown_2038()[2].get().as<void(Sprite, Form, uint32_t, int32_t, int32_t)>();
		grid.scale_num() = self.unknown_1fdc()[0].get();
		grid.scale_den() = self.unknown_1fdc()[1].get();
		break;
	}
	default:
		if (preset != -1) direct<list_part_select_id>(c, part, preset);
		else part.selected() = 0;
		choices.radio_list().on_choice() = answer.as<void(int32_t)>();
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
	const auto item = [&] { return lines.current(); };
	const auto name = [&] { return lines.first() ? item().name().get().as<const char>() : gaddr<const char>(nullptr); };
	Measure measure{c, self.drawing_frame().surface()};
	const auto grow = [&](int32_t h) { self.unknown_1fac()[0] = add(self.unknown_1fac()[0], h); };
	self.unknown_1fac()[0] = 0;
	const int32_t kind = lines.first() ? static_cast<int32_t>(item().unknown_8()) : 0;
	if (kind == line_blank || kind == line_wrapped) {
		const int32_t h = kind == line_blank
		                      ? static_cast<int32_t>(direct<engine::surface_line_height>(c, self.drawing_frame().surface()))
		                      : static_cast<int32_t>(direct<engine::surface_wrap>(c, self.drawing_frame().surface(),
		                                                                          name(), width, nullptr, nullptr));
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
		const gaddr<const char> text = lines.cursor() ? name() : gaddr<const char>(nullptr);
		const int32_t k = lines.first() ? static_cast<int32_t>(item().unknown_8()) : 0;
		if (!k) {
			measure.add(name());
			continue;
		}
		grow(measure.end());
		if (k == line_wrapped || k == line_blank) {
			const int32_t h =
			    k == line_wrapped
			        ? static_cast<int32_t>(direct<engine::surface_wrap>(c, own, text, width, nullptr, nullptr))
			        : static_cast<int32_t>(direct<engine::surface_line_height>(c, self.drawing_frame().surface()));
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
		direct<popup_set_choice_spacing>(c, self,
		                                 sub(sub(sub(self.owner_height(), add(self.button_gap(), self.button_gap())),
		                                         text_height), self.button_height()));
		if (const uint32_t error = civ3::direct<civ3::ui::popup_choices_measure>(c, self.choices_storage())) return error;
	}
	self.layout_buttons(c);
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
		if (choices.kind() == uint32_t(-1)) {
			self.unknown_1f9c()[0] = 0;
			part.window_height() = 0;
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
	const bool framed = self.frame() != self.as<Form>().ptr();
	popup_choices_left(c) = add(add(add(self.button_bottom(), framed ? self.x() : 0), self.unknown_1fc8()[0]),
	                            self.unknown_1fac()[1]);
	popup_choices_top(c) = add(add(add(self.unknown_1fac()[0], framed ? self.y() : 0), self.unknown_1fc0()),
	                           self.button_bottom());
	self.finish_layout(c);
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
	const Surface own = self.form().surface();
	direct<engine::surface_reset_links>(c, own);
	int32_t x = add(add(self.button_bottom(), self.unknown_1fc8()[0]), self.unknown_1460());
	int32_t y = add(self.button_bottom(), self.unknown_1fc0());
	const int32_t top = y;
	if (self.frame() == self.as<Form>().ptr()) {
		direct<engine::window_move>(c, self.form().window(), u32(self.x()), u32(self.y()));
		if (!self.draw_background(c)) {
			// The tiled background; popup_13dc's other two words, which no
			// code sets, are always null.
			const gaddr<Surface> background = self.unknown_13dc()[0];
			if (background && !self.owner()) {
				const JglSurface drawing = drawing_surface(c, own);
				const int32_t h = drawing ? drawing.height(c) : 0;
				const int32_t w = drawing ? drawing.width(c) : 0;
				direct<engine::surface_tile>(c, own, Surface(c, background), 0, 0, 0, 0, u32(w), u32(h));
			} else {
				direct<engine::form_clear>(c, self.form(), u32(self.unknown_1fdc()[2]));
			}
		}
	} else {
		self.draw_background(c);
		x = add(x, self.x());
		y = add(y, self.y());
	}
	// The picture, scaled by unknown_1fdc's two words, at its origin; the
	// draw hook (unknown_2038's third word) is always null, as the
	// constructor and the reset leave it.
	if (const Sprite picture = *self.unknown_13d8()) {
		const int32_t num = self.unknown_1fdc()[0], den = self.unknown_1fdc()[1];
		jgl_set_scale(c, u32(num), u32(num), u32(den));
		popup_drawing(c) = self;
		const Sprite p = picture;
		const Surface surface = self.frame() ? self.drawing_frame().surface() : Surface::none(c);
		if (!den) divide_error(c, "popup_draw_text");
		const int32_t py = sub(y, mul(p.origin_y(), num) / den);
		const int32_t px = sub(x, mul(p.origin_x(), num) / den);
		direct<engine::sprite_draw>(c, p, surface, u32(px), u32(py), Palette::none(c));
		popup_drawing(c) = nullptr;
		jgl_set_scale(c, 1, 1, 1);
	}
	x = add(x, self.unknown_1fac()[1]);
	const auto finish = [&](int32_t bottom) {
		popup_choices_left(c) = sub(sub(x, self.unknown_1fac()[1]), self.unknown_1460());
		const int32_t least = add(self.unknown_1fac()[2], top);
		popup_choices_top(c) = bottom > least ? bottom : least;
	};
	if (!self.unknown_1fac()[0]) return finish(y);
	set_styles(c, self);
	const int32_t width = sub(sub(sub(sub(sub(self.width(), self.unknown_1fc8()[1]),
	                                      add(self.button_bottom(), self.button_bottom())),
	                                  self.unknown_1fc8()[0]),
	                              self.unknown_1fac()[1]),
	                          self.unknown_1460());
	const int32_t bottom = static_cast<int32_t>(direct<engine::surface_draw_paragraphs>(
	    c, self.drawing_frame().surface(), self.texts(), u32(x), y, u32(width), 0));
	finish(bottom);
}

} // namespace civ3::ui

CIV3_ADAPTER(popup_prepare, civ3::ui::popup_prepare);
CIV3_ADAPTER(popup_draw_text, civ3::ui::popup_draw_text);
