//! Sends steps to a running game's CIV3R_CONTROL socket and prints the answers. Each
//! step's answer is printed as it arrives ("ok [result]" or "error: <message>"). A step
//! that takes longer than the timeout (wall-clock seconds) is cancelled: a wait then
//! fails with the game's state. After a failed or cancelled step the remaining ones are
//! not sent. If the game does not answer at all (it hangs without pumping messages),
//! this gives up.
//!
//! Exit code: 0 if every step succeeded, 1 if one failed or was cancelled, 2 if the game
//! did not answer or went away. It waits for the socket to appear, so it can be started
//! right after the game.

use std::io::{BufRead, Read, Write};
use std::os::unix::net::UnixStream;
use std::time::{Duration, Instant};

// How long the game gets to answer a cancel before it counts as hung.
const CANCEL_GRACE: f64 = 30.0;

pub(crate) struct Lines {
    pub(crate) sock: UnixStream,
    pub(crate) buf: Vec<u8>,
}

pub(crate) enum Read1 {
    Line(String),
    Timeout,
    Closed,
}

impl Lines {
    pub(crate) fn read(&mut self, timeout: f64) -> Read1 {
        let deadline = Instant::now() + Duration::from_secs_f64(timeout);
        loop {
            if let Some(k) = self.buf.iter().position(|b| *b == b'\n') {
                let line = String::from_utf8_lossy(&self.buf[..k]).into_owned();
                self.buf.drain(..=k);
                return Read1::Line(line);
            }
            let left = deadline.saturating_duration_since(Instant::now());
            if left.is_zero() {
                return Read1::Timeout;
            }
            self.sock.set_read_timeout(Some(left)).expect("a timeout that isn't zero");
            let mut chunk = [0u8; 4096];
            match self.sock.read(&mut chunk) {
                Ok(0) => return Read1::Closed,
                Ok(n) => self.buf.extend_from_slice(&chunk[..n]),
                Err(e) if matches!(e.kind(), std::io::ErrorKind::WouldBlock | std::io::ErrorKind::TimedOut) => return Read1::Timeout,
                Err(_) => return Read1::Closed,
            }
        }
    }
}

pub(crate) fn connect(path: &str, timeout: f64) -> std::io::Result<UnixStream> {
    let deadline = Instant::now() + Duration::from_secs_f64(timeout);
    loop {
        match UnixStream::connect(path) {
            Ok(s) => return Ok(s),
            Err(e) if Instant::now() > deadline => return Err(e),
            Err(_) => std::thread::sleep(Duration::from_millis(100)),
        }
    }
}

pub const USAGE: &str = "usage: civ3-golden control [-s SOCKET] [-t SECONDS] [--connect-timeout SECONDS] [step...]
  The socket defaults to $CIV3R_CONTROL, the step's time limit to 300 s, the wait for the socket to 30 s. Steps are read from standard input, one per line, if none is given.";

pub fn main(argv: &[String]) -> i32 {
    let mut socket = std::env::var("CIV3R_CONTROL").ok();
    let (mut timeout, mut connect_timeout) = (300.0, 30.0);
    let mut steps: Vec<String> = Vec::new();
    let mut k = 0;
    while k < argv.len() {
        let a = &argv[k];
        let mut value = || {
            k += 1;
            argv.get(k).cloned().unwrap_or_else(|| {
                eprintln!("{a} needs a value");
                std::process::exit(2)
            })
        };
        match a.as_str() {
            "-s" | "--socket" => socket = Some(value()),
            "-t" | "--timeout" => timeout = value().parse().unwrap_or(300.0),
            "--connect-timeout" => connect_timeout = value().parse().unwrap_or(30.0),
            "-h" | "--help" => {
                println!("{USAGE}");
                return 0;
            }
            _ => steps.push(a.clone()),
        }
        k += 1;
    }
    let Some(socket) = socket else {
        eprintln!("no socket: pass -s or set CIV3R_CONTROL");
        return 2;
    };
    if steps.is_empty() {
        steps = std::io::stdin().lock().lines().map_while(Result::ok).collect();
    }
    let steps: Vec<&str> = steps.iter().map(|s| s.trim()).filter(|s| !s.is_empty() && !s.starts_with('#')).collect();
    let sock = match connect(&socket, connect_timeout) {
        Ok(s) => s,
        Err(e) => {
            eprintln!("{socket}: {e}");
            return 2;
        }
    };
    let mut writer = sock.try_clone().expect("the socket's other end");
    let mut lines = Lines { sock, buf: Vec::new() };
    for step in steps {
        if writer.write_all(format!("{step}\n").as_bytes()).is_err() {
            eprintln!("{step}: the game closed the connection");
            return 2;
        }
        match lines.read(timeout) {
            Read1::Timeout => {
                eprintln!("{step}: no answer after {timeout} s, cancelling");
                let _ = writer.write_all(b"cancel\n");
                // Two answers: the cancel's and the step's, in either order.
                for _ in 0..2 {
                    let Read1::Line(answer) = lines.read(CANCEL_GRACE) else {
                        eprintln!("{step}: the game does not answer; it hangs");
                        return 2;
                    };
                    println!("{answer}");
                }
                return 1;
            }
            Read1::Closed => {
                if step == "quit" {
                    return 0;
                }
                eprintln!("{step}: the game closed the connection");
                return 2;
            }
            Read1::Line(answer) => {
                println!("{answer}");
                if answer.starts_with("error") {
                    return 1;
                }
            }
        }
    }
    0
}
