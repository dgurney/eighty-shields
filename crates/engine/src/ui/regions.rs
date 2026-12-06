//! Hit testing and tooltips over the engine's hit regions, which
//! `ui::map::regions` defines. Showing and hiding a tooltip and the hover
//! timer's method are the interface's.

pub use crate::ui::map::regions::{
	rect_contains, region_entry_clear, region_entry_delete, region_map_add, region_map_at,
	region_map_at_rect, region_map_clear, region_map_grow, region_map_hover, region_map_initialize,
	region_map_reset, table_delete,
};
