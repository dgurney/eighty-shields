#![forbid(unsafe_code)]
//! The game executable's runs, one test per case so that libtest runs them
//! side by side: its launcher (`launch`), closing its window on each screen
//! (`window_close`), its screens after a change of resolution against runs
//! started at that size (`window_resize`), the Remaster Settings popup
//! (`remaster_settings`), a hotseat game's starting rates (`start_rates`),
//! the phone controls (`phone`), and the MCP server (`mcp`). The tests skip without CIV3_GAME or
//! CIV3_DIR.

mod launch;
mod map_navigation;
mod mcp;
mod phone;
mod remaster_settings;
mod start_rates;
mod window_close;
mod window_resize;

#[track_caller]
fn expect_in(text: &str, needle: &str) {
	assert!(text.contains(needle), "expected {needle:?} in:\n{text}");
}

#[track_caller]
fn expect_not_in(text: &str, needle: &str) {
	assert!(
		!text.contains(needle),
		"did not expect {needle:?} in:\n{text}"
	);
}
