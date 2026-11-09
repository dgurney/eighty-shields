// The Civilopedia's entries of the worker jobs (civ3/include/civ3/ui/civilopedia_records.h).

#include "civ3/ui/civilopedia_records.h"

#include "civ3/game/biq/worker_job.h"
#include "civ3/game/labels.h"
#include "civ3/ui/civilopedia_page.h"

CIV3_HAND_WRITTEN(biq_worker_job_construct);

namespace civ3::ui {

using namespace civilopedia_page;

namespace {

// The place of a resource's entry, or -1.
int32_t resource_place(rc::Cpu& c, uint32_t depth, int32_t r) {
	return Civilopedia(c, globals::civilopedia).link(resource_kind(c, depth, resource(c, r)), r);
}

} // namespace

CivilopediaMadeEntry civilopedia_worker_job_construct(rc::Cpu& c, CivilopediaMadeEntry self, int32_t index,
                                                      uint8_t made) {
	const CivilopediaEntry e = self.entry();
	e.vtable() = globals::civilopedia_worker_job_vtable;
	e.allowed().set(0);
	e.allowed_count() = 0;
	self.made() = made;
	e.kind() = CivilopediaEntry::worker_job;
	if (!made) {
		const biq::WorkerJob job = Ptr<biq::WorkerJob>(c.mem, globals::scenario_worker_jobs)[u32(index)];
		self.record_at() = job.addr;
		copy_str(c, e.name().addr, job.name().addr);
		e.name().bytes()[0x3f] = 0;
		copy_str(c, e.key().addr, job.civilopedia_entry().addr);
	} else {
		const uint32_t record = direct<crt::operator_new>(c, 0x74u).addr;
		self.record_at() = record ? call_method(c, civ3_biq_worker_job_construct, record) : 0;
		const uint32_t name = call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer,
		                                  {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + labels::build_colony)});
		copy_str(c, e.name().addr, name);
		e.name().bytes()[0x3f] = 0;
		std::memcpy(ptr(c, e.key().addr), "TFRM_Build_Colony", 18);
	}
	e.record() = index;
	e.more_count() = -1;
	e.line_count() = -1;
	e.key().bytes()[0x3f] = 0;
	e.lines() = 0;
	e.more_lines() = 0;
	return self;
}

CivilopediaMadeEntry civilopedia_worker_job_delete(rc::Cpu& c, CivilopediaMadeEntry self, uint32_t flags) {
	direct<civilopedia_worker_job_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

void civilopedia_worker_job_destruct(rc::Cpu& c, CivilopediaMadeEntry self) {
	const CivilopediaEntry e = self.entry();
	e.vtable() = globals::civilopedia_worker_job_vtable;
	free_texts(c, e);
	free_allowed(c, e);
	// Its own record freed, and then once more, by when it is none.
	if (self.made()) {
		direct<crt::operator_delete>(c, gaddr<void>(self.record_at()));
		self.record_at() = 0;
		if (self.made()) {
			direct<crt::operator_delete>(c, gaddr<void>(0u));
			self.record_at() = 0;
		}
	}
	e.vtable() = globals::civilopedia_entry_vtable;
}

void civilopedia_worker_job_page(rc::Cpu& c, CivilopediaMadeEntry self) {
	// The texts' reader and the second one's key, where the original's frame
	// has them; the calls go below them.
	constexpr uint32_t depth = 0x268;
	const uint32_t reader = c.esp - reader_at, key = c.esp - depth;
	const Page page(c, depth);
	const CivilopediaEntry e = self.entry();
	if (!self.made()) self.record_at() = Ptr<biq::WorkerJob>(c.mem, globals::scenario_worker_jobs)[u32(e.record())].addr;
	page.head(e, 0x80000400, 0x80000200);
	page.blue_links();
	page.read_texts(e, reader, key);
	if (Page::describes(e)) {
		page.paragraphs(e.more_lines(), e.more_count());
		return;
	}
	const biq::WorkerJob job(c, self.record_at());
	bool requires_nothing = true;

	// The tech it requires.
	page.text_in(page.font(heading_font), page.label(labels::requires_heading), 0x33, 0x1ce);
	int32_t y = page.baseline(heading_font) + 0x1df;
	page.text(page.label(labels::advances), 0x33, y);
	if (job.required_tech() != -1) {
		const int32_t place = page.pedia.link(CivilopediaEntry::tech, job.required_tech());
		if (place != -1) {
			requires_nothing = false;
			page.link_at(place, 0xf2, y);
		}
	}

	// The resources, up to its first of none.
	y += 0x5c;
	page.plain_blue_links();
	page.text(page.label(labels::resources), 0x33, y);
	for (uint32_t k = 0; k < 2; ++k) {
		const int32_t r = job.required_resources()[k];
		if (r == -1) break;
		if (resource_place(c, depth, r) == -1) continue;
		requires_nothing = false;
		page.link_at(resource_place(c, depth, r), k ? 0x136 : 0xae, y);
	}

	page.plain_blue_links();
	page.format_number(labels::base_turns, job.turns());
	page.fitted(temp, 0x36, 0x19e, 0x1a3);
	page.paragraphs(e.lines(), e.line_count());
	if (requires_nothing) page.cover(4);
}

void civilopedia_worker_job_link(rc::Cpu& c, CivilopediaMadeEntry self) {
	const auto job = [&] { return biq::WorkerJob(c, self.record_at()); };
	allow_by(c, self.entry(), CivilopediaEntry::tech, job().required_tech());
	for (uint32_t k = 0; k < 2; ++k) {
		const int32_t r = job().required_resources()[k];
		if (r == -1) return;
		if (resource_place(c, 0, r) == -1) continue;
		allow(c, self.entry(), resource_place(c, 0, r));
	}
}

void civilopedia_worker_job_picture(rc::Cpu& c, CivilopediaMadeEntry self, int32_t x, int32_t y) {
	// The picture's surface and the sprite cut of it, where the original's
	// frame has them; the calls go below them.
	constexpr uint32_t depth = icon_depth;
	const CivilopediaEntry e = self.entry();
	const uint32_t picture = c.esp - icon_surface_at, cut = c.esp - icon_sprite_at;
	method_at(c, depth, civ3_surface_construct, picture);
	method_at(c, depth, civ3_sprite_construct, cut);
	method_at(c, depth, civ3_surface_init, picture, {0x80, 0x80, 0, 1, 0, 0});
	cut_whole(c, depth, picture, cut, e.large_picture().bytes()[0] ? e.large_picture().addr : globals::str_concepts_large);
	method_at(c, depth, civ3_sprite_draw, cut, {form_surface(c), u32(x + 1), u32(y + 1), 0});
	method_at(c, depth, civ3_sprite_release, cut);
	method_at(c, depth, civ3_surface_release, picture);
	end_sprite(c, depth, cut);
	method_at(c, depth, civ3_surface_destruct, picture);
}

void civilopedia_worker_job_icon(rc::Cpu& c, CivilopediaMadeEntry self, int32_t x, int32_t y, uint32_t form) {
	constexpr uint32_t depth = icon_depth;
	const CivilopediaEntry e = self.entry();
	const uint32_t picture = c.esp - icon_surface_at, cut = c.esp - icon_sprite_at;
	method_at(c, depth, civ3_surface_construct, picture);
	method_at(c, depth, civ3_sprite_construct, cut);
	method_at(c, depth, civ3_surface_init, picture, {0x80, 0x80, 0, 1, 0, 0});
	const bool rgb565 = virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), jgl_object::is_rgb565) == 1;
	method_at(c, depth, civ3_window_fill_rect, form, {u32(x), u32(y), 0x24, 0x24, rgb565 ? 0x800007e0 : 0x800003e0});
	cut_whole(c, depth, picture, cut, e.small_picture().bytes()[0] ? e.small_picture().addr : globals::str_concepts_small);
	method_at(c, depth, civ3_sprite_draw, cut, {window_surface(form), u32(x + 2), u32(y + 2), 0});
	method_at(c, depth, civ3_surface_release, picture);
	method_at(c, depth, civ3_sprite_release, cut);
	end_sprite(c, depth, cut);
	method_at(c, depth, civ3_surface_destruct, picture);
}

} // namespace civ3::ui

CIV3_ADAPTER(civilopedia_worker_job_construct, civ3::ui::civilopedia_worker_job_construct);
CIV3_ADAPTER(civilopedia_worker_job_delete, civ3::ui::civilopedia_worker_job_delete);
CIV3_ADAPTER(civilopedia_worker_job_destruct, civ3::ui::civilopedia_worker_job_destruct);
CIV3_ADAPTER(civilopedia_worker_job_page, civ3::ui::civilopedia_worker_job_page);
CIV3_ADAPTER(civilopedia_worker_job_link, civ3::ui::civilopedia_worker_job_link);
CIV3_ADAPTER(civilopedia_worker_job_picture, civ3::ui::civilopedia_worker_job_picture);
CIV3_ADAPTER(civilopedia_worker_job_icon, civ3::ui::civilopedia_worker_job_icon);
