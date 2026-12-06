pub mod dataio;
pub mod dataio_classes;
pub mod graphics;
pub mod map_renderer;
pub mod saved_fields;
pub mod text;

/// The layout checks of the classes' tests: each path's original offset in
/// the class, and its size.
#[cfg(test)]
pub(crate) fn check_layout<V: civ3_base::layout::OriginalLayout>(
	size: u32,
	fields: &[(&str, u32)],
) {
	let layout = &V::LAYOUT;
	for &(path, at) in fields {
		assert_eq!(
			civ3_base::layout::offset_of(layout, path),
			at,
			"{}.{path}",
			layout.name
		);
	}
	assert_eq!(layout.size, size, "{}'s size", layout.name);
}

/// Checks a class's save list: each saved field's name, file offset, and width.
#[cfg(test)]
pub(crate) fn check_saves<V: civ3_base::layout::OriginalLayout>(saves: &[(&str, u32, u32)]) {
	let civ3_base::layout::Shape::Struct {
		fields,
		saves: listed,
	} = V::LAYOUT.shape
	else {
		panic!("{} is no class", V::LAYOUT.name);
	};
	let named: Vec<(&str, u32, u32)> = listed
		.iter()
		.map(|s| (fields[s.field as usize].name, s.at, s.width))
		.collect();
	assert_eq!(named, saves, "{}'s save list", V::LAYOUT.name);
}
