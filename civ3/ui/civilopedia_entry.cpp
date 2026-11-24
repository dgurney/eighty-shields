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

uint32_t length(const rc::Cpu& c, uint32_t text) { return static_cast<uint32_t>(::civ3::Bytes(c, text).str().size()); }

Civilopedia the_form(rc::Cpu& c) { return the_civilopedia(c); }

// A line of a text read, a node of the heap's.
struct LineLayout {
	uint32_t unknown_0;
	uint32_t next;
	uint32_t unknown_8;
	uint32_t text;
};
struct Line : View<Line, LineLayout> {
	using View::View;
	CIV3_FIELDS(unknown_0, next, unknown_8, text)
};

} // namespace

gaddr<char> civilopedia_entry_name(rc::Cpu&, CivilopediaEntry self) { return self.name().addr; }
gaddr<char> civilopedia_entry_small_picture(rc::Cpu&, CivilopediaEntry self) { return self.small_picture().addr; }

void civilopedia_entry_read_text(rc::Cpu& c, gaddr<const char> path, gaddr<const char> key, TextReader reader,
                                 gaddr<uint32_t> lines, gaddr<int32_t> count, uint8_t skip_first) {
	const auto open = [&](uint32_t file) { return static_cast<uint32_t>(civ3::direct<civ3::engine::text_reader_open>(c,
		civ3::TextReader(c, reader.addr), file, key.addr)); };
	const auto alloc = [&](uint32_t size) { return direct<crt::operator_new>(c, size).addr; };
	const auto release = [&](uint32_t block) { direct<crt::operator_delete>(c, gaddr<void>(block)); };
	const Ptr<Field<uint32_t>> output = deref(c, lines.as<gaddr<uint32_t>>());
	output.set(0);
	uint32_t failed = open(path.addr);
	if (failed && !crt::same_ignoring_case(c, path.addr, ::civ3::source_literals::str_civilopedia_file.ptr().addr))
		failed = open(::civ3::source_literals::str_civilopedia_file.ptr().addr);
	if (failed) return;
	// The lines, a list.
	uint32_t head = 0, tail = 0, total = 0;
	int32_t n = 0;
	for (;;) {
		const uint32_t line = civ3::direct<civ3::engine::text_reader_read_line>(c, civ3::TextReader(c, reader.addr));
		const uint32_t size = length(c, line);
		if (!size || Bytes(c, line).at<uint8_t>(0).get() == '#') break;
		++n;
		total += size;
		const Line node(c, alloc(0x10));
		if (head) Line(c, tail).next() = node.addr;
		else head = node.addr;
		node.next() = 0;
		tail = node.addr;
		node.text() = alloc(size + 1);
		::civ3::Bytes(c, node.text()).strcpy(::civ3::Bytes(c, line));
	}
	uint32_t first = head;
	if (skip_first) {
		if (!n) return;
		first = Line(c, head).next();
		--n;
	}
	if (!n) return;
	// Each paragraph's lines joined into its first.
	const uint32_t joined = alloc(total + u32(n));
	uint32_t at = first;
	for (int32_t i = 0; i < n; ++i) {
		const Line node(c, at);
		if (Bytes(c, node.text().get()).at<uint8_t>(0).get() == '^') {
			const uint32_t text = node.text();
			::civ3::Bytes(c, text).copy(::civ3::Bytes(c, text + 1), ::civ3::Bytes(c, text + 1).str().size() + 1);
		}
		Bytes(c, joined).at<uint8_t>(0) = 0;
		while (node.next() && Bytes(c, Line(c, node.next()).text().get()).at<uint8_t>(0).get() != '^') {
			const Line next(c, node.next());
			if (!Bytes(c, joined).at<uint8_t>(0).get()) ::civ3::Bytes(c, joined).strcpy(::civ3::Bytes(c, node.text()));
			::civ3::Bytes(c, joined + length(c, joined)).copy(" ", 2);
			::civ3::Bytes(c, joined + length(c, joined)).strcpy(::civ3::Bytes(c, next.text()));
			release(next.text());
			node.next() = next.next().get();
			release(next.addr);
			--n;
		}
		if (Bytes(c, joined).at<uint8_t>(0).get()) {
			release(node.text());
			node.text() = alloc(length(c, joined) + 1);
			::civ3::Bytes(c, node.text()).strcpy(::civ3::Bytes(c, joined));
		}
		at = node.next();
	}
	release(joined);
	output.set(alloc(u32(n) * 4));
	deref(c, count) = n;
	if (skip_first && head) {
		const uint32_t skipped = head;
		head = Line(c, head).next();
		release(skipped);
	}
	for (int32_t i = 0; i < n; ++i) {
		const Line node(c, head);
		output[u32(i)] = node.text().get();
		head = node.next();
		release(node.addr);
	}
}

void civilopedia_entry_sort_allowed(rc::Cpu& c, CivilopediaEntry self) {
	if (!self.allowed().get()) return;
	// The kinds in the order shown. Each kind's links are put before those
	// found earlier, and its first found is the one the next kind follows.
	enum { techs, governments, small_wonders, great_wonders, improvements, units, resources, worker_jobs, groups };
	uint32_t first[groups] = {}, last[groups] = {};
	const Civilopedia form = the_form(c);
	for (uint32_t at = self.allowed().get(); at;) {
		const CivilopediaAllowed link(c, at);
		const uint32_t next = link.next().get();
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
			if (!first[group]) last[group] = at;
			link.next().set(first[group]);
			first[group] = at;
		}
		at = next;
	}
	uint32_t list = first[worker_jobs];
	for (int group = resources; group >= techs; --group)
		if (first[group]) {
			CivilopediaAllowed(c, last[group]).next().set(list);
			list = first[group];
		}
	self.allowed().set(list);
}

void civilopedia_entry_draw_link(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, int32_t style) {
	const Civilopedia form = the_form(c);
	const uint32_t surface = form.surface(), temp = civ3::temp_str(c).addr;
	uint32_t name = self.name().addr;
	const auto width = [&](uint32_t text) { return static_cast<int32_t>(civ3::direct<civ3::engine::surface_text_width>(c,
		civ3::Surface(c, surface), text)); };
	// The name in temp_str, cut a byte more each time and "..." after it,
	// until it is no wider than `room`.
	const auto cut = [&](int32_t room) {
		uint32_t end = temp + length(c, name) - 1;
		do {
			::civ3::Bytes(c, temp).strcpy(::civ3::Bytes(c, name));
			Bytes(c, end--).at<uint8_t>(0) = 0;
			::civ3::Bytes(c, temp + length(c, temp)).copy("...", 4);
		} while (width(temp) > room);
		name = temp;
	};
	self.draw_icon(c, x, y, form.addr);
	const uint32_t font = form.fonts()[2];
	civ3::direct<civ3::engine::surface_set_font>(c, civ3::Surface(c, surface), civ3::DrawingFont(c, font),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	switch (style) {
	case 1:
	case 2: {
		const int32_t spare = 0x21 - DrawingFont(c, Surface(c, surface).fonts()[0]).baseline_height() -
		                      DrawingFont(c, font).baseline_height();
		civ3::direct<civ3::engine::surface_draw_text_at>(c, civ3::Surface(c, surface), civ3::DrawingFont(c, font),
			name, u32(x + 0x25), u32(spare / 2 + y), static_cast<int32_t>(length(c, name)));
		break;
	}
	case 3:
		if (width(name) > 0x82) cut(0x82);
		civ3::direct<civ3::engine::surface_draw_text_right>(c, civ3::Surface(c, surface), name, u32(x + 0x24),
			u32(y + 0x26), static_cast<int32_t>(length(c, name)));
		break;
	case 4:
		if (width(name) >= 0x82) cut(0x82);
		civ3::direct<civ3::engine::surface_draw_text>(c, civ3::Surface(c, surface), name, u32(x), u32(y + 0x26),
			static_cast<int32_t>(length(c, name)));
		break;
	case 5:
		civ3::direct<civ3::engine::surface_draw_text_fit>(c, civ3::Surface(c, surface), name, x - 0x2e, y + 0x26,
			0x5a);
		break;
	case 6:
		if (width(name) >= 0x5a) cut(0x5a);
		civ3::direct<civ3::engine::surface_draw_text_centered>(c, civ3::Surface(c, surface), name, u32(x - 0x1a),
			u32(y + 0x26), 0x5a, static_cast<int32_t>(length(c, name)));
		break;
	default:
		civ3::direct<civ3::engine::surface_draw_text>(c, civ3::Surface(c, surface), name,
			u32(x - width(name) / 2 + 0x13), u32(y + 0x26), static_cast<int32_t>(length(c, name)));
		break;
	}
}

int8_t civilopedia_first_letter(const rc::Cpu& c, uint32_t name) {
	const Bytes text(c, name);
	const auto upper = [&](uint32_t i) { return crt::to_upper(text.at<uint8_t>(i).get()); };
	uint32_t at = 0;
	for (; at < 4 && upper(at) == static_cast<uint8_t>("THE "[at]); ++at) {}
	return static_cast<int8_t>(upper(at == 4 ? 4 : 0));
}

namespace {

// The frame of a page's builder: the text reader and the description's
// key, where the originals have them; the calls go below `depth`.
constexpr uint32_t page_depth = 0x27c, key_at = 0x268;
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
	const Page p(c, page_depth);
	p.head(self, green);
	p.plain_blue_links();
	p.read_texts(self, Frame(c).local<uint8_t>(reader_at).ptr().addr, Frame(c).local<uint8_t>(key_at).ptr().addr);
	if (Page::describes(self)) p.paragraphs(self.more_lines(), self.more_count());
	else p.paragraphs(self.lines(), self.line_count());
}

void civilopedia_concept_picture(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y) {
	const uint32_t path = self.large_picture().get().empty() ? ::civ3::source_literals::str_concepts_large.ptr().addr : self.large_picture().addr;
	draw_file(c, path, form_surface(c), x + 1, y + 1);
}

void civilopedia_concept_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, uint32_t form) {
	small_ground(c, form, x, y, red);
	const uint32_t path = self.small_picture().get().empty() ? ::civ3::source_literals::str_concepts_small.ptr().addr : self.small_picture().addr;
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
	const Page p(c, page_depth);
	p.bar(self);
	p.title(self, green, 0x41);
	p.plain_blue_links();
	p.read_texts(self, Frame(c).local<uint8_t>(reader_at).ptr().addr, Frame(c).local<uint8_t>(key_at).ptr().addr);
	int32_t y = p.paragraphs_from(0x36, 0x77, self.lines(), self.line_count(), false);
	if (self.line_count() != 0) y += 0x14;
	p.paragraphs_from(0x36, y, self.more_lines(), self.more_count(), false);
}

void civilopedia_invalid_picture(rc::Cpu& c, CivilopediaEntry, int32_t x, int32_t y) {
	civ3::direct<civ3::engine::window_fill_rect>(c, civ3::Form(c, civ3::the_civilopedia(c).addr), u32(x), u32(y),
		0x82, 0x82, black);
}

void civilopedia_invalid_icon(rc::Cpu& c, CivilopediaEntry, int32_t x, int32_t y, uint32_t form) {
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
