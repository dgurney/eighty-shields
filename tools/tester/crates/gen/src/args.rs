//! An override's arguments as the state makers see them: the kind each comes
//! from, where it goes and the value made for it.

use crate::state::Sparse;

/// An argument kind of overrides.toml, parsed.
#[derive(Clone, Debug, Default)]
pub struct Kind {
    pub text: &'static str,
    /// The kind without its parameters.
    pub base: &'static str,
    /// Callbacks, with an object's vtable offsets.
    pub guests: Vec<(&'static str, Option<i64>)>,
    /// enum:<n> values, table:<n> entries.
    pub n: i64,
    /// A table's entries.
    pub entry: Option<Box<Kind>>,
    /// image:<lo>:<hi>; None for image, the global's own bytes.
    pub span: Option<(i64, i64)>,
    /// one-of:<value>,...; span:<lo>,<hi>.
    pub values: Vec<i64>,
    /// image:strings.
    pub strings: bool,
    /// count:reads, cch:reads.
    pub reads: bool,
    /// pointer:<n>:whole.
    pub whole: bool,
}

impl Kind {
    pub fn new(text: &'static str, base: &'static str) -> Kind {
        Kind { text, base, span: Some((0, 0)), ..Kind::default() }
    }

    /// Its guests' names, in no order: callers sort.
    pub fn callbacks(&self, out: &mut Vec<&'static str>) {
        out.extend(self.guests.iter().map(|g| g.0));
        if let Some(e) = &self.entry {
            e.callbacks(out);
        }
    }
}

/// Where an argument goes: parse_args' `where`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Where {
    /// The next stack argument (None).
    Stack,
    /// "eax", "ecx", "edx", "edx:eax", "st0" or "cw".
    Reg(&'static str),
    /// A global's address.
    Global(i64),
    /// ("thread", offset): a field of the thread's data block.
    Thread(i64),
    /// Nowhere: a kind whose world the state makes, which the function finds
    /// itself (overrides.toml's `world`).
    World,
}

/// A value made for an argument: `vals[j]`.
#[derive(Clone, Debug, Default)]
pub enum Val {
    /// A kind that writes what it needs itself, or none yet.
    #[default]
    None,
    Int(i64),
    /// A table's or a vtable's dwords.
    Words(Vec<i64>),
    /// A global that is an object: the bytes the state sets of it.
    Bytes(Sparse),
}

impl Val {
    /// The int a kind is known to give; panics on another.
    #[inline]
    pub fn int(&self) -> i64 {
        match self {
            Val::Int(v) => *v,
            other => panic!("not an int: {other:?}"),
        }
    }

    pub fn as_int(&self) -> Option<i64> {
        match self {
            Val::Int(v) => Some(*v),
            _ => None,
        }
    }
}

impl From<i64> for Val {
    #[inline]
    fn from(v: i64) -> Val {
        Val::Int(v)
    }
}
