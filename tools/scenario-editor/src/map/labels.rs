use super::*;
use gpui::{
	AnyElement, ElementId, GlobalElementId, InspectorElementId, LayoutId, Position, Style, relative,
};

#[derive(Clone, Copy, PartialEq, Eq, PartialOrd, Ord)]
pub(super) enum Kind {
	City,
	Objects,
	Resource,
	Coordinates,
}

struct Caption {
	kind: Kind,
	selected: bool,
	at: Point<Pixels>,
	element: AnyElement,
}

#[derive(Default)]
pub(super) struct Labels(Vec<Caption>);
impl Labels {
	pub(super) fn add(&mut self, kind: Kind, selected: bool, x: f32, top: f32, label: Div) {
		self.0.push(Caption {
			kind,
			selected,
			at: point(px(x), px(top)),
			element: label
				.absolute()
				.left_0()
				.top_0()
				.max_w(px(244.))
				.into_any_element(),
		});
	}
}

fn place(
	area: Bounds<Pixels>,
	at: Point<Pixels>,
	size: gpui::Size<Pixels>,
	coordinates: bool,
) -> Option<Bounds<Pixels>> {
	if !area.contains(&at) {
		return None;
	}
	let mut origin = point((at.x - size.width / 2.).round(), at.y.round());
	let last = area.bottom_right() - point(size.width, size.height);
	if !coordinates {
		origin.x = origin.x.clamp(area.left(), last.x.max(area.left()));
	}
	(origin.x >= area.left() && origin.x <= last.x && origin.y <= last.y)
		.then(|| Bounds::new(origin, size))
}

// Only prepaint captions that fit. GPUI measures the actual scenario names and
// sprites before this pass, and a suppressed label must have no mouse hitbox.
impl Element for Labels {
	type RequestLayoutState = Vec<LayoutId>;
	type PrepaintState = Vec<usize>;
	fn id(&self) -> Option<ElementId> {
		None
	}
	fn source_location(&self) -> Option<&'static core::panic::Location<'static>> {
		None
	}
	fn request_layout(
		&mut self,
		_: Option<&GlobalElementId>,
		_: Option<&InspectorElementId>,
		window: &mut Window,
		cx: &mut App,
	) -> (LayoutId, Vec<LayoutId>) {
		self.0
			.sort_by_key(|c| (c.kind == Kind::Coordinates, !c.selected, c.kind));
		let children: Vec<_> = self
			.0
			.iter_mut()
			.map(|c| c.element.request_layout(window, cx))
			.collect();
		let style = Style {
			position: Position::Absolute,
			size: size(relative(1.).into(), relative(1.).into()),
			..Default::default()
		};
		(
			window.request_layout(style, children.iter().copied(), cx),
			children,
		)
	}
	fn prepaint(
		&mut self,
		_: Option<&GlobalElementId>,
		_: Option<&InspectorElementId>,
		bounds: Bounds<Pixels>,
		ids: &mut Vec<LayoutId>,
		window: &mut Window,
		cx: &mut App,
	) -> Vec<usize> {
		let area = bounds.inset(px(3.));
		let mut visible = Vec::new();
		// At large window sizes the grid alone can have thousands of labels.
		let mut bands =
			vec![Vec::<Bounds<Pixels>>::new(); (f32::from(bounds.size.height) / 32.) as usize + 1];
		for (i, c) in self.0.iter_mut().enumerate() {
			let measured = window.layout_bounds(ids[i]);
			let Some(target) = place(
				area,
				bounds.origin + c.at,
				measured.size,
				c.kind == Kind::Coordinates,
			) else {
				continue;
			};
			let padded = target.dilate(px(2.));
			let band = |y: Pixels| (f32::from(y - bounds.top()) / 32.) as usize;
			let rows = &mut bands[band(padded.top())..=band(padded.bottom())];
			if rows.iter().flatten().any(|other| other.intersects(&padded)) {
				continue;
			}
			for row in rows {
				row.push(target);
			}
			window.with_element_offset(target.origin - measured.origin, |w| {
				c.element.prepaint(w, cx)
			});
			visible.push(i);
		}
		visible
	}
	fn paint(
		&mut self,
		_: Option<&GlobalElementId>,
		_: Option<&InspectorElementId>,
		_: Bounds<Pixels>,
		_: &mut Vec<LayoutId>,
		visible: &mut Vec<usize>,
		window: &mut Window,
		cx: &mut App,
	) {
		for &i in visible.iter() {
			self.0[i].element.paint(window, cx);
		}
	}
}

#[test]
fn edge_labels_stay_on_the_map_and_coordinates_stay_on_their_tile() {
	let area = Bounds::new(point(px(3.), px(93.)), size(px(560.), px(476.)));
	let label = size(px(110.), px(20.));
	for x in [6., 280., 555.] {
		let at = point(px(x), px(130.));
		let b = place(area, at, label, false).unwrap();
		assert!(b.left() >= area.left() && b.right() <= area.right());
		assert_eq!(place(area, at, label, true).is_some(), x == 280.);
	}
	assert!(place(area, point(px(200.), px(559.)), label, false).is_none());
}
