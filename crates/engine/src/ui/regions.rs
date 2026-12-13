//! Hit testing and tooltips over the engine's hit regions, which
//! `ui::map::regions` defines. Showing and hiding a tooltip and the hover
//! timer's method are the interface's.

pub use crate::ui::map::regions::{
	hot_spot_clear, rect_contains, spot_add, spot_check, spot_increase_spots, spot_init,
	spot_on_move, spot_reset, spot_shutdown, table_delete,
};
