use std::fs;
use std::io::{self, Read};
use std::os::fd::AsFd;
use std::os::unix::fs::FileTypeExt;
use std::os::unix::net::{SocketAddr, UnixListener, UnixStream};
use std::path::{Path, PathBuf};

use civ3_core::log::{Level, log};
use rustix::event::{PollFd, PollFlags, Timespec, poll};
use rustix::io::Errno;
use rustix::net::{SendFlags, send};

use crate::script::{self, Command, Key, Origin, Step};

pub(crate) struct Control {
	path: PathBuf,
	listener: UnixListener,
	client: Option<UnixStream>,
	input: Vec<u8>,
}

impl Control {
	pub fn bind(path: &Path) -> Result<Self, String> {
		let name = path.display();
		let addr = SocketAddr::from_pathname(path)
			.map_err(|_| format!("CIV3R_CONTROL: the path {name} is too long for a socket"))?;
		if let Ok(metadata) = fs::symlink_metadata(path) {
			if !metadata.file_type().is_socket() {
				return Err(format!("CIV3R_CONTROL: {name} exists and is not a socket"));
			}
			let _ = fs::remove_file(path);
		}
		let listener = UnixListener::bind_addr(&addr)
			.map_err(|error| format!("CIV3R_CONTROL: cannot listen on {name}: {error}"))?;
		let control = Self {
			path: path.to_owned(),
			listener,
			client: None,
			input: Vec::new(),
		};
		control
			.listener
			.set_nonblocking(true)
			.map_err(|error| format!("CIV3R_CONTROL: cannot listen on {name}: {error}"))?;
		log(
			Level::Info,
			format_args!("CIV3R_CONTROL: listening on {name}"),
		);
		Ok(control)
	}

	fn disconnect(&mut self) {
		self.client = None;
		self.input.clear();
	}

	fn read_lines(&mut self) -> Vec<String> {
		if self.client.is_none() {
			let Ok((client, _)) = self.listener.accept() else {
				return Vec::new();
			};
			if client.set_nonblocking(true).is_err() {
				return Vec::new();
			}
			#[cfg(target_vendor = "apple")]
			if rustix::net::sockopt::set_socket_nosigpipe(&client, true).is_err() {
				return Vec::new();
			}
			self.client = Some(client);
			log(Level::Info, format_args!("CIV3R_CONTROL: client connected"));
		}
		let client = self.client.as_mut().unwrap();
		let mut buffer = [0; 4096];
		loop {
			match client.read(&mut buffer) {
				Ok(n) if n != 0 => self.input.extend_from_slice(&buffer[..n]),
				Err(e) if e.kind() == io::ErrorKind::Interrupted => continue,
				Err(e) if e.kind() == io::ErrorKind::WouldBlock => break,
				_ => {
					log(
						Level::Info,
						format_args!("CIV3R_CONTROL: client disconnected"),
					);
					self.disconnect();
					return Vec::new();
				}
			}
		}
		let Some(end) = self.input.iter().rposition(|&b| b == b'\n') else {
			return Vec::new();
		};
		let remaining = self.input.split_off(end + 1);
		let lines = std::mem::replace(&mut self.input, remaining);
		lines[..end]
			.split(|&b| b == b'\n')
			.map(|line| String::from_utf8_lossy(line).into_owned())
			.collect()
	}

	pub fn read_steps(
		&mut self,
		resolve: impl Fn(&str) -> Option<Key>,
		mut cancel: impl FnMut() -> bool,
	) -> Vec<Step> {
		let mut steps = Vec::new();
		for line in self.read_lines() {
			match script::control_step(&line, Origin::Control, &resolve) {
				None => (),
				Some(Err(err)) => self.answer(&format!("error: {err}")),
				Some(Ok(step)) if step.command == Command::Cancel => {
					self.answer(if cancel() {
						"ok"
					} else {
						"ok nothing to cancel"
					});
				}
				Some(Ok(step)) => steps.push(step),
			}
			if self.client.is_none() {
				break;
			}
		}
		steps
	}

	pub fn answer(&mut self, text: &str) {
		let Some(client) = &self.client else {
			return;
		};
		// The standard library writes Unix streams without suppressing SIGPIPE
		// on Linux.
		#[cfg(not(target_vendor = "apple"))]
		let flags = SendFlags::NOSIGNAL;
		#[cfg(target_vendor = "apple")]
		let flags = SendFlags::empty();
		let line = format!("{text}\n");
		let mut unwritten = line.as_bytes();
		while !unwritten.is_empty() {
			match send(client, unwritten, flags) {
				Ok(n) if n != 0 => unwritten = &unwritten[n..],
				Err(Errno::INTR) => continue,
				Err(Errno::AGAIN) => {
					let _ = poll(
						&mut [PollFd::new(client, PollFlags::OUT)],
						Some(&Timespec {
							tv_sec: 1,
							tv_nsec: 0,
						}),
					);
				}
				_ => {
					log(
						Level::Warn,
						format_args!("CIV3R_CONTROL: the client went away"),
					);
					self.disconnect();
					return;
				}
			}
		}
	}

	pub fn wait_readable(&self) {
		let fd = self
			.client
			.as_ref()
			.map_or_else(|| self.listener.as_fd(), AsFd::as_fd);
		let _ = poll(
			&mut [PollFd::from_borrowed_fd(fd, PollFlags::IN)],
			Some(&Timespec {
				tv_sec: 0,
				tv_nsec: 50_000_000,
			}),
		);
	}
}

impl Drop for Control {
	fn drop(&mut self) {
		let _ = fs::remove_file(&self.path);
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use std::io::{BufRead, BufReader, Write};
	use std::time::Duration;

	use crate::{screen::Frame, script::Wait, wait::RunningWait};

	#[test]
	fn disconnect_while_answering_releases_the_client() {
		let dir = tempfile::tempdir().unwrap();
		let path = dir.path().join("ctl");
		let mut server = Control::bind(&path).unwrap();
		let mut client = UnixStream::connect(&path).unwrap();
		client.write_all(b"state\n").unwrap();
		assert_eq!(server.read_steps(|_| None, || false).len(), 1);
		drop(client);
		server.answer("ok");
		assert!(server.client.is_none());

		let mut client = UnixStream::connect(&path).unwrap();
		client.write_all(b"state\n").unwrap();
		assert_eq!(server.read_steps(|_| None, || false).len(), 1);
	}

	#[test]
	fn protocol_handles_partial_lines_cancel_and_reconnect() {
		let dir = tempfile::tempdir().unwrap();
		let path = dir.path().join("ctl");
		let mut server = Control::bind(&path).unwrap();
		let client = UnixStream::connect(&path).unwrap();
		client
			.set_read_timeout(Some(Duration::from_secs(2)))
			.unwrap();
		let mut client = BufReader::new(client);
		let mut wait = RunningWait::new(Wait::Idle(1_000), 500, Frame::default());
		client
			.get_mut()
			.write_all(b"# comment\n\nwait nope\ncancel\ncancel\nsta")
			.unwrap();
		server.wait_readable();
		assert!(
			server
				.read_steps(|_| None, || wait.cancel(2_501))
				.is_empty()
		);
		let mut response = Vec::new();
		for _ in 0..3 {
			client.read_until(b'\n', &mut response).unwrap();
		}
		assert_eq!(response, b"error: usage: wait <ms> | idle [timeout] | change [timeout] | stable [ms [timeout]]\nok\nok nothing to cancel\n");
		assert_eq!(wait.next_due_us(), 3_500);
		client.get_mut().write_all(b"te\npartial").unwrap();
		let steps = server.read_steps(|_| None, || unreachable!());
		assert_eq!(steps.len(), 1);
		assert_eq!(steps[0].origin, Origin::Control);
		assert_eq!(steps[0].command, Command::State);
		server.answer("ok t=0 busy 0ms, cursor arrow");
		let mut line = String::new();
		client.read_line(&mut line).unwrap();
		assert_eq!(line, "ok t=0 busy 0ms, cursor arrow\n");
		drop(client);
		assert!(server.read_steps(|_| None, || unreachable!()).is_empty());
		let mut client = UnixStream::connect(&path).unwrap();
		client.write_all(b"quit\n").unwrap();
		let steps = server.read_steps(|_| None, || unreachable!());
		assert_eq!(steps.len(), 1);
		assert_eq!(steps[0].command, Command::Quit);
		drop(server);
		assert!(!path.exists());
	}

	#[test]
	fn stale_sockets_are_replaced_and_other_paths_are_kept() {
		let dir = tempfile::tempdir().unwrap();
		let path = dir.path().join("ctl");
		fs::write(&path, "keep me").unwrap();
		let error = Control::bind(&path).err().unwrap();
		assert!(error.ends_with("exists and is not a socket"));
		assert_eq!(fs::read(&path).unwrap(), b"keep me");
		fs::remove_file(&path).unwrap();
		drop(UnixListener::bind(&path).unwrap());
		let replacement = Control::bind(&path).unwrap();
		assert!(UnixStream::connect(&path).is_ok());
		drop(replacement);
		assert!(!path.exists());
	}
}
