//! The Remaster Settings popup (`screens::remaster_settings`), which edits
//! the player-facing remaster settings (a new game's starting rates,
//! Fullscreen, Scale, SkipIntro, MenuMusic, EdgeScroll) in eightyshields.ini
//! and conquests.ini's WindowsFileBox using the game's own controls, without
//! the boxes the host can't honour. New code with no original address; it
//! never touches the game's rules or random numbers.

pub use crate::screens::remaster_settings::remaster_settings_show;
