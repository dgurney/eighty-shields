//! The remaster's settings file (`config`): the defaults written on the
//! first run, values read back, the window's size and the in-game popup's
//! settings kept in it, and invalid starting rates reset.

use std::fs;

use civ3_io::config::{self, EdgeScroll, MenuMusic, PresentMode, RemasterSettings};

#[test]
fn settings_written_read_and_kept() {
	let root = tempfile::tempdir().unwrap();
	let path = root.path().join("eightyshields.ini");
	let contents = || fs::read_to_string(&path).unwrap();

	// The first run writes the defaults.
	assert!(config::load_settings(path.clone()));
	assert!(path.exists());
	assert!(contents().contains("\nSkipIntro=0\n"));
	assert!(contents().contains("\nMuteOnFocusLoss=0\n"));
	assert!(contents().contains("\nSaveMessages=0\n"));
	assert!(contents().contains("\nMenuMusic=conquests\n"));
	assert!(contents().contains("\nEdgeScroll=always\n"));

	// A file with some values changed and custom comments.
	fs::write(
		&path,
		"; my custom header\n[General]\nSkipIntro=1\n[Display]\n; keep this note\nFullscreen=0\nScale=1.5\n\
		 [Presentation]\nPresentMode=immediate\n\
		 [MCP]\nPort=7304\n[Window]\nWidth=1600\nHeight=900\n",
	)
	.unwrap();
	assert!(config::load_settings(path.clone()));
	let c = config::current();
	assert_eq!((c.window_width, c.window_height), (1600, 900));
	assert_eq!(c.scale, 1.5);
	assert_eq!(c.present_mode, PresentMode::Immediate);
	assert!(c.skip_intro);
	assert!(!c.mute_on_focus_loss);
	assert!(!c.save_messages);
	assert_eq!(c.mcp_port, 7304);
	assert_eq!(fs::read_dir(root.path()).unwrap().count(), 1);
	let text = contents();

	// The size kept takes the file as it is now, not as it was loaded.
	fs::write(&path, text.replace("\nPort=7304\n", "\nPort=7305\n")).unwrap();
	assert!(config::keep_window_size(1280, 800));
	let c = config::current();
	assert_eq!((c.window_width, c.window_height), (1280, 800));
	let saved = contents();
	assert!(saved.contains("; my custom header\n"));
	assert!(saved.contains("; keep this note\n"));
	assert!(saved.contains("\nWidth=1280\nHeight=800\n"));
	assert!(saved.contains("\nPort=7305\n"));

	// The popup's settings change those in force and update the file in place,
	// keeping the hand's edits and comments.
	fs::write(&path, saved.replace("\nPort=7305\n", "\nPort=7306\n")).unwrap();
	assert!(config::save_remaster(RemasterSettings {
		fullscreen: true,
		scale: 2.0,
		skip_intro: false,
		mute_on_focus_loss: true,
		save_messages: true,
		menu_music: MenuMusic::Civ3,
		edge_scroll: EdgeScroll::Fullscreen,
		start_science: 70,
		start_luxury: 30,
	}));
	let c = config::current();
	assert!(c.fullscreen);
	assert_eq!(c.scale, 2.0);
	assert!(!c.skip_intro);
	assert!(c.mute_on_focus_loss);
	assert!(c.save_messages);
	assert_eq!(c.menu_music, MenuMusic::Civ3);
	assert_eq!(c.edge_scroll, EdgeScroll::Fullscreen);
	assert_eq!((c.start_science, c.start_luxury), (70, 30));
	let updated = contents();
	for line in [
		"; my custom header\n",
		"; keep this note\n",
		"\nFullscreen=1\n",
		"\nScale=2\n",
		"\nSkipIntro=0\n",
		"\nMuteOnFocusLoss=1\n",
		"\nSaveMessages=1\n",
		"\nMenuMusic=civ3\n",
		"\nEdgeScroll=fullscreen\n",
		"\nScience=70\nLuxuries=30\n",
		"\nPort=7306\n",
	] {
		assert!(updated.contains(line), "{line:?} in {updated}");
	}

	// Invalid starting rates load as the defaults, and the file is updated
	// in place with them.
	fs::write(&path, "; user note\n[NewGame]\nScience=80\nLuxuries=30\n").unwrap();
	assert!(config::load_settings(path.clone()));
	let c = config::current();
	assert_eq!((c.start_science, c.start_luxury), (50, 0));
	let reset = contents();
	assert!(reset.contains("; user note\n"));
	assert!(reset.contains("\nScience=50\nLuxuries=0\n"));

	// Unknown keys and sections are ignored on load and kept intact on save.
	fs::write(
		&path,
		"[General]\nSkipIntro=1\nMuteOnFocusLoss=off\nSaveMessages=off\nFutureFlag=1\n[FutureSection]\nOption=42\n[Window]\nWidth=1024\nHeight=768\n",
	)
	.unwrap();
	assert!(config::load_settings(path.clone()));
	let c = config::current();
	assert!(c.skip_intro);
	assert!(!c.mute_on_focus_loss);
	assert!(!c.save_messages);
	assert_eq!((c.window_width, c.window_height), (1024, 768));
	assert!(config::keep_window_size(1280, 800));
	let preserved = contents();
	assert!(preserved.contains("\nFutureFlag=1\n"));
	assert!(preserved.contains("\n[FutureSection]\nOption=42\n"));
	assert!(preserved.contains("\nWidth=1280\nHeight=800\n"));

	// An unchanged size leaves the file alone.
	fs::write(&path, "[Window]\nWidth=1280\nHeight=800\n").unwrap();
	assert!(!config::keep_window_size(1280, 800));
	assert_eq!(contents(), "[Window]\nWidth=1280\nHeight=800\n");
}
