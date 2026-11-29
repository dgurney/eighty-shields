// The Civilopedia's entries of the worker jobs (civ3/include/civ3/ui/civilopedia_records.h).

#include "civ3/guest/bytes.h"
#include "civ3/engine/state.h"
#include "civ3/engine/window.h"
#include "civ3/engine/text.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/files.h"
#include "civ3/guest/frame.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/source_literals.h"
#include "civ3/ui/civilopedia_records.h"

#include "civ3/game/biq/worker_job.h"
#include "civ3/game/labels.h"
#include "civ3/ui/civilopedia_page.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

using namespace civilopedia_page;

namespace {

// The place of a resource's entry, or -1.
int32_t resource_place(int32_t r) {
	return the_civilopedia().link(resource_kind(resource(r)), r);
}

} // namespace

CivilopediaMadeEntry civilopedia_worker_job_construct(CivilopediaMadeEntry self, int32_t index, uint8_t made) {
	const CivilopediaEntry e = self.entry();
	e.vtable() = CIV3_VTABLE(civilopedia_worker_job_vtable);
	e.allowed().set(0);
	e.allowed_count() = 0;
	self.made() = made;
	e.kind() = CivilopediaEntry::worker_job;
	if (!made) {
		const biq::WorkerJob job = civ3::the_scenario().worker_jobs()[index];
		self.record_at() = job.ptr();
		civ3::bytes_of(e.name()).strcpy(civ3::bytes_of(job.name()));
		e.name().bytes()[0x3f] = 0;
		civ3::bytes_of(e.key()).strcpy(civ3::bytes_of(job.civilopedia_entry()));
	} else {
		const biq::WorkerJob record(crt::operator_new(sizeof(civ3::storage_t<biq::WorkerJob>)).as<biq::WorkerJob>());
		self.record_at() = record ? civ3::biq::worker_job::construct(record).ptr() : nullptr;
		const gaddr<char> name = civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[(labels::build_colony) / 4].get());
		civ3::bytes_of(e.name()).strcpy(::civ3::Bytes(name));
		e.name().bytes()[0x3f] = 0;
		civ3::bytes_of(e.key()).copy("TFRM_Build_Colony", 18);
	}
	e.record() = index;
	e.more_count() = -1;
	e.line_count() = -1;
	e.key().bytes()[0x3f] = 0;
	e.lines() = 0;
	e.more_lines() = 0;
	return self;
}

CivilopediaMadeEntry civilopedia_worker_job_delete(CivilopediaMadeEntry self, uint32_t flags) {
	civilopedia_worker_job_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

void civilopedia_worker_job_destruct(CivilopediaMadeEntry self) {
	const CivilopediaEntry e = self.entry();
	e.vtable() = CIV3_VTABLE(civilopedia_worker_job_vtable);
	free_texts(e);
	free_allowed(e);
	// Its own record freed, and then once more, by when it is none.
	if (self.made()) {
		crt::operator_delete(gaddr<void>(self.record_at()));
		self.record_at() = nullptr;
		if (self.made()) {
			crt::operator_delete(gaddr<void>(nullptr));
			self.record_at() = nullptr;
		}
	}
	e.vtable() = CIV3_VTABLE(civilopedia_entry_vtable);
}

void civilopedia_worker_job_page(CivilopediaMadeEntry self) {
	uint8_t key_storage[0x104]{};
	// The texts' reader and the second one's key, where the original's frame
	// has them; the calls go below them.
	constexpr uint32_t depth = 0x268;
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	const gaddr<char> key = civ3::local_view<uint8_t[0x104]>(key_storage).ptr().as<char>();
	const Page page(depth);
	const CivilopediaEntry e = self.entry();
	if (!self.made()) self.record_at() = civ3::the_scenario().worker_jobs()[e.record()].ptr();
	page.head(e, 0x80000200);
	page.blue_links();
	page.read_texts(e, reader, key);
	if (Page::describes(e)) {
		page.paragraphs(e.more_lines(), e.more_count());
		return;
	}
	const biq::WorkerJob job(self.record_at().get().as<biq::WorkerJob>());
	bool requires_nothing = true;

	// The tech it requires.
	page.text_in(*page.font(heading_font), page.label(labels::requires_heading), 0x33, 0x1ce);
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
		if (resource_place(r) == -1) continue;
		requires_nothing = false;
		page.link_at(resource_place(r), k ? 0x136 : 0xae, y);
	}

	page.plain_blue_links();
	page.format_number(labels::base_turns, job.turns());
	page.fitted(civ3::temp_str().ptr(), 0x36, 0x19e, 0x1a3);
	page.paragraphs(e.lines(), e.line_count());
	if (requires_nothing) page.cover(4);
}

void civilopedia_worker_job_link(CivilopediaMadeEntry self) {
	const auto job = [&] { return biq::WorkerJob(self.record_at().get().as<biq::WorkerJob>()); };
	allow_by(self.entry(), CivilopediaEntry::tech, job().required_tech());
	for (uint32_t k = 0; k < 2; ++k) {
		const int32_t r = job().required_resources()[k];
		if (r == -1) return;
		if (resource_place(r) == -1) continue;
		allow(self.entry(), resource_place(r));
	}
}

void civilopedia_worker_job_picture(CivilopediaMadeEntry self, int32_t x, int32_t y) {
	// The picture's surface and the sprite cut of it, where the original's
	// frame has them; the calls go below them.
	const CivilopediaEntry e = self.entry();
	civ3::storage_t<Surface> picture_storage{};
	const Surface picture = civ3::local_view<Surface>(picture_storage);
	civ3::storage_t<Sprite> cut_storage{};
	const Sprite cut = civ3::local_view<Sprite>(cut_storage);
	civ3::engine::surface_construct(picture);
	civ3::engine::sprite_construct(cut.as<civ3::Sprite>());
	civ3::engine::surface_init(picture, 0x80, 0x80, 0, 1, 0, 0);
	cut_whole(picture, cut, e.large_picture().bytes()[0] ? e.large_picture().ptr() : ::civ3::source_literals::str_concepts_large.ptr());
	civ3::engine::sprite_draw(cut.as<civ3::Sprite>(), form_surface(), static_cast<uint32_t>(x + 1), static_cast<uint32_t>(y + 1), civ3::Palette(0));
	civ3::engine::sprite_release(cut.as<civ3::Sprite>());
	civ3::engine::surface_release(picture);
	end_sprite(cut);
	civ3::engine::surface_destruct(picture);
}

void civilopedia_worker_job_icon(CivilopediaMadeEntry self, int32_t x, int32_t y, Form form) {
	const CivilopediaEntry e = self.entry();
	civ3::storage_t<Surface> picture_storage{};
	const Surface picture = civ3::local_view<Surface>(picture_storage);
	civ3::storage_t<Sprite> cut_storage{};
	const Sprite cut = civ3::local_view<Sprite>(cut_storage);
	civ3::engine::surface_construct(picture);
	civ3::engine::sprite_construct(cut.as<civ3::Sprite>());
	civ3::engine::surface_init(picture, 0x80, 0x80, 0, 1, 0, 0);
	// Green, RGB555's: the original asks jgl's IsRGB565 (slot 0xb4), which
	// answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
	civ3::engine::window_fill_rect(form, static_cast<uint32_t>(x), static_cast<uint32_t>(y), 0x24, 0x24, 0x800003e0);
	cut_whole(picture, cut, e.small_picture().bytes()[0] ? e.small_picture().ptr() : ::civ3::source_literals::str_concepts_small.ptr());
	civ3::engine::sprite_draw(cut.as<civ3::Sprite>(), window_surface(form), static_cast<uint32_t>(x + 2), static_cast<uint32_t>(y + 2), civ3::Palette(0));
	civ3::engine::surface_release(picture);
	civ3::engine::sprite_release(cut.as<civ3::Sprite>());
	end_sprite(cut);
	civ3::engine::surface_destruct(picture);
}

} // namespace civ3::ui

