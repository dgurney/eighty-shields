#![deny(unsafe_code)]
//! Scripted and interactive input, screenshots and waits for automated
//! testing (CIV3R_SCRIPT, CIV3R_CONTROL) and for agents' MCP calls, run by
//! the window's pump, and the Linux prefix snapshots of the golden master's
//! replays.

#[cfg(unix)]
mod control;
#[cfg(not(test))]
mod engine;
#[cfg(feature = "mcp")]
mod mcp;
#[cfg(all(target_os = "linux", not(test)))]
#[allow(unsafe_code)]
mod prefix;
mod screen;
mod script;
mod sites;
mod wait;

#[cfg(not(test))]
pub use engine::{charged, discard_steps, init, load_script};
pub use sites::WaitSite;
