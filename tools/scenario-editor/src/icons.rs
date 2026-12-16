use gpui::{Svg, prelude::*, px, rgb, svg};

pub fn icon(id: &str, size: f32, color: u32) -> Svg {
	let path = match id {
		"minus" => "M5 12H19",
		"plus" => "M5 12H19M12 5V19",
		"panel" => "M3 4H21V20H3ZM15 4V20M18 8H18.1M18 11H18.1M18 14H18.1",
		"eye" => "M2 12Q12 -3 22 12Q12 27 2 12Z M15 12A3 3 0 1 1 9 12A3 3 0 1 1 15 12Z",
		"hidden" => "M3 3L21 21M9 5Q17 4 22 12L19 16M5 8L2 12Q8 21 16 18",
		"minimize" => "M5 19H19",
		"maximize" => "M5 5H19V19H5Z",
		"cross" => "M5 5L19 19M5 19L19 5",
		"star" => {
			"M12 2L15.1 8.5L22.2 9.5L17 14.5L18.3 21.5L12 18.1L5.7 21.5L7 14.5L1.8 9.5L8.9 8.5Z"
		}
		"down" => "M6 9L12 15L18 9",
		"left" => "M15 6L9 12L15 18",
		"right" => "M9 6L15 12L9 18",
		"check" => "M4 12L10 18L20 6",
		"target" => "M20 12A8 8 0 1 1 4 12A8 8 0 1 1 20 12M2 12H7M17 12H22M12 2V7M12 17V22",
		_ => unreachable!(),
	};
	let fill = if id == "star" { "white" } else { "none" };
	svg().data(format!(r#"<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24"><path d="{path}" fill="{fill}" stroke="white" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round"/></svg>"#).as_bytes()).size(px(size)).text_color(rgb(color)).flex_none()
}
