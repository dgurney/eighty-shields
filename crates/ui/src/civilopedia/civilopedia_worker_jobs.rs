//! The Civilopedia's entries of the worker jobs (vtable 0x0066b064): each
//! requires its tech and resources (up to the first of the two that is
//! none), and shows its turns.

use civ3_engine::flc::Sprite;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_game::biq::worker_job::WorkerJob;
use civ3_game::labels;
use civ3_game::state::scenario;

use crate::art_loader::draw_held;
use crate::civilopedia::{CivilopediaEntry, CivilopediaMadeEntry, Entry, RecordAt};
use crate::civilopedia_page::{
	self as page, Page, allow, allow_by, cut_whole, entry, form_surface, free_allowed, free_texts,
	label, resource, resource_kind, temp, the_civilopedia, the_civilopedia_mut, window_surface,
};
use crate::engine::form::Form;
use crate::source_literals::{str_concepts_large, str_concepts_small};
use crate::state::UiCx;

/// The place of a resource's entry, or -1.
fn resource_place(cx: &UiCx<'_>, r: i32) -> i32 {
	the_civilopedia(cx).link(resource_kind(resource(cx, r)), r)
}

/// The worker job an entry's record is.
fn job_of(cx: &UiCx<'_>, place: i32) -> WorkerJob {
	match the_civilopedia(cx).entry(place).record_at() {
		RecordAt::WorkerJob(own) => (**own).clone(),
		RecordAt::Scenario(i) => scenario::record(&cx.gs.scenario.worker_jobs, *i).clone(),
		_ => WorkerJob::new(),
	}
}

impl CivilopediaMadeEntry {
	/// Of the TFRM record's index; or, where `made`, the index past the
	/// scenario's, for a record of its own as constructed: "Build Colony",
	/// under TFRM_Build_Colony.
	pub fn worker_job(cx: &mut UiCx<'_>, index: i32, made: u8) -> Entry {
		let mut m = CivilopediaMadeEntry {
			entry: CivilopediaEntry {
				vtable: civ3_base::vtable!(civilopedia_worker_job_vtable),
				..CivilopediaEntry::default()
			},
			..CivilopediaMadeEntry::default()
		};
		m.entry.allowed = None;
		m.entry.allowed_count = 0;
		m.made = made;
		m.entry.kind = CivilopediaEntry::worker_job;
		if made == 0 {
			let job = scenario::record(&cx.gs.scenario.worker_jobs, index);
			let (name, key) = (
				job.name.view().to_vec(),
				job.civilopedia_entry.view().to_vec(),
			);
			m.record_at = RecordAt::Scenario(index);
			m.entry.name.assign(&name);
			m.entry.name.chars[0x3f] = 0;
			m.entry.key.assign(&key);
		} else {
			m.record_at = RecordAt::WorkerJob(Box::new(WorkerJob::new()));
			let name = label(cx, labels::build_colony).unwrap_or_default();
			m.entry.name.assign(&name);
			m.entry.name.chars[0x3f] = 0;
			m.entry.key.assign(b"TFRM_Build_Colony");
		}
		m.entry.record = index;
		m.entry.more_count = -1;
		m.entry.line_count = -1;
		m.entry.key.chars[0x3f] = 0;
		m.entry.lines = None;
		m.entry.more_lines = None;
		Entry::CivilopediaWorkerJob(m)
	}

	/// Its destructor: its texts and links freed, then its own record (and
	/// then once more, by when it is none).
	pub fn worker_job_destruct(m: &mut CivilopediaMadeEntry) {
		free_texts(&mut m.entry);
		free_allowed(&mut m.entry);
		if m.made != 0 {
			m.record_at = RecordAt::None;
		}
	}
}

impl Entry {
	pub fn worker_job_draw_page(cx: &mut UiCx<'_>, place: i32) {
		let page = Page::new(cx);
		let made = the_civilopedia(cx)
			.entry(place)
			.made()
			.map_or(0, |m| m.made);
		let record = entry(cx, place).record;
		if made == 0
			&& let Some(at) = the_civilopedia_mut(cx).entry_mut(place).record_at_mut()
		{
			*at = RecordAt::Scenario(record);
		}
		page.head(cx, place, 0x80000200, 0x43);
		page.blue_links(cx);
		page.read_texts(cx, place);
		if Page::describes(cx, place) {
			page.more_paragraphs(cx, place, 0x36);
			return;
		}
		let job = job_of(cx, place);
		let mut requires_nothing = true;

		// The tech it requires.
		let heading = page.font(cx, page::heading_font);
		let requires = label(cx, labels::requires_heading);
		page.text_in(cx, heading, requires.as_deref(), 0x33, 0x1ce);
		let mut y = page.baseline(cx, page::heading_font) + 0x1df;
		let advances = label(cx, labels::advances);
		page.text(cx, advances.as_deref(), 0x33, y);
		if job.required_tech != -1 {
			let at = the_civilopedia(cx).link(CivilopediaEntry::tech, job.required_tech);
			if at != -1 {
				requires_nothing = false;
				page.link_at(cx, at, 0xf2, y, 0);
			}
		}

		// The resources, up to its first of none.
		y += 0x5c;
		page.plain_blue_links(cx);
		let resources = label(cx, labels::resources);
		page.text(cx, resources.as_deref(), 0x33, y);
		for k in 0..2 {
			let r = job.required_resources[k];
			if r == -1 {
				break;
			}
			if resource_place(cx, r) == -1 {
				continue;
			}
			requires_nothing = false;
			let at = resource_place(cx, r);
			page.link_at(cx, at, if k != 0 { 0x136 } else { 0xae }, y, 0);
		}

		page.plain_blue_links(cx);
		page.format_number(cx, labels::base_turns, job.turns);
		let text = temp(cx);
		page.fitted(cx, &text, 0x36, 0x19e, 0x1a3);
		page.text_paragraphs(cx, place, false, 0x36);
		if requires_nothing {
			page.cover(cx, 4);
		}
	}

	pub fn worker_job_link_entry(cx: &mut UiCx<'_>, place: i32) {
		let job = job_of(cx, place);
		allow_by(cx, place, CivilopediaEntry::tech, job.required_tech);
		for r in job.required_resources {
			if r == -1 {
				return;
			}
			if resource_place(cx, r) == -1 {
				continue;
			}
			let at = resource_place(cx, r);
			allow(cx, place, at);
		}
	}

	pub fn worker_job_draw_picture(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32) {
		// The picture's surface and the sprite cut of it, where the
		// original's frame has them.
		let mut picture = Surface::new(cx);
		let mut cut = Sprite::new();
		picture.init(cx, 0x80, 0x80, 0, 1, 0, 0);
		let e = entry(cx, place);
		let path = if e.large_picture.is_empty() {
			str_concepts_large.get().to_vec()
		} else {
			e.large_picture.view().to_vec()
		};
		cut_whole(cx, &mut picture, &mut cut, &path);
		let target = form_surface(cx);
		draw_held(cx, &mut cut, target, (x + 1) as u32, (y + 1) as u32, None);
		cut.release(cx.es);
		picture.release_surface(cx.es);
		cut.destruct(cx.es);
		picture.destruct(cx);
	}

	pub fn worker_job_draw_icon(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32, form: WindowId) {
		let mut picture = Surface::new(cx);
		let mut cut = Sprite::new();
		picture.init(cx, 0x80, 0x80, 0, 1, 0, 0);
		// Green, RGB555's: the original asks jgl's IsRGB565 (slot 0xb4),
		// which answers 0 (SurfaceFormat in jgl's surface).
		Form::fill_rect(cx, form, x as u32, y as u32, 0x24, 0x24, 0x800003e0);
		let e = entry(cx, place);
		let path = if e.small_picture.is_empty() {
			str_concepts_small.get().to_vec()
		} else {
			e.small_picture.view().to_vec()
		};
		cut_whole(cx, &mut picture, &mut cut, &path);
		draw_held(
			cx,
			&mut cut,
			window_surface(form),
			(x + 2) as u32,
			(y + 2) as u32,
			None,
		);
		picture.release_surface(cx.es);
		cut.release(cx.es);
		cut.destruct(cx.es);
		picture.destruct(cx);
	}
}
