// The Civilopedia's entries (civ3/include/civ3/ui/civilopedia_entry.h).

#include "civ3/guest/bytes.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/files.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/ui/civilopedia_entry.h"

#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/drawing.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/ui/civilopedia_page.h"


namespace civ3::ui {

namespace {

using namespace civilopedia_page;

uint32_t length(const rc::Cpu& c, gaddr<const char> text) { return static_cast<uint32_t>(::civ3::Bytes(c, text).str().size()); }

Civilopedia the_form(rc::Cpu& c) { return the_civilopedia(c); }

// A line of a text read, a node of the heap's.
struct LineLayout {
	gaddr<struct Line> next;
	gaddr<char> text;
};
struct Line : View<Line, LineLayout> {
	using View::View;
	CIV3_FIELDS(next, text)
};

} // namespace

gaddr<char> civilopedia_entry_name(rc::Cpu&, CivilopediaEntry self) { return self.name().ptr(); }
gaddr<char> civilopedia_entry_small_picture(rc::Cpu&, CivilopediaEntry self) { return self.small_picture().ptr(); }

void civilopedia_entry_read_text(rc::Cpu& c, gaddr<const char> path, gaddr<const char> key, TextReader reader,
                                 gaddr<uint32_t> lines, gaddr<int32_t> count, uint8_t skip_first) {
	const auto open = [&](gaddr<const char> file) { return static_cast<uint32_t>(civ3::direct<civ3::engine::text_reader_open>(c,
		reader, file, key)); };
	const auto alloc = [&](uint32_t size) { return direct<crt::operator_new>(c, size); };
	const auto release = [&](gaddr<const void> block) { direct<crt::operator_delete>(c, block.as<void>()); };
	const proxy_t<gaddr<gaddr<char>>> output = deref(c, lines.as<gaddr<gaddr<char>>>());
	output.set(nullptr);
	uint32_t failed = open(path);
	if (failed && !crt::same_ignoring_case(c, path.as<char>(), ::civ3::source_literals::str_civilopedia_file.ptr().as<char>()))
		failed = open(::civ3::source_literals::str_civilopedia_file.ptr());
	if (failed) return;
	// The lines, a list.
	Line head = Line::none(c), tail = Line::none(c);
	uint32_t total = 0;
	int32_t n = 0;
	for (;;) {
		const gaddr<char> line = civ3::direct<civ3::engine::text_reader_read_line>(c, reader);
		const uint32_t size = length(c, line);
		if (!size || Bytes(c, line).at<uint8_t>(0).get() == '#') break;
		++n;
		total += size;
		const Line node(c, alloc(sizeof(LineLayout)).as<Line>());
		if (head) tail.next() = node;
		else head = node;
		node.next() = nullptr;
		tail = node;
		node.text() = alloc(size + 1).as<char>();
		Bytes(node.text()).strcpy(::civ3::Bytes(c, line));
	}
	Line first = head;
	if (skip_first) {
		if (!n) return;
		first = *head.next();
		--n;
	}
	if (!n) return;
	// Each paragraph's lines joined into its first.
	const gaddr<char> joined = alloc(total + u32(n)).as<char>();
	Line at = first;
	for (int32_t i = 0; i < n; ++i) {
		const Line node = at;
		if (Bytes(node.text()).at<uint8_t>(0).get() == '^') {
			const Bytes text(node.text());
			text.copy(text + 1, (text + 1).str().size() + 1);
		}
		Bytes(c, joined).at<uint8_t>(0) = 0;
		while (node.next() && Bytes(node.next()->text()).at<uint8_t>(0).get() != '^') {
			const Line next = *node.next();
			if (!Bytes(c, joined).at<uint8_t>(0).get()) ::civ3::Bytes(c, joined).strcpy(Bytes(node.text()));
			::civ3::Bytes(c, joined + static_cast<int32_t>(length(c, joined))).copy(" ", 2);
			::civ3::Bytes(c, joined + static_cast<int32_t>(length(c, joined))).strcpy(Bytes(next.text()));
			release(next.text().get());
			node.next() = next.next().get();
			release(next.ptr());
			--n;
		}
		if (Bytes(c, joined).at<uint8_t>(0).get()) {
			release(node.text().get());
			node.text() = alloc(length(c, joined) + 1).as<char>();
			Bytes(node.text()).strcpy(::civ3::Bytes(c, joined));
		}
		at = *node.next();
	}
	release(joined);
	output.set(alloc(u32(n) * sizeof(gaddr<char>)).as<gaddr<char>>());
	deref(c, count) = n;
	if (skip_first && head) {
		const Line skipped = head;
		head = *head.next();
		release(skipped.ptr());
	}
	for (int32_t i = 0; i < n; ++i) {
		const Line node = head;
		output[u32(i)] = node.text().get();
		head = *node.next();
		release(node.ptr());
	}
}

void civilopedia_entry_sort_allowed(rc::Cpu& c, CivilopediaEntry self) {
	if (!self.allowed().get()) return;
	// The kinds in the order shown. Each kind's links are put before those
	// found earlier, and its first found is the one the next kind follows.
	enum { techs, governments, small_wonders, great_wonders, improvements, units, resources, worker_jobs, groups };
	gaddr<CivilopediaAllowed> first[groups] = {}, last[groups] = {};
	const Civilopedia form = the_form(c);
	for (CivilopediaAllowed at = *self.allowed(); at;) {
		const CivilopediaAllowed link = at;
		const gaddr<CivilopediaAllowed> next = link.next().get();
		int group = -1;
		switch (form.entry(link.entry()).kind().get()) {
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
			if (!first[group]) last[group] = at.ptr();
			link.next().set(first[group]);
			first[group] = at.ptr();
		}
		at = CivilopediaAllowed(c, next);
	}
	gaddr<CivilopediaAllowed> list = first[worker_jobs];
	for (int group = resources; group >= techs; --group)
		if (first[group]) {
			CivilopediaAllowed(c, last[group]).next().set(list);
			list = first[group];
		}
	self.allowed().set(list);
}

void civilopedia_entry_draw_link(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, int32_t style) {
	const Civilopedia form = the_form(c);
	const Surface surface = form.surface();
	const gaddr<char> temp = civ3::temp_str(c).ptr();
	gaddr<char> name = self.name().ptr();
	const auto width = [&](gaddr<const char> text) { return static_cast<int32_t>(civ3::direct<civ3::engine::surface_text_width>(c,
		surface, text)); };
	// The name in temp_str, cut a byte more each time and "..." after it,
	// until it is no wider than `room`.
	const auto cut = [&](int32_t room) {
		gaddr<char> end = temp + static_cast<int32_t>(length(c, name) - 1);
		do {
			::civ3::Bytes(c, temp).strcpy(::civ3::Bytes(c, name));
			Bytes(c, end).at<uint8_t>(0) = 0;
			end -= 1;
			::civ3::Bytes(c, temp + static_cast<int32_t>(length(c, temp))).copy("...", 4);
		} while (width(temp) > room);
		name = temp;
	};
	self.draw_icon(c, x, y, form.form());
	const DrawingFont font = *form.fonts()[2];
	civ3::direct<civ3::engine::surface_set_font>(c, surface, font,
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	switch (style) {
	case 1:
	case 2: {
		const int32_t spare = 0x21 - surface.fonts()[0]->baseline_height() -
		                      font.baseline_height();
		civ3::direct<civ3::engine::surface_draw_text_at>(c, surface, font,
			name, u32(x + 0x25), u32(spare / 2 + y), static_cast<int32_t>(length(c, name)));
		break;
	}
	case 3:
		if (width(name) > 0x82) cut(0x82);
		civ3::direct<civ3::engine::surface_draw_text_right>(c, surface, name, u32(x + 0x24),
			u32(y + 0x26), static_cast<int32_t>(length(c, name)));
		break;
	case 4:
		if (width(name) >= 0x82) cut(0x82);
		civ3::direct<civ3::engine::surface_draw_text>(c, surface, name, u32(x), u32(y + 0x26),
			static_cast<int32_t>(length(c, name)));
		break;
	case 5:
		civ3::direct<civ3::engine::surface_draw_text_fit>(c, surface, name, x - 0x2e, y + 0x26,
			0x5a);
		break;
	case 6:
		if (width(name) >= 0x5a) cut(0x5a);
		civ3::direct<civ3::engine::surface_draw_text_centered>(c, surface, name, u32(x - 0x1a),
			u32(y + 0x26), 0x5a, static_cast<int32_t>(length(c, name)));
		break;
	default:
		civ3::direct<civ3::engine::surface_draw_text>(c, surface, name,
			u32(x - width(name) / 2 + 0x13), u32(y + 0x26), static_cast<int32_t>(length(c, name)));
		break;
	}
}

int8_t civilopedia_first_letter(const rc::Cpu& c, gaddr<char> name) {
	const Bytes text(c, name);
	const auto upper = [&](uint32_t i) { return crt::to_upper(text.at<uint8_t>(i).get()); };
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

CivilopediaEntry civilopedia_concept_delete(rc::Cpu& c, CivilopediaEntry self, uint32_t flags) {
	return delete_entry<civilopedia_concept_destruct>(c, self, flags);
}

void civilopedia_concept_destruct(rc::Cpu& c, CivilopediaEntry self) {
	destruct(c, self, CIV3_VTABLE(civilopedia_concept_vtable));
}

void civilopedia_concept_page(rc::Cpu& c, CivilopediaEntry self) {
	civ3::storage_t<TextReader> reader_storage{};
	uint8_t key_at_storage[0x104]{};
	const Page p(c, page_depth);
	p.head(self, green);
	p.plain_blue_links();
	p.read_texts(self, civ3::local_view<TextReader>(reader_storage), civ3::local_view<uint8_t[0x104]>(key_at_storage).ptr().as<char>());
	if (Page::describes(self)) p.paragraphs(self.more_lines(), self.more_count());
	else p.paragraphs(self.lines(), self.line_count());
}

void civilopedia_concept_picture(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y) {
	const gaddr<const char> path = self.large_picture().get().empty() ? ::civ3::source_literals::str_concepts_large.ptr() : self.large_picture().ptr();
	draw_file(c, path, form_surface(c), x + 1, y + 1);
}

void civilopedia_concept_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, Form form) {
	small_ground(c, form, x, y, red);
	const gaddr<const char> path = self.small_picture().get().empty() ? ::civ3::source_literals::str_concepts_small.ptr() : self.small_picture().ptr();
	draw_file_sized(c, path, 0x20, window_surface(form), x + 2, y + 2);
}

CivilopediaEntry civilopedia_invalid_delete(rc::Cpu& c, CivilopediaEntry self, uint32_t flags) {
	return delete_entry<civilopedia_invalid_destruct>(c, self, flags);
}

void civilopedia_invalid_destruct(rc::Cpu& c, CivilopediaEntry self) {
	destruct(c, self, CIV3_VTABLE(civilopedia_invalid_vtable));
}

// What differs from the other classes' pages: no picture, its name two
// pixels higher, and both its texts, one under the other.
void civilopedia_invalid_page(rc::Cpu& c, CivilopediaEntry self) {
	civ3::storage_t<TextReader> reader_storage{};
	uint8_t key_at_storage[0x104]{};
	const Page p(c, page_depth);
	p.bar(self);
	p.title(self, green, 0x41);
	p.plain_blue_links();
	p.read_texts(self, civ3::local_view<TextReader>(reader_storage), civ3::local_view<uint8_t[0x104]>(key_at_storage).ptr().as<char>());
	int32_t y = p.paragraphs_from(0x36, 0x77, self.lines(), self.line_count(), false);
	if (self.line_count() != 0) y += 0x14;
	p.paragraphs_from(0x36, y, self.more_lines(), self.more_count(), false);
}

void civilopedia_invalid_picture(rc::Cpu& c, CivilopediaEntry, int32_t x, int32_t y) {
	civ3::direct<civ3::engine::window_fill_rect>(c, civ3::the_civilopedia(c).as<civ3::Form>(), u32(x), u32(y),
		0x82, 0x82, black);
}

void civilopedia_invalid_icon(rc::Cpu& c, CivilopediaEntry, int32_t x, int32_t y, Form form) {
	small_ground(c, form, x, y, red);
}

} // namespace civ3::ui

CIV3_ADAPTER(civilopedia_entry_name, civ3::ui::civilopedia_entry_name);
CIV3_ADAPTER(civilopedia_entry_small_picture, civ3::ui::civilopedia_entry_small_picture);
CIV3_ADAPTER(civilopedia_entry_read_text, civ3::ui::civilopedia_entry_read_text);
CIV3_ADAPTER(civilopedia_entry_sort_allowed, civ3::ui::civilopedia_entry_sort_allowed);
CIV3_ADAPTER(civilopedia_entry_draw_link, civ3::ui::civilopedia_entry_draw_link);
CIV3_ADAPTER(civilopedia_concept_delete, civ3::ui::civilopedia_concept_delete);
CIV3_ADAPTER(civilopedia_concept_destruct, civ3::ui::civilopedia_concept_destruct);
CIV3_ADAPTER(civilopedia_concept_page, civ3::ui::civilopedia_concept_page);
CIV3_ADAPTER(civilopedia_concept_picture, civ3::ui::civilopedia_concept_picture);
CIV3_ADAPTER(civilopedia_concept_icon, civ3::ui::civilopedia_concept_icon);
CIV3_ADAPTER(civilopedia_invalid_delete, civ3::ui::civilopedia_invalid_delete);
CIV3_ADAPTER(civilopedia_invalid_destruct, civ3::ui::civilopedia_invalid_destruct);
CIV3_ADAPTER(civilopedia_invalid_page, civ3::ui::civilopedia_invalid_page);
CIV3_ADAPTER(civilopedia_invalid_picture, civ3::ui::civilopedia_invalid_picture);
CIV3_ADAPTER(civilopedia_invalid_icon, civ3::ui::civilopedia_invalid_icon);
