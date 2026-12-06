use std::ops::Range;

use kurbo::{Line, PathEl, PathSeg, Point, flatten, segments};
use zeno::{Command, Fill, Placement, Transform, Vector};

pub fn rasterize(commands: &[Command], transform: Transform) -> (Vec<u8>, Placement) {
	let bounds = zeno::bounds(commands, Fill::NonZero, Some(transform));
	let min = bounds.min.floor();
	let size = bounds.max.ceil() - min;
	let place = Placement {
		left: min.x as i32,
		top: min.y as i32,
		width: size.x as u32,
		height: size.y as u32,
	};
	let (width, height) = (place.width as usize, place.height as usize);
	if width == 0 || height == 0 {
		return (Vec::new(), place);
	}

	let point = |p: Vector| {
		let p = transform.transform_point(p);
		Point::new(
			f64::from(p.x) - f64::from(min.x),
			f64::from(p.y) - f64::from(min.y),
		)
	};
	let path = commands.iter().map(|&command| match command {
		Command::MoveTo(p) => PathEl::MoveTo(point(p)),
		Command::LineTo(p) => PathEl::LineTo(point(p)),
		Command::QuadTo(a, p) => PathEl::QuadTo(point(a), point(p)),
		Command::CurveTo(a, b, p) => PathEl::CurveTo(point(a), point(b), point(p)),
		Command::Close => PathEl::ClosePath,
	});
	let mut flattened = Vec::new();
	// Chords can miss pixel centers near a hinted curve. Keep the
	// tolerance well below the TrueType grid's 1/64 of a pixel.
	flatten(path, 1. / 4096., |element| flattened.push(element));
	let edges: Vec<_> = segments(flattened)
		.map(|segment| match segment {
			PathSeg::Line(line) => line,
			_ => unreachable!("flattened outline"),
		})
		.collect();
	let rows = scan_lines(&edges, height, false);
	let columns = scan_lines(&edges, width, true);
	let axes = [(false, &rows, &columns), (true, &columns, &rows)];
	let pixel = |vertical, line, along| {
		if vertical {
			along * width + line
		} else {
			line * width + along
		}
	};
	let mut mask = vec![0; width * height];

	// TrueType fills pixel centers inside or on the outline. Scanning both
	// ways also covers ties where an edge runs along one center line.
	for (vertical, lines, across) in axes {
		for (line, spans) in lines.iter().enumerate() {
			for span in spans {
				let (first, last) = centers(span);
				for along in first.max(0)..=last.min(across.len() as i32 - 1) {
					mask[pixel(vertical, line, along as usize)] = 255;
				}
			}
		}
	}

	// Use Lucida Sans's common mode, simple dropout control without stubs.
	// FreeType v35's outline tags show that '#' and '*' disable dropouts.
	// Skrifa exposes the fitted outline without those per-glyph modes.
	for (vertical, lines, across) in axes {
		for (line, spans) in lines.iter().enumerate() {
			for span in spans {
				let (after, before) = centers(span);
				if after <= before {
					continue;
				}
				let pixel_at = |along: i32| {
					pixel(
						vertical,
						line,
						along.clamp(0, across.len() as i32 - 1) as usize,
					)
				};
				let (a, b) = (pixel_at(before), pixel_at(after));
				if mask[a] == 0
					&& mask[b] == 0
					&& continues(lines, across, line, before, after, -1)
					&& continues(lines, across, line, before, after, 1)
				{
					// Prefer the left pixel in a row or the bottom one in a column.
					mask[if vertical { b } else { a }] = 255;
				}
			}
		}
	}
	(mask, place)
}

type ScanLine = Vec<Range<f64>>;

fn scan_lines(edges: &[Line], count: usize, vertical: bool) -> Vec<ScanLine> {
	let axis = |p: Point| if vertical { (p.y, p.x) } else { (p.x, p.y) };
	let mut intersections = vec![Vec::new(); count];
	for edge in edges {
		let (a, b) = (axis(edge.p0), axis(edge.p1));
		let (low, high, direction) = if a.1 <= b.1 { (a, b, 1) } else { (b, a, -1) };
		// Half-open edges avoid counting a shared vertex twice.
		let first = (low.1 - 0.5).ceil() as usize;
		let end = (high.1 - 0.5).ceil() as usize;
		for (line, crossings) in intersections.iter_mut().enumerate().take(end).skip(first) {
			let t = (line as f64 + 0.5 - low.1) / (high.1 - low.1);
			crossings.push((low.0 + t * (high.0 - low.0), direction));
		}
	}
	intersections
		.into_iter()
		.map(|mut crossings| {
			crossings.sort_unstable_by(|a, b| a.0.total_cmp(&b.0));
			let mut spans = Vec::new();
			let mut winding = 0;
			let mut start = 0.;
			for (position, direction) in crossings {
				if winding == 0 {
					start = position;
				}
				winding += direction;
				if winding == 0 {
					spans.push(start..position);
				}
			}
			spans
		})
		.collect()
}

fn centers(span: &Range<f64>) -> (i32, i32) {
	(
		(span.start - 0.5).ceil() as i32,
		(span.end - 0.5).floor() as i32,
	)
}

fn continues(
	lines: &[ScanLine],
	across: &[ScanLine],
	line: usize,
	before: i32,
	after: i32,
	direction: isize,
) -> bool {
	let Some(next) = line
		.checked_add_signed(direction)
		.and_then(|i| lines.get(i))
	else {
		return false;
	};
	// A thin span is a dropout only if both edges continue out of the
	// adjacent grid square. Count crossings on the three other sides.
	let crossings = |spans: &[Range<f64>], low: f64, high: f64| {
		spans
			.iter()
			.flat_map(|span| [span.start, span.end])
			.filter(|&p| p >= low && p <= high)
			.count()
	};
	let here = line as f64 + 0.5;
	let there = here + direction as f64;
	let opposite = crossings(next, f64::from(before) + 0.5, f64::from(after) + 0.5);
	let sides: usize = [before, after]
		.into_iter()
		.filter_map(|index| across.get(index as usize))
		.map(|spans| crossings(spans, here.min(there), here.max(there)))
		.sum();
	opposite + sides >= 2
}
