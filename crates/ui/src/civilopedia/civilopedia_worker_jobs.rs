//! The Civilopedia's entries of the worker jobs (vtable 0x0066b064): each
//! requires its tech and resources (up to the first of the two that is
//! none), and shows its turns.

use civ3_engine::flc::Sprite;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::WindowId;
use civ3_game::biq::worker_job::TerraformImprovement;
use civ3_game::labels;
use civ3_game::state::scenario;

use crate::art_loader::draw_held;
use crate::civilopedia::{Entry, PediaItem, PediaOwnedItem, RecordAt};
use crate::civilopedia_page::{
	self as page, Page, allow, allow_by, cut_whole, entry, form_surface, label, resource,
	resource_kind, temp, the_civilopedia, the_civilopedia_mut, window_surface,
};
use crate::engine::form::GraphicWindow;
use crate::source_literals::{STR_CONCEPTS_LARGE, STR_CONCEPTS_SMALL};
use crate::state::UiCx;

/// The place of a resource's entry.
fn resource_place(cx: &UiCx<'_>, r: i32) -> Option<i32> {
	the_civilopedia(cx).link(resource_kind(resource(cx, r)), r)
}

/// The worker job an entry's record is.
pub(crate) fn job_of(cx: &UiCx<'_>, place: i32) -> TerraformImprovement {
	match the_civilopedia(cx).entry(place).record_at() {
		RecordAt::WorkerJob(own) => (**own).clone(),
		RecordAt::Scenario(i) => {
			scenario::record(cx.gs.scenario.worker_jobs.as_deref(), *i).clone()
		}
		_ => TerraformImprovement::new(),
	}
}

impl PediaOwnedItem {
	/// Of the TFRM record's index; or, where `made`, the index past the
	/// scenario's, for a record of its own as constructed: "Build Colony",
	/// under TFRM_Build_Colony.
	pub fn worker_job(cx: &mut UiCx<'_>, index: i32, made: bool) -> Entry {
		let mut entry = PediaItem {
			vtable: civ3_base::vtable!(PEDIA_TERRAFORM_IMP_VTABLE),
			kind: PediaItem::WORKER_JOB,
			record: index,
			more_count: -1,
			line_count: -1,
			..PediaItem::default()
		};
		let (name, key, record_at) = if made {
			let name = label(cx, labels::BUILD_COLONY).unwrap_or_default();
			let own = RecordAt::WorkerJob(Box::new(TerraformImprovement::new()));
			(name, b"TFRM_Build_Colony".to_vec(), own)
		} else {
			let job = scenario::record(cx.gs.scenario.worker_jobs.as_deref(), index);
			let (name, key) = (
				job.name.view().to_vec(),
				job.civilopedia_entry.view().to_vec(),
			);
			(name, key, RecordAt::Scenario(index))
		};
		// Its name and key copied, each cut to its field.
		entry.name.assign(&name);
		entry.name.chars[0x3f] = 0;
		entry.key.assign(&key);
		entry.key.chars[0x3f] = 0;
		Entry::PediaTerraformImp(PediaOwnedItem {
			entry,
			made: u8::from(made),
			record_at,
			..PediaOwnedItem::default()
		})
	}
}

impl Entry {
	pub fn worker_job_display(cx: &mut UiCx<'_>, place: i32) {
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

		// The tech it requires.
		let heading = page.font(cx, page::HEADING_FONT);
		let requires = label(cx, labels::REQUIRES_HEADING);
		page.text_in(cx, heading, requires.as_deref(), 0x33, 0x1ce);
		let mut y = page.baseline(cx, page::HEADING_FONT) + 0x1df;
		let advances = label(cx, labels::ADVANCES);
		page.text(cx, advances.as_deref(), 0x33, y);
		let tech = the_civilopedia(cx).link(PediaItem::TECH, job.required_tech);
		if let Some(at) = tech {
			page.link_at(cx, at, 0xf2, y, 0);
		}
		let mut requires_nothing = tech.is_none();

		// The resources, up to its first of none.
		y += 0x5c;
		page.plain_blue_links(cx);
		let resources = label(cx, labels::RESOURCES);
		page.text(cx, resources.as_deref(), 0x33, y);
		for (k, &r) in job.required_resources.iter().enumerate() {
			if r == -1 {
				break;
			}
			let Some(at) = resource_place(cx, r) else {
				continue;
			};
			requires_nothing = false;
			page.link_at(cx, at, if k == 0 { 0xae } else { 0x136 }, y, 0);
		}

		page.plain_blue_links(cx);
		page.format_number(cx, labels::BASE_TURNS, job.turns);
		let text = temp(cx);
		page.fitted(cx, &text, 0x36, 0x19e, 0x1a3);
		page.text_paragraphs(cx, place, false, 0x36);
		if requires_nothing {
			page.cover(cx, 4);
		}
	}

	pub fn worker_job_process_prerequisites(cx: &mut UiCx<'_>, place: i32) {
		let job = job_of(cx, place);
		allow_by(cx, place, PediaItem::TECH, job.required_tech);
		for r in job.required_resources {
			if r == -1 {
				return;
			}
			if let Some(at) = resource_place(cx, r) {
				allow(cx, place, at);
			}
		}
	}

	pub fn worker_job_display_large_icon(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32) {
		// The picture's surface and the sprite cut of it, where the
		// original's frame has them.
		let mut picture = Buffer::new(cx);
		let mut cut = Sprite::new();
		picture.init(cx, 0x80, 0x80, 0, 1, 0);
		let e = entry(cx, place);
		let path = if e.large_picture.is_empty() {
			STR_CONCEPTS_LARGE.get().to_vec()
		} else {
			e.large_picture.view().to_vec()
		};
		cut_whole(cx, &mut picture, &mut cut, &path);
		let target = form_surface(cx);
		draw_held(cx, &mut cut, target, (x + 1) as u32, (y + 1) as u32, None);
		cut.close(cx.es);
		picture.close(cx.es);
		cut.destruct(cx.es);
		picture.destruct(cx);
	}

	pub fn worker_job_display_small_icon(
		cx: &mut UiCx<'_>,
		place: i32,
		x: i32,
		y: i32,
		form: WindowId,
	) {
		let mut picture = Buffer::new(cx);
		let mut cut = Sprite::new();
		picture.init(cx, 0x80, 0x80, 0, 1, 0);
		// Green, RGB555's: the original asks `JGLSys::screen_mask` (slot 0xb4),
		// which answers 0 (BufferFormat in jgl's surface).
		GraphicWindow::fill_rect(cx, form, x as u32, y as u32, 0x24, 0x24, 0x800003e0);
		let e = entry(cx, place);
		let path = if e.small_picture.is_empty() {
			STR_CONCEPTS_SMALL.get().to_vec()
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
		picture.close(cx.es);
		cut.close(cx.es);
		cut.destruct(cx.es);
		picture.destruct(cx);
	}
}
