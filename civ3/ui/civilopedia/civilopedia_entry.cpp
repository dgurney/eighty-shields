// The Civilopedia's entries (civ3/include/civ3/ui/civilopedia_entry.h).

#include "civ3/engine/state.h"
#include "civ3/engine/window.h"
#include "civ3/engine/text.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/files.h"
#include "civ3/globals.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/ui/civilopedia_entry.h"

#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/exe_names.h"
#include "civ3/ui/civilopedia_page.h"
#include "civ3/ui/state.h"
#include "civ3/text.h"

namespace civ3::ui {

namespace {

using namespace civilopedia_page;

Civilopedia* the_form() { return &the_civilopedia(); }

// A line of a text read, a node of the heap's.
struct Line {
	struct Line* next;
	char* text;
	CIV3_FIELDS(next, text)
};

} // namespace

} // namespace civ3::ui

char* civ3::CivilopediaEntry::get_name() {
	CivilopediaEntry* self = this;
	return self->name.ptr();
}

char* civ3::CivilopediaEntry::get_small_picture() {
	CivilopediaEntry* self = this;
	return self->small_picture.ptr();
}

namespace civ3::ui {

void civilopedia_entry_read_text(const char* path, const char* key, TextReader* reader, uint32_t* lines, int32_t* count, uint8_t skip_first) {
	const auto open = [&](const char* file) { return static_cast<uint32_t>(reader->open(file, key)); };
	const auto alloc = [&](uint32_t size) { return crt::operator_new(size); };
	const auto release = [&](const void* block) { crt::operator_delete(const_cast<void*>(block)); };
	char**& output = (*reinterpret_cast<char***>(lines));
	output = nullptr;
	uint32_t failed = open(path);
	if (failed && !crt::same_ignoring_case(const_cast<char*>(path), const_cast<char*>(::civ3::source_literals::str_civilopedia_file.ptr())))
		failed = open(::civ3::source_literals::str_civilopedia_file.ptr());
	if (failed) return;
	// The lines, a list.
	Line* head = nullptr, *tail = nullptr;
	uint32_t total = 0;
	int32_t n = 0;
	for (;;) {
		char* const line = reader->read_line();
		const uint32_t size = static_cast<uint32_t>(std::strlen(line));
		if (!size || static_cast<uint8_t>(line[0]) == '#') break;
		++n;
		total += size;
		Line* node(static_cast<Line*>(alloc(sizeof(Line))));
		if (head) tail->next = node;
		else head = node;
		node->next = nullptr;
		tail = node;
		node->text = static_cast<char*>(alloc(size + 1));
		cstr::copy(node->text, cstr::view(line));
	}
	Line* first = head;
	if (skip_first) {
		if (!n) return;
		first = head->next;
		--n;
	}
	if (!n) return;
	// Each paragraph's lines joined into its first.
	char* const joined = static_cast<char*>(alloc(total + static_cast<uint32_t>(n)));
	char* const out = joined;
	Line* at = first;
	for (int32_t i = 0; i < n; ++i) {
		Line* node = at;
		if (static_cast<uint8_t>(node->text[0]) == '^') {
			char* const text = node->text;
			std::memmove(text, text + 1, std::strlen(text + 1) + 1);
		}
		out[0] = 0;
		while (node->next && static_cast<uint8_t>(node->next->text[0]) != '^') {
			Line* next = node->next;
			if (!out[0]) cstr::copy(out, cstr::view(node->text));
			std::memmove(out + std::strlen(out), " ", 2);
			cstr::append(out, cstr::view(next->text));
			release(next->text);
			node->next = next->next;
			release(next);
			--n;
		}
		if (out[0]) {
			release(node->text);
			node->text = static_cast<char*>(alloc(static_cast<uint32_t>(std::strlen(out)) + 1));
			cstr::copy(node->text, cstr::view(out));
		}
		at = node->next;
	}
	release(joined);
	output = static_cast<char**>(alloc(static_cast<uint32_t>(n) * sizeof(char*)));
	(*count) = n;
	if (skip_first && head) {
		Line* skipped = head;
		head = head->next;
		release(skipped);
	}
	for (int32_t i = 0; i < n; ++i) {
		Line* node = head;
		output[i] = node->text;
		head = node->next;
		release(node);
	}
}

} // namespace civ3::ui

void civ3::CivilopediaEntry::sort_allowed() {
	CivilopediaEntry* self = this;
	if (!self->allowed) return;
	// The kinds in the order shown. Each kind's links are put before those
	// found earlier, and its first found is the one the next kind follows.
	enum { techs, governments, small_wonders, great_wonders, improvements, units, resources, worker_jobs, groups };
	CivilopediaAllowed* first[groups] = {}, *last[groups] = {};
	Civilopedia* form = ui::the_form();
	for (CivilopediaAllowed* at = self->allowed; at;) {
		CivilopediaAllowed* link = at;
		CivilopediaAllowed* next = link->next;
		int group = -1;
		switch (form->entry(link->entry)->kind) {
		case CivilopediaEntry::bonus_resource:
		case CivilopediaEntry::luxury_resource:
		case CivilopediaEntry::strategic_resource: group = resources; break;
		case CivilopediaEntry::government: group = governments; break;
		case CivilopediaEntry::improvement: group = improvements; break;
		case CivilopediaEntry::tech: group = techs; break;
		case CivilopediaEntry::worker_job: group = worker_jobs; break;
		case CivilopediaEntry::unit: group = units; break;
		case CivilopediaEntry::great_wonder: group = great_wonders; break;
		case CivilopediaEntry::small_wonder: group = small_wonders; break;
		}
		if (group >= 0) {
			if (!first[group]) last[group] = at;
			link->next = first[group];
			first[group] = at;
		}
		at = static_cast<CivilopediaAllowed*>(next);
	}
	CivilopediaAllowed* list = first[worker_jobs];
	for (int group = resources; group >= techs; --group)
		if (first[group]) {
			static_cast<CivilopediaAllowed*>(last[group])->next = list;
			list = first[group];
		}
	self->allowed = list;
}

void civ3::CivilopediaEntry::draw_link(int32_t x, int32_t y, int32_t style) {
	CivilopediaEntry* self = this;
	Civilopedia* form = ui::the_form();
	Surface* surface = form->surface();
	char* const temp = civ3::temp_str().ptr();
	char* name = self->name.ptr();
	const auto width = [&](const char* text) { return static_cast<int32_t>(surface->Surface::text_width(text)); };
	// The name in temp_str, cut a byte more each time and "..." after it,
	// until it is no wider than `room`.
	const auto length = [&] { return static_cast<int32_t>(std::strlen(name)); };
	const auto cut = [&](int32_t room) {
		char* const text = temp;
		char* end = text + static_cast<int32_t>(static_cast<uint32_t>(std::strlen(name)) - 1);
		do {
			cstr::copy(text, cstr::view(name));
			*end = 0;
			end -= 1;
			std::memmove(text + std::strlen(text), "...", 4);
		} while (width(temp) > room);
		name = temp;
	};
	self->draw_icon(x, y, form);
	DrawingFont* font = form->fonts[2];
	surface->Surface::set_font(font, nullptr, nullptr, nullptr);
	switch (style) {
	case 1:
	case 2: {
		const int32_t spare = 0x21 - surface->fonts[0]->baseline_height -
		                      font->baseline_height;
		surface->Surface::draw_text_at(font, name, static_cast<uint32_t>(x + 0x25), static_cast<uint32_t>(spare / 2 + y), length());
		break;
	}
	case 3:
		if (width(name) > 0x82) cut(0x82);
		surface->Surface::draw_text_right(name, static_cast<uint32_t>(x + 0x24), static_cast<uint32_t>(y + 0x26), length());
		break;
	case 4:
		if (width(name) >= 0x82) cut(0x82);
		surface->Surface::draw_text(name, static_cast<uint32_t>(x), static_cast<uint32_t>(y + 0x26), length());
		break;
	case 5:
		surface->Surface::draw_text_fit(name, x - 0x2e, y + 0x26, 0x5a);
		break;
	case 6:
		if (width(name) >= 0x5a) cut(0x5a);
		surface->Surface::draw_text_centered(name, static_cast<uint32_t>(x - 0x1a), static_cast<uint32_t>(y + 0x26), 0x5a, length());
		break;
	default:
		surface->Surface::draw_text(name, static_cast<uint32_t>(x - width(name) / 2 + 0x13), static_cast<uint32_t>(y + 0x26), length());
		break;
	}
}

namespace civ3::ui {

int8_t civilopedia_first_letter(char* name) {
	const char* const text = name;
	const auto upper = [&](uint32_t i) { return crt::to_upper(static_cast<uint8_t>(text[i])); };
	uint32_t at = 0;
	for (; at < 4 && upper(at) == static_cast<uint8_t>("THE "[at]); ++at) {}
	return static_cast<int8_t>(upper(at == 4 ? 4 : 0));
}

namespace {

// The frame of a page's builder: the text reader and the description's
// key, where the originals have them; the calls go below `depth`.
constexpr uint32_t page_depth = 0x27c;
// The title's green and the small pictures' red.
constexpr uint32_t green = 0x80004000, red = 0x80007c00;

} // namespace

} // namespace civ3::ui

namespace {

// The fields the Civilopedia's reading sets as it makes an entry inline: no
// texts nor links, of `kind`; then its name and key, each copied whole (on
// into the fields after it, as the original's strcpy does) and cut to its
// field.
void fill(civ3::CivilopediaEntry* e, int32_t kind, const char* name, const char* key) {
	e->allowed = nullptr;
	e->allowed_count = 0;
	e->lines = 0;
	e->more_lines = 0;
	e->kind = kind;
	e->more_count = -1;
	e->line_count = -1;
	for (auto [field, value] : {std::pair{&e->name, name}, std::pair{&e->key, key}}) {
		e->copy_text(*field, civ3::cstr::view(value));
		(*field)[0x3f] = 0;
	}
}

} // namespace

civ3::CivilopediaConcept::CivilopediaConcept(const char* name, const char* key) {
	fill(this, CivilopediaEntry::concept_kind, name, key);
	record = -1;
}
civ3::CivilopediaConcept::CivilopediaConcept(int32_t civilization, const char* name, const char* key) {
	record = civilization;
	fill(this, CivilopediaEntry::civilization, name, key);
}

civ3::CivilopediaInvalid::CivilopediaInvalid(const char* name, const char* key) { fill(this, CivilopediaEntry::invalid, name, key); }

civ3::CivilopediaRecordEntry::CivilopediaRecordEntry(int32_t kind, int32_t index, void* at, const char* name, const char* key) {
	fill(this, kind, name, key);
	record = index;
	record_at = at;
}

civ3::CivilopediaConcept::~CivilopediaConcept() { ui::civilopedia_page::free_entry(this); }

civ3::CivilopediaEntry* civ3::CivilopediaConcept::delete_entry(uint32_t flags) {
	return ui::civilopedia_page::delete_entry(this, flags);
}

void civ3::CivilopediaConcept::draw_page() {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	civ3::FixedString<0x104> key_at{};
	ui::civilopedia_page::Page p(ui::page_depth);
	p.head(self, ui::green);
	p.plain_blue_links();
	p.read_texts(self, key_at.ptr());
	if (ui::civilopedia_page::Page::describes(self)) p.paragraphs(self->more_lines, self->more_count);
	else p.paragraphs(self->lines, self->line_count);
}

void civ3::CivilopediaConcept::draw_picture(int32_t x, int32_t y) {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	const char* const path = self->large_picture.empty() ? ::civ3::source_literals::str_concepts_large.ptr() : self->large_picture.ptr();
	ui::civilopedia_page::draw_file(path, ui::civilopedia_page::form_surface(), x + 1, y + 1);
}

void civ3::CivilopediaConcept::draw_icon(int32_t x, int32_t y, Form* form) {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	ui::civilopedia_page::small_ground(form, x, y, ui::red);
	const char* const path = self->small_picture.empty() ? ::civ3::source_literals::str_concepts_small.ptr() : self->small_picture.ptr();
	ui::civilopedia_page::draw_file_sized(path, 0x20, ui::civilopedia_page::window_surface(form), x + 2, y + 2);
}

civ3::CivilopediaInvalid::~CivilopediaInvalid() { ui::civilopedia_page::free_entry(this); }

civ3::CivilopediaEntry* civ3::CivilopediaInvalid::delete_entry(uint32_t flags) {
	return ui::civilopedia_page::delete_entry(this, flags);
}

// What differs from the other classes' pages: no picture, its name two
// pixels higher, and both its texts, one under the other.
void civ3::CivilopediaInvalid::draw_page() {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	civ3::FixedString<0x104> key_at{};
	ui::civilopedia_page::Page p(ui::page_depth);
	p.bar(self);
	p.title(self, ui::green, 0x41);
	p.plain_blue_links();
	p.read_texts(self, key_at.ptr());
	int32_t y = p.paragraphs_from(0x36, 0x77, self->lines, self->line_count, false);
	if (self->line_count != 0) y += 0x14;
	p.paragraphs_from(0x36, y, self->more_lines, self->more_count, false);
}

void civ3::CivilopediaInvalid::draw_picture(int32_t x, int32_t y) {
	static_cast<civ3::Form*>(&the_civilopedia())->Form::fill_rect(static_cast<uint32_t>(x), static_cast<uint32_t>(y), 0x82, 0x82, ui::civilopedia_page::black);
}

void civ3::CivilopediaInvalid::draw_icon(int32_t x, int32_t y, Form* form) {
	ui::civilopedia_page::small_ground(form, x, y, ui::red);
}

