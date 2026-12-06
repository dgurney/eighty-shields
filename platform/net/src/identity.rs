//! The build's identity that peers compare, what a player is told where two
//! builds differ, and the session's options from the environment.

use std::env;

use civ3_core::log::{Level, log};

use crate::discovery::PORTS;
use crate::wire::{PROTOCOL, comparable_key};
use crate::{BuildIdentity, Options, Status};

const UNCOMPARED_ADVICE: &str = "\nTo play anyway, both players set AllowUncomparedBuilds=1 in the [Network] section of civ3remaster.ini. If the builds differ, the game can go out of step between the two machines.";

// Whether the key names a source tree, so that two builds can be compared.
pub fn comparable(key: &[u8]) -> bool {
	comparable_key(key)
}

// The build's identity: the protocol's version and the inputs key of the
// source tree it was built from. A build whose key could not be taken has the
// key "unknown": two such builds can't be told apart, so a host refuses one
// unless both players allow it. CIV3R_NET_BUILD_KEY, a test aid, puts another
// inputs key in its place.
pub fn identity() -> BuildIdentity {
	let key = env::var_os("CIV3R_NET_BUILD_KEY")
		.filter(|key| !key.is_empty())
		.map_or_else(
			|| civ3_core::version::stamp().inputs_key.as_bytes().to_vec(),
			|key| key.as_encoded_bytes().to_vec(),
		);
	BuildIdentity {
		protocol: PROTOCOL,
		key,
	}
}

// What differs between this build's identity, `mine`, and `other`'s, in
// plain words, a line each, for a player; empty where they are the same.
pub fn identity_differences(
	mine: &BuildIdentity,
	other: &BuildIdentity,
	other_is_host: bool,
) -> String {
	let whose = if other_is_host {
		"The host's"
	} else {
		"The other player's"
	};
	let mut out = String::new();
	if other.protocol != mine.protocol {
		out += &format!(
			"{whose} build speaks version {} of the network protocol, this one version {}.\n",
			other.protocol, mine.protocol
		);
	}
	let (theirs, ours) = (comparable(&other.key), comparable(&mine.key));
	if other.key != mine.key || !ours {
		if theirs && ours {
			out += &format!(
				"{whose} build was made from other source code (inputs key {}; this one's is {}).\n",
				String::from_utf8_lossy(&other.key),
				String::from_utf8_lossy(&mine.key)
			);
		} else {
			out += &format!(
				"{whose} build {} the source code it was made from, and this one {}, so they can't be compared (the inputs key is taken with bash and git as the build is made).\n",
				if theirs { "knows" } else { "doesn't know" },
				if ours { "does" } else { "doesn't" }
			);
		}
	}
	out
}

// A refusal for another build, told to the player: logged, and shown in a
// box where a player is there to see it. The message, for the caller's
// records.
pub(crate) fn warn_refused(
	options: &Options,
	other: &BuildIdentity,
	result: Status,
	other_is_host: bool,
) -> String {
	let why = identity_differences(&options.build, other, other_is_host);
	let (title, message) = if result == Status::UncomparedBuild {
		let who = if other_is_host {
			"This game's host turned this player away: "
		} else {
			"A player tried to join this game and was turned away: "
		};
		(
			"Civ3 Remaster: builds that can't be compared",
			format!(
				"{who}neither build knows the source code it was made from, so they may be different builds.\n\n{why}{UNCOMPARED_ADVICE}"
			),
		)
	} else {
		let who = if other_is_host {
			"This game's host runs another build of Civ3 Remaster, so this one can't join it.\n\n"
		} else {
			"A player with another build of Civ3 Remaster tried to join this game and was turned away.\n\n"
		};
		(
			"Civ3 Remaster: another build",
			format!(
				"{who}{why}\nBoth players need the same build, made from the same source code."
			),
		)
	};
	log(Level::Warn, format_args!("net: {title}: {message}"));
	let headless = env::var_os("CIV3R_HEADLESS").is_some_and(|v| !v.is_empty() && v != "0");
	if !options.gated && !headless {
		civ3_core::process::alert(title, &message);
	}
	message
}

fn number(key: &str) -> Option<u64> {
	let value = env::var(key).ok().filter(|value| !value.is_empty())?;
	// strtoul's reading: the digits after any white space and plus sign, 0
	// for none, the largest number for too many.
	let value = value.trim_start();
	let value = value.strip_prefix('+').unwrap_or(value);
	let digits: String = value.chars().take_while(char::is_ascii_digit).collect();
	Some(if digits.is_empty() {
		0
	} else {
		digits.parse().unwrap_or(u64::MAX)
	})
}

// The process's session's options: CIV3R_NET_PORT, CIV3R_NET_LAN and
// CIV3R_NET_TIMEOUT_MS, gated in deterministic mode, with the build's
// identity and the settings' AllowUncomparedBuilds.
pub fn options_from_environment(allow_uncompared: bool) -> Options {
	let mut options = Options {
		base: 2302,
		gated: civ3_core::clock::deterministic(),
		allow: allow_uncompared,
		build: identity(),
		..Options::default()
	};
	if let Some(port) = number("CIV3R_NET_PORT")
		&& port > 0
		&& port <= u64::from(65536 - u32::from(PORTS))
	{
		options.base = port as u16;
	}
	if let Some(dir) = env::var_os("CIV3R_NET_LAN").filter(|dir| !dir.is_empty()) {
		options.lan_dir = dir.as_encoded_bytes().to_vec();
	}
	if let Some(ms) = number("CIV3R_NET_TIMEOUT_MS") {
		options.timeout_ms = ms as u32;
	}
	options
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn differences_name_what_differs() {
		let mine = BuildIdentity {
			protocol: 4,
			key: b"abcd".to_vec(),
		};
		assert_eq!(identity_differences(&mine, &mine, true), "");
		let other = BuildIdentity {
			protocol: 3,
			key: b"unknown".to_vec(),
		};
		assert_eq!(
			identity_differences(&mine, &other, true),
			"The host's build speaks version 3 of the network protocol, this one version 4.\n\
			 The host's build doesn't know the source code it was made from, and this one does, so they can't be compared (the inputs key is taken with bash and git as the build is made).\n"
		);
	}
}
