//! The engine's fonts' start and end, the text reader's thunks and globals,
//! the text indexes and buffer, and the text helpers, defined in the `text`
//! modules. Scanning a text's markup is the interface's
//! (`civ3_ui::engine::text::text_alignment`); the labels' load and free are
//! the rules'.

pub mod fonts;
pub mod text_fields;
pub mod text_helpers;
pub mod text_list;
pub mod text_sprites_load;

pub use fonts::{
	font_global_construct, font_global_destruct, font_global_initialize, font_global_register,
	fonts_initialize, fonts_shutdown,
};
pub use text_fields::{
	prefs_value_init, prefs_value2_init, script_keyword, text_buffer_construct,
	text_buffer_destruct, text_buffer_filled, text_buffer_init, text_buffer_register,
	text_index_find, text_indexes_construct, text_indexes_destruct, text_indexes_init,
	text_indexes_register, text_read_bits, text_read_field, text_read_field_pooled,
	text_read_line_pooled, text_read_number, text_reader_global_construct,
	text_reader_global_destruct, text_reader_global_init, text_reader_global_register,
};
pub use text_helpers::{sort_by_values, text_change_case, text_spread};
pub use text_sprites_load::{text_sprites_load, text_sprites_release};
