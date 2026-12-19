//! Read the original labels without moving a control's cursor or
//! changing the selection. The game stores these as Windows-1252.
use civ3_engine::state::EngineState;
use civ3_engine::ui::name_list::NameList;

pub(crate) fn text(bytes: &[u8]) -> String {
	civ3_io::cp1252::to_utf8(civ3_base::text::until_nul(bytes))
}

/// A name list's lines in order with their tags (a list's row's height in
/// lines), read from its first node rather than by its cursor, which the
/// game's own walks move.
pub(crate) fn rows(es: &EngineState, list: &NameList) -> Vec<(String, i32)> {
	let mut lines = Vec::new();
	let mut at = list.list.first;
	for _ in 0..list.list.count.max(0) {
		let Some(node) = at.and_then(|node| es.name_nodes.get(node)) else {
			break;
		};
		if let Some(item) = node.item.and_then(|item| es.name_items.get(item))
			&& let Some(name) = item.name.as_deref()
		{
			lines.push((text(name), item.tag as i32));
		}
		at = node.next;
	}
	lines
}

/// A label or tip without the game's text markup: `^` breaks a line, and a
/// doubled bracket stands for one.
pub(crate) fn plain(label: &str) -> String {
	label
		.replace('^', " ")
		.replace("[[", "[")
		.replace("]]", "]")
}
