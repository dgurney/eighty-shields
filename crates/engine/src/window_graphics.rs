//! The window operations on the graphics object that the engine gets from
//! jgl. The window's event sink is the interface's.

/// jgl's graphics system and surfaces, as the windows use them.
pub type WindowGraphics = civ3_jgl::graphsy::JglSystem;
pub type WindowSurface = civ3_jgl::surface::JglBuffer;
