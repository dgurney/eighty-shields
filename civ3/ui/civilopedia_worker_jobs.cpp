// The Civilopedia's entries of the worker jobs (civ3/include/civ3/ui/civilopedia_records.h).

#include "civ3/guest/bytes.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/files.h"
#include "civ3/guest/frame.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/source_literals.h"
#include "civ3/ui/civilopedia_records.h"

#include "civ3/game/biq/worker_job.h"
#include "civ3/game/labels.h"
#include "civ3/ui/civilopedia_page.h"


namespace civ3::ui {

using namespace civilopedia_page;

namespace {

// The place of a resource's entry, or -1.
int32_t resource_place(rc::Cpu& c, uint32_t depth, int32_t r) {
	return the_civilopedia(c).link(resource_kind(c, depth, resource(c, r)), r);
}

} // namespace

CivilopediaMadeEntry civilopedia_worker_job_construct(rc::Cpu& c, CivilopediaMadeEntry self, int32_t index,
                                                      uint8_t made) {
	const CivilopediaEntry e = self.entry();
	e.vtable() = CIV3_VTABLE(civilopedia_worker_job_vtable);
	e.allowed().set(0);
	e.allowed_count() = 0;
	self.made() = made;
	e.kind() = CivilopediaEntry::worker_job;
	if (!made) {
		const biq::WorkerJob job = civ3::the_scenario(c).worker_jobs()[u32(index)];
		self.record_at() = job.ptr();
		civ3::bytes_of(e.name()).strcpy(civ3::bytes_of(job.name()));
		e.name().bytes()[0x3f] = 0;
		civ3::bytes_of(e.key()).strcpy(civ3::bytes_of(job.civilopedia_entry()));
	} else {
		const biq::WorkerJob record(c, direct<crt::operator_new>(c, sizeof(civ3::storage_t<biq::WorkerJob>)).as<biq::WorkerJob>());
		self.record_at() = record ? civ3::direct<civ3::biq::worker_job::construct>(c,
			record).ptr() : nullptr;
		const gaddr<char> name = civ3::direct<civ3::engine::text_buffer_check_ptr>(c,
			civ3::the_text_buffer(c),
			civ3::text_labels(c)[(labels::build_colony) / 4].get());
		civ3::bytes_of(e.name()).strcpy(::civ3::Bytes(c, name));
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

CivilopediaMadeEntry civilopedia_worker_job_delete(rc::Cpu& c, CivilopediaMadeEntry self, uint32_t flags) {
	direct<civilopedia_worker_job_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, self.ptr());
	return self;
}

void civilopedia_worker_job_destruct(rc::Cpu& c, CivilopediaMadeEntry self) {
	const CivilopediaEntry e = self.entry();
	e.vtable() = CIV3_VTABLE(civilopedia_worker_job_vtable);
	free_texts(c, e);
	free_allowed(c, e);
	// Its own record freed, and then once more, by when it is none.
	if (self.made()) {
		direct<crt::operator_delete>(c, gaddr<void>(self.record_at()));
		self.record_at() = nullptr;
		if (self.made()) {
			direct<crt::operator_delete>(c, gaddr<void>(nullptr));
			self.record_at() = nullptr;
		}
	}
	e.vtable() = CIV3_VTABLE(civilopedia_entry_vtable);
}

void civilopedia_worker_job_page(rc::Cpu& c, CivilopediaMadeEntry self) {
	uint8_t key_storage[0x104]{};
	// The texts' reader and the second one's key, where the original's frame
	// has them; the calls go below them.
	constexpr uint32_t depth = 0x268;
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	const gaddr<char> key = civ3::local_view<uint8_t[0x104]>(key_storage).ptr().as<char>();
	const Page page(c, depth);
	const CivilopediaEntry e = self.entry();
	if (!self.made()) self.record_at() = civ3::the_scenario(c).worker_jobs()[u32(e.record())].ptr();
	page.head(e, 0x80000200);
	page.blue_links();
	page.read_texts(e, reader, key);
	if (Page::describes(e)) {
		page.paragraphs(e.more_lines(), e.more_count());
		return;
	}
	const biq::WorkerJob job(c, self.record_at().get().as<biq::WorkerJob>());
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
		if (resource_place(c, depth, r) == -1) continue;
		requires_nothing = false;
		page.link_at(resource_place(c, depth, r), k ? 0x136 : 0xae, y);
	}

	page.plain_blue_links();
	page.format_number(labels::base_turns, job.turns());
	page.fitted(civ3::temp_str(c).ptr(), 0x36, 0x19e, 0x1a3);
	page.paragraphs(e.lines(), e.line_count());
	if (requires_nothing) page.cover(4);
}

void civilopedia_worker_job_link(rc::Cpu& c, CivilopediaMadeEntry self) {
	const auto job = [&] { return biq::WorkerJob(c, self.record_at().get().as<biq::WorkerJob>()); };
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
	civ3::storage_t<Surface> picture_storage{};
	const Surface picture = civ3::local_view<Surface>(picture_storage);
	civ3::storage_t<Sprite> cut_storage{};
	const Sprite cut = civ3::local_view<Sprite>(cut_storage);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, picture);
	civ3::direct_at<civ3::engine::sprite_construct>(c, depth, cut.as<civ3::Sprite>());
	civ3::direct_at<civ3::engine::surface_init>(c, depth, picture, 0x80, 0x80, 0, 1, 0, 0);
	cut_whole(c, depth, picture, cut, e.large_picture().bytes()[0] ? e.large_picture().ptr() : ::civ3::source_literals::str_concepts_large.ptr());
	civ3::direct_at<civ3::engine::sprite_draw>(c, depth, cut.as<civ3::Sprite>(), form_surface(c),
		u32(x + 1), u32(y + 1), civ3::Palette(c, 0));
	civ3::direct_at<civ3::engine::sprite_release>(c, depth, cut.as<civ3::Sprite>());
	civ3::direct_at<civ3::engine::surface_release>(c, depth, picture);
	end_sprite(c, depth, cut);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, picture);
}

void civilopedia_worker_job_icon(rc::Cpu& c, CivilopediaMadeEntry self, int32_t x, int32_t y, Form form) {
	constexpr uint32_t depth = icon_depth;
	const CivilopediaEntry e = self.entry();
	civ3::storage_t<Surface> picture_storage{};
	const Surface picture = civ3::local_view<Surface>(picture_storage);
	civ3::storage_t<Sprite> cut_storage{};
	const Sprite cut = civ3::local_view<Sprite>(cut_storage);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, picture);
	civ3::direct_at<civ3::engine::sprite_construct>(c, depth, cut.as<civ3::Sprite>());
	civ3::direct_at<civ3::engine::surface_init>(c, depth, picture, 0x80, 0x80, 0, 1, 0, 0);
	// Green, RGB555's: the original asks jgl's IsRGB565 (slot 0xb4), which
	// answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
	civ3::direct_at<civ3::engine::window_fill_rect>(c, depth, form, u32(x), u32(y), 0x24, 0x24,
		0x800003e0);
	cut_whole(c, depth, picture, cut, e.small_picture().bytes()[0] ? e.small_picture().ptr() : ::civ3::source_literals::str_concepts_small.ptr());
	civ3::direct_at<civ3::engine::sprite_draw>(c, depth, cut.as<civ3::Sprite>(),
		window_surface(form), u32(x + 2), u32(y + 2), civ3::Palette(c, 0));
	civ3::direct_at<civ3::engine::surface_release>(c, depth, picture);
	civ3::direct_at<civ3::engine::sprite_release>(c, depth, cut.as<civ3::Sprite>());
	end_sprite(c, depth, cut);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, picture);
}

} // namespace civ3::ui

CIV3_ADAPTER(civilopedia_worker_job_construct, civ3::ui::civilopedia_worker_job_construct);
CIV3_ADAPTER(civilopedia_worker_job_delete, civ3::ui::civilopedia_worker_job_delete);
CIV3_ADAPTER(civilopedia_worker_job_destruct, civ3::ui::civilopedia_worker_job_destruct);
CIV3_ADAPTER(civilopedia_worker_job_page, civ3::ui::civilopedia_worker_job_page);
CIV3_ADAPTER(civilopedia_worker_job_link, civ3::ui::civilopedia_worker_job_link);
CIV3_ADAPTER(civilopedia_worker_job_picture, civ3::ui::civilopedia_worker_job_picture);
CIV3_ADAPTER(civilopedia_worker_job_icon, civ3::ui::civilopedia_worker_job_icon);
