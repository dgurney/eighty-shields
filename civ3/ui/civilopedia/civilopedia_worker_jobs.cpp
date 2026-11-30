// The Civilopedia's entries of the worker jobs (civ3/include/civ3/ui/civilopedia_records.h).

#include "civ3/engine/state.h"
#include "civ3/text.h"
#include "civ3/engine/window.h"
#include "civ3/engine/text.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/files.h"
#include "civ3/guest/global.h"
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

CivilopediaMadeEntry* civilopedia_worker_job_construct(CivilopediaMadeEntry* self, int32_t index, uint8_t made) {
	CivilopediaEntry* e = self;
	new (self) CivilopediaWorkerJob;
	e->allowed = 0;
	e->allowed_count = 0;
	self->made = made;
	e->kind = CivilopediaEntry::worker_job;
	if (!made) {
		biq::WorkerJob* job = &civ3::the_scenario().worker_jobs[index];
		self->record_at = job;
		e->name.assign(job->name.view());
		e->name[0x3f] = 0;
		e->key.assign(job->civilopedia_entry.view());
	} else {
		biq::WorkerJob* record(static_cast<biq::WorkerJob*>(crt::operator_new(sizeof(biq::WorkerJob))));
		self->record_at = record ? civ3::biq::worker_job::construct(record) : nullptr;
		char* const name = civ3::engine::text_buffer_check_ptr(&civ3::the_text_buffer(), civ3::text_labels()[static_cast<int32_t>((labels::build_colony) / 4)]);
		e->name.assign(cstr::view(name));
		e->name[0x3f] = 0;
		e->key.assign("TFRM_Build_Colony");
	}
	e->record = index;
	e->more_count = -1;
	e->line_count = -1;
	e->key[0x3f] = 0;
	e->lines = 0;
	e->more_lines = 0;
	return self;
}

} // namespace civ3::ui

civ3::CivilopediaEntry* civ3::CivilopediaWorkerJob::delete_entry(uint32_t flags) {
	CivilopediaMadeEntry* self = static_cast<civ3::CivilopediaMadeEntry*>(this);
	destruct();
	if (flags & 1) crt::operator_delete(self);
	return self;
}

void civ3::CivilopediaWorkerJob::destruct() {
	CivilopediaMadeEntry* self = this;
	CivilopediaEntry* e = self;
	ui::civilopedia_page::free_texts(e);
	ui::civilopedia_page::free_allowed(e);
	// Its own record freed, and then once more, by when it is none.
	if (self->made) {
		crt::operator_delete(static_cast<void*>(self->record_at));
		self->record_at = nullptr;
		if (self->made) {
			crt::operator_delete(static_cast<void*>(nullptr));
			self->record_at = nullptr;
		}
	}
}

void civ3::CivilopediaWorkerJob::draw_page() {
	CivilopediaMadeEntry* self = static_cast<civ3::CivilopediaMadeEntry*>(this);
	civ3::FixedString<0x104> key_buffer{};
	// The texts' reader and the second one's key, where the original's frame
	// has them; the calls go below them.
	constexpr uint32_t depth = 0x268;
	TextReader reader_storage{};
	TextReader* reader = &reader_storage;
	char* const key = key_buffer.ptr();
	ui::civilopedia_page::Page page(depth);
	CivilopediaEntry* e = self;
	if (!self->made) self->record_at = &civ3::the_scenario().worker_jobs[e->record];
	page.head(e, 0x80000200);
	page.blue_links();
	page.read_texts(e, reader, key);
	if (ui::civilopedia_page::Page::describes(e)) {
		page.paragraphs(e->more_lines, e->more_count);
		return;
	}
	biq::WorkerJob* job = static_cast<biq::WorkerJob*>(self->record_at);
	bool requires_nothing = true;

	// The tech it requires.
	page.text_in(page.font(ui::civilopedia_page::heading_font), page.label(labels::requires_heading), 0x33, 0x1ce);
	int32_t y = page.baseline(ui::civilopedia_page::heading_font) + 0x1df;
	page.text(page.label(labels::advances), 0x33, y);
	if (job->required_tech != -1) {
		const int32_t place = page.pedia->link(CivilopediaEntry::tech, job->required_tech);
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
		const int32_t r = job->required_resources[k];
		if (r == -1) break;
		if (ui::resource_place(r) == -1) continue;
		requires_nothing = false;
		page.link_at(ui::resource_place(r), k ? 0x136 : 0xae, y);
	}

	page.plain_blue_links();
	page.format_number(labels::base_turns, job->turns);
	page.fitted(civ3::temp_str().ptr(), 0x36, 0x19e, 0x1a3);
	page.paragraphs(e->lines, e->line_count);
	if (requires_nothing) page.cover(4);
}

void civ3::CivilopediaWorkerJob::link_entry() {
	CivilopediaMadeEntry* self = static_cast<civ3::CivilopediaMadeEntry*>(this);
	const auto job = [&] { return static_cast<biq::WorkerJob*>(self->record_at); };
	ui::civilopedia_page::allow_by(self, CivilopediaEntry::tech, job()->required_tech);
	for (uint32_t k = 0; k < 2; ++k) {
		const int32_t r = job()->required_resources[k];
		if (r == -1) return;
		if (ui::resource_place(r) == -1) continue;
		ui::civilopedia_page::allow(self, ui::resource_place(r));
	}
}

void civ3::CivilopediaWorkerJob::draw_picture(int32_t x, int32_t y) {
	CivilopediaMadeEntry* self = static_cast<civ3::CivilopediaMadeEntry*>(this);
	// The picture's surface and the sprite cut of it, where the original's
	// frame has them; the calls go below them.
	CivilopediaEntry* e = self;
	Surface picture_storage{};
	Surface* picture = &picture_storage;
	Sprite cut_storage{};
	Sprite* cut = &cut_storage;
	civ3::engine::surface_construct(picture);
	civ3::engine::sprite_construct(static_cast<civ3::Sprite*>(cut));
	civ3::engine::surface_init(picture, 0x80, 0x80, 0, 1, 0, 0);
	ui::civilopedia_page::cut_whole(picture, cut, e->large_picture[0] ? e->large_picture.ptr() : ::civ3::source_literals::str_concepts_large.ptr());
	civ3::engine::sprite_draw(static_cast<civ3::Sprite*>(cut), ui::civilopedia_page::form_surface(), static_cast<uint32_t>(x + 1), static_cast<uint32_t>(y + 1), nullptr);
	civ3::engine::sprite_release(static_cast<civ3::Sprite*>(cut));
	civ3::engine::surface_release(picture);
	ui::civilopedia_page::end_sprite(cut);
	civ3::engine::surface_destruct(picture);
}

void civ3::CivilopediaWorkerJob::draw_icon(int32_t x, int32_t y, Form* form) {
	CivilopediaMadeEntry* self = static_cast<civ3::CivilopediaMadeEntry*>(this);
	CivilopediaEntry* e = self;
	Surface picture_storage{};
	Surface* picture = &picture_storage;
	Sprite cut_storage{};
	Sprite* cut = &cut_storage;
	civ3::engine::surface_construct(picture);
	civ3::engine::sprite_construct(static_cast<civ3::Sprite*>(cut));
	civ3::engine::surface_init(picture, 0x80, 0x80, 0, 1, 0, 0);
	// Green, RGB555's: the original asks jgl's IsRGB565 (slot 0xb4), which
	// answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
	civ3::engine::window_fill_rect(form, static_cast<uint32_t>(x), static_cast<uint32_t>(y), 0x24, 0x24, 0x800003e0);
	ui::civilopedia_page::cut_whole(picture, cut, e->small_picture[0] ? e->small_picture.ptr() : ::civ3::source_literals::str_concepts_small.ptr());
	civ3::engine::sprite_draw(static_cast<civ3::Sprite*>(cut), ui::civilopedia_page::window_surface(form), static_cast<uint32_t>(x + 2), static_cast<uint32_t>(y + 2), nullptr);
	civ3::engine::surface_release(picture);
	civ3::engine::sprite_release(static_cast<civ3::Sprite*>(cut));
	ui::civilopedia_page::end_sprite(cut);
	civ3::engine::surface_destruct(picture);
}

