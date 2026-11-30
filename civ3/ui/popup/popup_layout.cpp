// The popup's layout of its text and its draw of it: the slots that popup_show
// calls before it makes the popup's window (ready, 0x184) and after it
// places it (place, 0x58). The layout measures the text's lines, the picture
// beside them and the buttons' row, and sizes the popup; the draw fills its
// background, draws its picture and its text, and leaves where the choices
// go.
#include "civ3/engine/drawing.h"
#include "civ3/engine/state.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/engine/snippets.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/text_field_group.h"
#include "civ3/ui/state.h"

namespace civ3::ui {
namespace {

using Choices = PopupChoices;
CIV3_GLOBAL(popup_drawing, popup_drawing, Popup*);

// A line's kind (its item's word +8, popup_add_text's from its leading
// carets): after "^^" a line on its own, which is wrapped, and a lone "^"
// an empty line of a line's height; the others (plain, and after one "^")
// run on with the lines before them.
constexpr int32_t line_wrapped = 2, line_blank = 3;
// The text's measure (0x005ffab0 to 0x005ffbb0) keeps its accumulated
// height between runs of lines.
struct Measure {
		Surface* surface;
	void begin(const char* text, int32_t width) {
		engine::surface_begin_text_measure(surface, text, width);
	}
	void add(const char* text) { engine::surface_append_text_measure(surface, text); }
	int32_t end() { return static_cast<int32_t>(engine::surface_end_text_measure(surface)); }
};

void set_fonts(Surface* surface, Popup* self) {
	engine::surface_set_font(surface, static_cast<DrawingFont*>(self->fonts[0]), static_cast<DrawingFont*>(self->fonts[1]), static_cast<DrawingFont*>(self->fonts[2]), static_cast<DrawingFont*>(self->fonts[3]));
}

// The text's styles and fonts on the frame's surface.
void set_styles(Popup* self) {
	Surface* surface = self->drawing_frame();
	const auto set_style = [&]<auto method>(uint32_t k) {
		method(surface, static_cast<uint32_t>(self->text_colors[static_cast<int32_t>(k)]), static_cast<uint32_t>(self->shadow_colors[static_cast<int32_t>(k)]), static_cast<uint32_t>(self->shadow_dx[static_cast<int32_t>(k)]), static_cast<uint32_t>(self->shadow_dy[static_cast<int32_t>(k)]));
	};
	set_style.operator()<engine::surface_set_style0>(0);
	set_style.operator()<engine::surface_set_style_braces>(1);
	set_style.operator()<engine::surface_set_style_brackets>(2);
	set_style.operator()<engine::surface_set_style1>(3);
	set_fonts(surface, self);
}

// The popup in its owner keeps the owner's available space.
void place_in_owner(Popup* self, int32_t height, int32_t spacing) {
	self->set_choice_height(height);
	self->set_choice_spacing(spacing);
	self->set_position(self->owner_x, self->owner_y);
	self->choices_part()->flags |= ListBoxBase::fixed_height | ListBoxBase::fixed_width;
}

void jgl_set_scale(uint32_t x, uint32_t y, uint32_t divisor) {
	if (JglObject*& jgl = the_jgl()) jgl->set_sprite_scale(x, y, divisor);
}

int32_t text_width(Surface* surface, const char* text) {
	return static_cast<int32_t>(engine::surface_text_width(surface, text));
}

} // namespace

} // namespace civ3::ui

// The layout (slot 0x184): the text's styles, the margins (half again on a
// screen 1024 or more wide, unless the popup is big), the picture's place,
// the width (the choices', the title's and a picker's, at the least), the
// choices' default and notices by their kind, the text's height, the
// buttons' size and the popup's. 0, or the choices' layout's error where
// the popup in its owner has the flag 2.
uint32_t civ3::Popup::prepare() {
	Popup* self = this;
	ui::set_styles(self);
	const uint32_t flags = self->flags;
	// The rows of buttons: those before the choices, Cancel's and OK's.
	self->unknown_1f88 = self->script_button_count;
	if (flags & Popup::cancel) self->unknown_1f88 = self->unknown_1f88 + 1;
	if (!(flags & (Popup::no_ok | Popup::hidden))) self->unknown_1f88 = self->unknown_1f88 + 1;

	// The margins.
	if (self->owner) {
		self->button_bottom = 0;
		self->button_gap = static_cast<int32_t>(self->text_flags[1]);
	} else if (!(flags & Popup::big) && the_jgl() && the_jgl()->screen_width() >= 0x400) {
		self->button_bottom = ((static_cast<int32_t>(self->text_flags[0])) * 3) / 2;
		self->button_gap = ((static_cast<int32_t>(self->text_flags[1])) * 3) / 2;
	} else {
		self->button_bottom = static_cast<int32_t>(self->text_flags[0]);
		self->button_gap = static_cast<int32_t>(self->text_flags[1]);
	}
	self->unknown_1fc0 = self->text_margins[2];
	self->unknown_1fc4 = self->text_margins[3];
	self->unknown_1fc8[0] = self->text_margins[0];
	self->unknown_1fc8[1] = self->text_margins[1];

	// The picture beside the text, scaled, and its gap from the text where
	// there is text.
	NameList* lines = &self->texts;
	if (Sprite* picture = self->unknown_13d8) {
		Sprite* p = picture;
		const int32_t gap = lines->count ? self->button_gap : 0;
		const int32_t num = self->unknown_1fdc[0], den = self->unknown_1fdc[1];
		if (!den) divide_error("popup_prepare");
		self->unknown_1fac[1] = (p->trimmed_width * num) / den + self->button_bottom + gap;
		self->unknown_1fac[2] = (p->trimmed_height * num) / den;
	} else {
		self->unknown_1fac[1] = 0;
		self->unknown_1fac[2] = 0;
	}
	const int32_t button_font_height = static_cast<DrawingFont*>(self->button_fonts[0])->baseline_height;

	if (self->owner) {
		const int32_t height = self->owner_width - (self->button_bottom + self->button_bottom) - self->text_margins[1] - self->text_margins[0];
		const int32_t buttons = self->unknown_1f88 ? self->button_height : 0;
		const int32_t spacing =
		    self->owner_height - self->unknown_1fc4 - self->unknown_1fc0 - buttons;
		ui::place_in_owner(self, height, spacing);
	}
	self->choices_storage.measure_choices();

	// The width: in its owner, the choices'; else the widest of the
	// choices, the picture, the title and a picker's choice, and the margins.
	ui::Choices* choices = &self->choices_storage;
	ListBoxBase* part = choices->virtual_part();
	Surface* own = self;
	const auto choice_width = [&] { return part->window_width ? part->window_width : part->width; };
	if (self->owner) {
		self->width = choice_width();
		self->height = part->window_height ? part->window_height : part->height;
	} else {
		const int32_t measured = choice_width();
		self->width = measured > self->unknown_1fac[1] ? choice_width() : self->unknown_1fac[1];
		DrawingFont* title_font(self->title_font);
		if (title_font) {
			DrawingFont* no_font(0);
			engine::surface_set_font(own, title_font, no_font, no_font, no_font);
			const int32_t width = self->width;
			self->width = width > ui::text_width(own, static_cast<const char*>(self->title)) ? width : ui::text_width(own, static_cast<const char*>(self->title));
			ui::set_fonts(self->drawing_frame(), self);
		}
		int32_t least = 0;
		Picker* picker(text_param_lists()[0].picker);
		if (picker && picker->selected_text()) {
			int32_t width = ui::text_width(own, picker->selected_text());
			width = width < 200 ? 200 : ui::text_width(own, picker->selected_text());
			least = width + self->unknown_1fac[1] + 50;
		}
		const int32_t w = self->width > least ? self->width : least;
		self->width = self->text_style == -1 ? w + self->button_bottom + self->button_bottom
		                                       : self->button_bottom + self->text_style + w;
	}
	self->unknown_1f9c[0] = part->window_height;

	// Each control gives its selected value to the running popup.
	const int32_t preset = self->preset;
	switch (choices->kind) {
	case uint32_t(-1):
		break;
	case ui::Choices::check_kind:
		choices->check_box()->on_choose = &ui::popup_answer_checked;
		break;
	case ui::Choices::list_kind:
		if (preset != -1) choices->list_box()->select(preset);
		else choices->list_box()->select_row(0, 1);
		choices->list_box()->on_chosen = &ui::popup_answer_chosen;
		break;
	case ui::Choices::text_kind:
		if (preset != -1) choices->text_fields()->set_limits(static_cast<uint32_t>(preset));
		break;
	case ui::Choices::grid_kind: {
		ChoiceGrid* grid = choices->grid();
		grid->select_picture = reinterpret_cast<uint32_t (*)(uint32_t)>(self->unknown_2038[0]);
		grid->press_handlers[5] = reinterpret_cast<uint32_t (*)(uint32_t)>(self->unknown_2038[1]);
		grid->draw_picture = reinterpret_cast<void (*)(Sprite*, Form*, uint32_t, int32_t, int32_t)>(self->unknown_2038[2]);
		grid->scale_num = self->unknown_1fdc[0];
		grid->scale_den = self->unknown_1fdc[1];
		break;
	}
	default:
		if (preset != -1) ui::list_part_select_id(part, preset);
		else part->selected = 0;
		choices->radio_list()->on_choice = &ui::popup_answer_choice;
		break;
	}

	// The text's height, its lines measured in runs between the lines that
	// wrap or are blank, in the width the margins and the picture leave.
	if (lines->count - 1 >= 0) {
		lines->index = 0;
		lines->cursor = lines->first;
	}
	const int32_t width = self->width - (self->button_bottom + self->button_bottom) - self->unknown_1460 - self->unknown_1fac[1];
	const auto item = [&] { return lines->current(); };
	const auto name = [&] { return lines->first ? reinterpret_cast<const char*>(item()->name) : static_cast<const char*>(nullptr); };
	ui::Measure measure{self->drawing_frame()};
	const auto grow = [&](int32_t h) { self->unknown_1fac[0] = self->unknown_1fac[0] + h; };
	self->unknown_1fac[0] = 0;
	const int32_t kind = lines->first ? static_cast<int32_t>(item()->unknown_8) : 0;
	if (kind == ui::line_blank || kind == ui::line_wrapped) {
		const int32_t h = kind == ui::line_blank
		                      ? static_cast<int32_t>(engine::surface_line_height(self->drawing_frame()))
		                      : static_cast<int32_t>(engine::surface_wrap(self->drawing_frame(), name(), width, nullptr, nullptr));
		grow(h);
		measure.begin(0, width);
	} else {
		measure.begin(name(), width);
	}
	for (int32_t i = 0; i < lines->count - 1; ++i) {
		if (lines->first) {
			lines->cursor = static_cast<NameNode*>(lines->cursor)->next;
			lines->index = lines->index + 1;
			if (lines->index == lines->count) lines->index = 0;
		}
		const char* const text = lines->cursor ? name() : static_cast<const char*>(nullptr);
		const int32_t k = lines->first ? static_cast<int32_t>(item()->unknown_8) : 0;
		if (!k) {
			measure.add(name());
			continue;
		}
		grow(measure.end());
		if (k == ui::line_wrapped || k == ui::line_blank) {
			const int32_t h =
			    k == ui::line_wrapped
			        ? static_cast<int32_t>(engine::surface_wrap(own, text, width, nullptr, nullptr))
			        : static_cast<int32_t>(engine::surface_line_height(self->drawing_frame()));
			grow(h);
			measure.begin(0, width);
		} else {
			measure.begin(name(), width);
		}
	}
	grow(measure.end());
	const int32_t text_height = self->unknown_1fac[0];

	// The buttons: a row's height, and their width in what the margins and
	// the gaps between them leave.
	const int32_t rows = self->unknown_1f88;
	if (rows) {
		self->button_height = (button_font_height * 7) / 4;
		const int32_t room = -(self->button_bottom + self->button_bottom) + self->width - (rows - 1) * self->button_gap;
		self->button_width = room / rows;
	} else {
		self->button_height = 0;
		self->button_width = 0;
	}
	if (self->owner && (self->flags & 2)) {
		self->set_choice_spacing(self->owner_height - (self->button_gap + self->button_gap) - text_height - self->button_height);
		if (const uint32_t error = self->choices_storage.measure_choices()) return error;
	}
	self->layout_buttons();
	if (self->flags & Popup::hidden) self->button_height = 0;

	// The popup's size: its owner's, or the text's (or the picture's,
	// whichever is higher), the choices' and the buttons' with the gaps and
	// the margins.
	const auto tallest = [&] {
		return self->unknown_1fac[0] > self->unknown_1fac[2] ? self->unknown_1fac[0] : self->unknown_1fac[2];
	};
	if (self->owner) {
		const int32_t height = self->owner_width - (self->button_bottom + self->button_bottom) - self->unknown_1fc8[1] - self->unknown_1fc8[0];
		const int32_t text = tallest();
		const int32_t buttons = self->unknown_1f88 ? self->button_height : 0;
		const int32_t spacing =
		    self->owner_height - self->unknown_1fc4 - buttons - text - self->unknown_1fc0;
		ui::place_in_owner(self, height, spacing);
	}
	if (self->owner) {
		self->width = self->owner_width;
		self->height = self->owner_height;
		if (choices->kind == uint32_t(-1)) {
			self->unknown_1f9c[0] = 0;
			part->window_height = 0;
		}
	} else {
		int32_t h = tallest() + self->button_bottom + self->button_bottom + self->unknown_1f9c[0] + self->button_height;
		self->height = h;
		if (self->unknown_1f9c[0]) self->height = self->button_gap + h;
		if (self->button_height) self->height = self->height + self->button_gap;
		self->height = self->height + self->unknown_1fc4 + self->unknown_1fc0;
		self->width = self->width + self->unknown_1fc8[1] + self->unknown_1fc8[0];
	}

	// Where the choices go (popup_show's), in the frame.
	const bool framed = self->frame != static_cast<Form*>(self);
	ui::popup_choices_left() = self->button_bottom + (framed ? self->x : 0) + self->unknown_1fc8[0] + self->unknown_1fac[1];
	ui::popup_choices_top() = self->unknown_1fac[0] + (framed ? self->y : 0) + self->unknown_1fc0 + self->button_bottom;
	self->finish_layout();
	return 0;
}

// The draw of the text (slot 0x58): in its own window, the window moved to
// its place and its background tiled (popup_13dc's surface, or the
// window's state where it has none or an owner); in a frame, at its place
// in the frame. Then its picture beside the text, scaled, and the text's
// lines in their styles, in the width the margins leave; where the
// choices go after them.
void civ3::Popup::draw_text() {
	Popup* self = this;
	ui::jgl_set_scale(1, 1, 1);
	Surface* own = self;
	engine::surface_reset_links(own);
	int32_t x = self->button_bottom + self->unknown_1fc8[0] + self->unknown_1460;
	int32_t y = self->button_bottom + self->unknown_1fc0;
	const int32_t top = y;
	if (self->frame == static_cast<Form*>(self)) {
		engine::window_move(self, static_cast<uint32_t>(self->x), static_cast<uint32_t>(self->y));
		if (!self->draw_background()) {
			// The tiled background; popup_13dc's other two words, which no
			// code sets, are always null.
			Surface* background = self->unknown_13dc[0];
			if (background && !self->owner) {
				JglSurface* drawing = drawing_surface(own);
				const int32_t h = drawing ? drawing->get_height() : 0;
				const int32_t w = drawing ? drawing->get_width() : 0;
				engine::surface_tile(own, static_cast<Surface*>(background), 0, 0, 0, 0, static_cast<uint32_t>(w), static_cast<uint32_t>(h));
			} else {
				engine::form_clear(self, static_cast<uint32_t>(self->unknown_1fdc[2]));
			}
		}
	} else {
		self->draw_background();
		x = x + self->x;
		y = y + self->y;
	}
	// The picture, scaled by unknown_1fdc's two words, at its origin; the
	// draw hook (unknown_2038's third word) is always null, as the
	// constructor and the reset leave it.
	if (Sprite* picture = self->unknown_13d8) {
		const int32_t num = self->unknown_1fdc[0], den = self->unknown_1fdc[1];
		ui::jgl_set_scale(static_cast<uint32_t>(num), static_cast<uint32_t>(num), static_cast<uint32_t>(den));
		ui::popup_drawing() = self;
		Sprite* p = picture;
		Surface* surface = self->frame ? self->drawing_frame() : nullptr;
		if (!den) divide_error("popup_draw_text");
		const int32_t py = y - (p->origin_y * num) / den;
		const int32_t px = x - (p->origin_x * num) / den;
		engine::sprite_draw(p, surface, static_cast<uint32_t>(px), static_cast<uint32_t>(py), nullptr);
		ui::popup_drawing() = nullptr;
		ui::jgl_set_scale(1, 1, 1);
	}
	x = x + self->unknown_1fac[1];
	const auto finish = [&](int32_t bottom) {
		ui::popup_choices_left() = x - self->unknown_1fac[1] - self->unknown_1460;
		const int32_t least = self->unknown_1fac[2] + top;
		ui::popup_choices_top() = bottom > least ? bottom : least;
	};
	if (!self->unknown_1fac[0]) return finish(y);
	ui::set_styles(self);
	const int32_t width = self->width - self->unknown_1fc8[1] - (self->button_bottom + self->button_bottom) - self->unknown_1fc8[0] - self->unknown_1fac[1] - self->unknown_1460;
	const int32_t bottom = static_cast<int32_t>(engine::surface_draw_paragraphs(self->drawing_frame(), &self->texts, static_cast<uint32_t>(x), y, static_cast<uint32_t>(width), 0));
	finish(bottom);
}

