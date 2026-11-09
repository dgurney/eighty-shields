//! Checks that map generation gives the same world for the same seed and settings
//! with the hand-written functions as without them: generates a map for each of many
//! seeds, each with other World Setup settings, with each side of a pair, and compares
//! each pair's value hash after the start and the start's autosave without the bytes
//! the game never set. The golden master generates six maps; this plays as many as
//! asked, so that a step's rarer branches (a landmass retried, a lake, a river turned
//! back) are met.

use crate::check::Pair;
use crate::play::{self, Job, Options};
use crate::sessions::{Session, World, world};

/// The settings of the seed k, drawn from a hash of it: the world size, the barbarians,
/// one of the land's nine pictures or Random, and the climate, temperature and age, or
/// the one Random of all three.
pub fn settings(k: u32) -> World {
    let h = u64::from(k).wrapping_mul(2654435761) & 0xffff_ffff;
    let (land, climate) = (h / 36 % 10, h / 360 % 4);
    World {
        size: (h % 6) as u32,
        barbarians: (h / 6 % 6) as u32,
        land: (land != 9).then_some(land as u32),
        climate: (climate != 3).then_some(climate as u32),
        temperature: (h / 1440 % 3) as u32,
        age: (h / 4320 % 3) as u32,
        seed: (h % 99991 + 1) as u32,
    }
}

/// Prints a line per seed that a pair disagrees on; whether none did and no session
/// failed.
pub fn run(pair: &Pair, first: u32, count: u32, base: &Options) -> bool {
    let options = Options { unset: true, ..base.clone() };
    let mut sessions: Vec<Session> = Vec::new();
    for k in first..first + count {
        let script = world(&settings(k)) + ";quit";
        sessions.push(Session { name: format!("seed{k}"), hashes: 1, autosaves: 1, script, ..Session::default() });
    }
    let mut jobs = Vec::new();
    for s in &sessions {
        jobs.push(Job { exe: &pair.on, session: s, options: &options, tag: "on-".to_owned() });
        jobs.push(Job { exe: &pair.off, session: s, options: &options, tag: "off-".to_owned() });
    }
    let reports = play::all(&jobs, base.jobs);
    let mut same = true;
    for (k, s) in sessions.iter().enumerate() {
        let (on, off) = (&reports[2 * k], &reports[2 * k + 1]);
        if on.error.is_some() || off.error.is_some() || on.lines != off.lines {
            println!(
                "{} (world {:?}): {}: {:?}{}; {}: {:?}{}",
                s.name,
                settings(first + k as u32),
                pair.label_on,
                on.lines,
                on.error.as_deref().unwrap_or(""),
                pair.label_off,
                off.lines,
                off.error.as_deref().unwrap_or("")
            );
            same = false;
        }
    }
    if same {
        println!("{} and {}: the same for seeds {first} to {}", pair.label_on, pair.label_off, first + count - 1);
    }
    same
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn settings_are_those_the_seed_gives() {
        // 1: h = 2654435761, by hand.
        let w = settings(1);
        assert_eq!((w.size, w.barbarians), (2654435761u64 as u32 % 6, (2654435761u64 / 6 % 6) as u32));
        assert_eq!(w.seed, (2654435761u64 % 99991 + 1) as u32);
    }
}
