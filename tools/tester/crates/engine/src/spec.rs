//! Reads the specs that the state generators stream.

use std::io::BufRead;

#[derive(Default, Clone)]
pub struct State {
    pub seed: u64,
    pub regs: [u32; 8],
    pub eflags: u32,
    pub x87: bool,
    pub cw: u16,
    pub sw: u16,
    pub tag: u16,
    pub st: [u64; 8],
    pub writes: Vec<(u32, Vec<u8>)>,
    pub files: Vec<(u32, String)>,
    pub zeros: Vec<(u32, u32)>,
}

#[derive(Default, Clone)]
pub struct Head {
    pub id: u32,
    pub entry: u32,
    pub opts: u32,
    pub first: u64,
    pub max_blocks: u64,
    pub dead: Option<(u32, u32, bool)>,
    pub ret_slot: Option<(u32, u32)>,
    pub lines: Vec<String>,
}

pub enum Item {
    Layout(String),
    Image(u32, String),
    Test(Head),
    State(State),
    Reserve,
    End,
}

pub struct Reader<R: BufRead> {
    r: R,
    head: Option<Head>,
    state: Option<State>,
    pending: Vec<Item>,
    line: Vec<u8>,
}

fn hex64(s: &str) -> u64 {
    u64::from_str_radix(s, 16).unwrap_or_else(|_| panic!("spec: not hexadecimal: {s}"))
}

fn hex32(s: &str) -> u32 {
    hex64(s) as u32
}

impl<R: BufRead> Reader<R> {
    pub fn new(r: R) -> Self {
        Self { r, head: None, state: None, pending: Vec::new(), line: Vec::new() }
    }

    fn flush_head(&mut self) {
        if let Some(h) = self.head.take() {
            self.pending.insert(0, Item::Test(h));
        }
    }

    /// The next item, each state whole.
    pub fn next(&mut self) -> Option<Item> {
        loop {
            if let Some(item) = self.pending.pop() {
                return Some(item);
            }
            self.line.clear();
            if self.r.read_until(b'\n', &mut self.line).ok()? == 0 {
                return self.state.take().map(Item::State);
            }
            let text = String::from_utf8_lossy(&self.line[..self.line.len() - 1]).into_owned();
            let mut f = text.split(' ');
            let tag = f.next().unwrap();
            match tag {
                "L" => return Some(Item::Layout(text)),
                "R" => {
                    let a = hex32(f.next().unwrap());
                    return Some(Item::Image(a, f.next().unwrap().to_owned()));
                }
                "T" => {
                    let v: Vec<&str> = f.collect();
                    self.head = Some(Head {
                        id: hex32(v[0]),
                        entry: hex32(v[1]),
                        opts: hex32(v[2]),
                        first: v.get(3).map_or(0, |s| hex64(s)),
                        max_blocks: 2_000_000,
                        ..Default::default()
                    });
                }
                "S" => {
                    self.flush_head();
                    let done = self.state.take();
                    let v: Vec<&str> = f.collect();
                    let mut s = State { seed: hex64(v[0]), cw: 0x27F, tag: 0xFFFF, eflags: hex32(v[9]), ..Default::default() };
                    for k in 0..8 {
                        s.regs[k] = hex32(v[1 + k]);
                    }
                    self.state = Some(s);
                    if let Some(d) = done {
                        return Some(Item::State(d));
                    }
                }
                "X" => {
                    let s = self.state.as_mut().unwrap();
                    let v: Vec<&str> = f.collect();
                    s.x87 = true;
                    s.cw = hex32(v[0]) as u16;
                    s.sw = hex32(v[1]) as u16;
                    s.tag = hex32(v[2]) as u16;
                    for k in 0..8 {
                        s.st[k] = hex64(v[3 + k]);
                    }
                }
                "W" => {
                    let a = hex32(f.next().unwrap());
                    let n = hex64(f.next().unwrap()) as usize;
                    let mut b = vec![0; n];
                    self.r.read_exact(&mut b).unwrap();
                    self.state.as_mut().unwrap().writes.push((a, b));
                }
                "F" => {
                    let a = hex32(f.next().unwrap());
                    self.state.as_mut().unwrap().files.push((a, f.next().unwrap().to_owned()));
                }
                "0" => {
                    let a = hex32(f.next().unwrap());
                    let n = hex32(f.next().unwrap());
                    self.state.as_mut().unwrap().zeros.push((a, n));
                }
                "V" => {
                    self.flush_head();
                    if let Some(d) = self.state.take() {
                        self.pending.push(Item::Reserve);
                        return Some(Item::State(d));
                    }
                    return Some(Item::Reserve);
                }
                "E" => {
                    self.flush_head();
                    if let Some(d) = self.state.take() {
                        self.pending.push(Item::End);
                        return Some(Item::State(d));
                    }
                    return Some(Item::End);
                }
                "M" => {
                    let h = self.head.as_mut().unwrap();
                    h.max_blocks = hex64(f.next().unwrap());
                    h.lines.push(text);
                }
                "B" => {
                    let h = self.head.as_mut().unwrap();
                    let lo = hex32(f.next().unwrap());
                    let hi = hex32(f.next().unwrap());
                    h.dead = Some((lo, hi, f.next() == Some("writers")));
                    h.lines.push(text);
                }
                "Y" => {
                    let h = self.head.as_mut().unwrap();
                    let a = hex32(f.next().unwrap());
                    h.ret_slot = Some((a, hex32(f.next().unwrap())));
                    h.lines.push(text);
                }
                _ => self.head.as_mut().unwrap().lines.push(text),
            }
        }
    }
}
