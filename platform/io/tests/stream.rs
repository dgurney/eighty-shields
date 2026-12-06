//! The C runtime's streams (`stream`) over the game's files: Windows' text
//! mode over the host's binary files, and the opening, positions and ends
//! of the streams.

use std::fs;

use civ3_io::file::{Disposition, Error, READING, WRITING};
use civ3_io::stream::{self, Stream};
use civ3_io::vfs;

fn reading(name: &[u8], text: bool) -> Result<Stream, Error> {
	Stream::open(name, READING, Disposition::OpenExisting, false, text)
}

#[test]
fn text_and_binary_streams() {
	let root = tempfile::tempdir().unwrap();
	let root = root.path();
	let install = root.join("install/Conquests");
	let overlay = root.join("overlay/Conquests");
	fs::create_dir_all(&install).unwrap();
	fs::create_dir_all(root.join("overlay")).unwrap();
	vfs::init(root.join("install"), b"C:\\Civ3\\Conquests");
	vfs::set_overlay(root.join("overlay"));
	let mut buf = [0u8; 100];

	// Text mode: CR LF reads as LF, a CR before anything else or at the end
	// as CR, and a Ctrl-Z ends what is read, until a seek.
	fs::write(
		install.join("a.txt"),
		b"one\r\ntwo\r\rthree\rx\r\n\r\nlast\x1atail\r",
	)
	.unwrap();
	let s = reading(b"a.txt", true).unwrap();
	assert_eq!(s.read_line(&mut buf), 4);
	assert_eq!(&buf[..4], b"one\n");
	assert_eq!(s.read_line(&mut buf), 13);
	assert_eq!(&buf[..13], b"two\r\rthree\rx\n");
	assert_eq!(s.read_line(&mut buf), 1);
	assert_eq!(&buf[..1], b"\n");
	assert!(!s.eof());
	assert_eq!(s.read_line(&mut buf), 4);
	assert_eq!(&buf[..4], b"last");
	assert!(s.eof());
	assert_eq!(s.get(), None);
	assert_eq!(s.read_line(&mut buf), 0);
	// A seek ends the Ctrl-Z's end: from it on, the tail, and a CR at the
	// end.
	assert!(s.seek(25, 0) && !s.eof());
	assert_eq!(s.read(&mut buf), 0);
	assert!(s.seek(26, 0));
	assert_eq!(s.read(&mut buf), 5);
	assert_eq!(&buf[..5], b"tail\r");
	assert!(s.eof());
	// A line no longer than the count, which a CR LF counts once in.
	assert!(s.seek(0, 0));
	assert_eq!(s.read_line(&mut buf[..3]), 3);
	assert_eq!(&buf[..3], b"one");
	assert_eq!(s.read_line(&mut buf[..3]), 1);
	assert_eq!(&buf[..1], b"\n");
	assert_eq!(s.tell(), 5);
	// What unget gives back comes first, before the file's position.
	assert_eq!(s.get(), Some(b't'));
	s.unget(b't');
	assert_eq!(s.tell(), 5);
	assert_eq!(s.get(), Some(b't'));
	assert_eq!(s.get(), Some(b'w'));
	assert!(s.close());

	// Text mode across the host's buffer refills: CR LF pairs and lone CRs
	// at every offset, read a byte at a time, by lines and in blocks, with a
	// byte given back between reads.
	let mut raw = Vec::new();
	let mut want = Vec::new();
	let mut i = 0;
	while raw.len() < 70000 {
		let word = vec![b'a' + (i % 26) as u8; i % 7];
		raw.extend(&word);
		want.extend(&word);
		raw.extend(if i % 3 != 0 {
			b"\r\n".as_slice()
		} else {
			b"\r"
		});
		want.push(if i % 3 != 0 { b'\n' } else { b'\r' });
		i += 1;
	}
	fs::write(install.join("long.txt"), &raw).unwrap();
	for how in 0..3 {
		let s = reading(b"long.txt", true).unwrap();
		let mut got = Vec::new();
		let mut n = 1;
		loop {
			if how == 0 {
				let Some(b) = s.get() else { break };
				got.push(b);
				if got.len() % 5 == 0 {
					s.unget(b);
					assert_eq!(s.get(), Some(b));
				}
				continue;
			}
			let k = if how == 1 {
				s.read_line(&mut buf[..n])
			} else {
				s.read(&mut buf[..n])
			};
			if k == 0 {
				break;
			}
			got.extend(&buf[..k]);
			n = n % 97 + 1;
		}
		assert!(got == want, "text read {how}");
		assert!(s.eof());
		assert!(s.close());
	}
	// Binary bytes and blocks mixed, the position after each, and seeks
	// from the position over bytes read ahead.
	let s = reading(b"long.txt", false).unwrap();
	let mut got = Vec::new();
	let mut n: usize = 1;
	while got.len() < raw.len() {
		match n % 3 {
			0 => {
				let Some(b) = s.get() else { break };
				got.push(b);
			}
			1 => {
				let k = s.read(&mut buf[..n.min(100)]);
				got.extend(&buf[..k]);
			}
			_ => {
				let back = (n % 50).min(got.len());
				assert!(s.seek(-(back as i64), 1));
				got.truncate(got.len() - back);
			}
		}
		assert_eq!(s.tell(), got.len() as i64);
		n = n * 7 % 5003 + 1;
	}
	assert!(got == raw);
	assert!(s.close());

	// Binary mode is the file's bytes.
	let s = reading(b"A.TXT", false).unwrap();
	assert_eq!(s.read(&mut buf), 31);
	assert_eq!(&buf[..5], b"one\r\n");
	assert!(s.eof());
	assert!(s.seek(-4, 2));
	assert_eq!(s.tell(), 27);
	assert!(!s.eof());
	assert!(!s.seek(-40, 1));
	assert_eq!(s.tell(), 27);
	assert_eq!(s.size(), 31);
	// Not opened for writing.
	assert!(!s.put(b'x'));
	assert!(s.close());
	assert_eq!(reading(b"none.txt", true).err(), Some(Error::NotFound));

	// Writing in text mode makes each LF a CR LF, into the overlay.
	let s = Stream::open(b"w.txt", WRITING, Disposition::CreateEmpty, false, true).unwrap();
	assert_eq!(s.write(b"a\nb\n"), 4);
	assert!(s.put(b'\n'));
	assert!(s.close());
	assert_eq!(fs::read(overlay.join("w.txt")).unwrap(), b"a\r\nb\r\n\r\n");
	assert!(!install.join("w.txt").exists());

	// Appending, and a text stream that also reads cuts a Ctrl-Z that ends
	// the file off.
	fs::write(install.join("log.txt"), b"old\r\n\x1a").unwrap();
	let s = Stream::open(
		b"log.txt",
		READING | WRITING,
		Disposition::OpenOrCreate,
		true,
		true,
	)
	.unwrap();
	assert_eq!(s.write(b"new\n"), 4);
	assert!(s.close());
	assert_eq!(
		fs::read(overlay.join("log.txt")).unwrap(),
		b"old\r\nnew\r\n"
	);
	assert_eq!(fs::read(install.join("log.txt")).unwrap(), b"old\r\n\x1a");
	// A binary one keeps it.
	fs::write(install.join("log.bin"), b"old\x1a").unwrap();
	let s = Stream::open(b"log.bin", WRITING, Disposition::OpenOrCreate, true, false).unwrap();
	assert!(s.put(b'!'));
	// flush_all writes what a stream holds, without closing it.
	assert!(stream::flush_all());
	assert_eq!(fs::read(overlay.join("log.bin")).unwrap(), b"old\x1a!");
	assert!(s.close());
}
