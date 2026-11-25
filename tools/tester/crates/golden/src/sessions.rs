//! The golden master's sessions: tools/tests/golden-sessions.txt, whose head says
//! its format.

use std::collections::HashMap;
use std::path::Path;

#[derive(Clone, Debug, Default)]
pub struct Session {
    pub name: String,
    pub hashes: usize,
    pub save: Option<String>,
    pub autosaves: usize,
    /// The saves it makes in the Saves folder, through the Save dialog.
    pub saved: usize,
    pub seed: Option<String>,
    pub seeded: Vec<String>,
    pub removes: Option<String>,
    /// Lines its overlay's conquests.ini has after Latest Save, as `Key=Value`.
    pub ini: Vec<String>,
    /// Let the game read its own display preferences instead of the remaster's overrides.
    pub game_display: bool,
    pub script: String,
    /// Its arguments as written, expanded: `--list` prints them.
    pub args: Vec<(String, String)>,
}

/// The file that holds them, in a repository.
pub const FILE: &str = "tools/tests/golden-sessions.txt";

/// A world's settings, as World Setup numbers its buttons from the top; None is
/// "Random" where the screen has a button of that apart from the others.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct World {
    pub size: u32,
    pub barbarians: u32,
    pub land: Option<u32>,
    pub climate: Option<u32>,
    pub temperature: u32,
    pub age: u32,
    pub seed: u32,
}

/// Main menu -> New Game -> the Custom game's World Setup: the settings by their
/// buttons, the seed typed in -> OK -> the Player Setup's OK; the start's message
/// dismissed and the state hashed.
pub fn world(w: &World) -> String {
    let mut s = String::from("wait idle;click 287 341;wait idle;click 287 341;wait idle");
    s += &format!(";click 230 {};wait idle;click 762 {};wait idle", 136 + 22 * w.size, 136 + 22 * w.barbarians);
    match w.land {
        None => s += ";click 480 376;wait idle",
        Some(l) => s += &format!(";click {} 315;wait idle", 187 + 81 * l),
    }
    match w.climate {
        None => s += ";click 480 683;wait idle",
        Some(c) => {
            s += &format!(";click {} 625;wait idle;click {} 625;wait idle", 122 + 81 * c, 428 + 81 * w.temperature);
            s += &format!(";click {} 625;wait idle", 733 + 81 * w.age);
        }
    }
    s += ";click 760 34;wait idle;key END";
    s += &";key BACKSPACE".repeat(10);
    for d in w.seed.to_string().chars() {
        s += &format!(";key {d}");
    }
    s + ";wait idle;click 968 740;wait idle;click 968 740;wait idle;key RETURN;wait idle;hash"
}

#[derive(Default)]
pub struct Names {
    values: HashMap<String, String>,
    macros: HashMap<String, (Vec<String>, String)>,
}

fn word_end(text: &str, from: usize) -> usize {
    text[from..].find(|c: char| !(c.is_ascii_alphanumeric() || c == '_')).map_or(text.len(), |k| from + k)
}

impl Names {
    /// The text with what it names in place, then its repeats.
    fn expand(&self, text: &str, bound: &HashMap<String, String>) -> Result<String, String> {
        let mut out = String::new();
        let mut rest = text;
        while let Some(k) = rest.find('$') {
            out.push_str(&rest[..k]);
            rest = &rest[k + 1..];
            if let Some(args) = rest.strip_prefix('(') {
                let end = args.find(')').ok_or_else(|| format!("no ) in {rest}"))?;
                let words = self.expand(&args[..end], bound)?;
                out.push_str(&self.call(&words)?);
                rest = &args[end + 1..];
            } else {
                let end = word_end(rest, 0);
                let name = &rest[..end];
                let value = bound.get(name).or_else(|| self.values.get(name)).ok_or_else(|| format!("nothing is called ${name}"))?;
                out.push_str(value);
                rest = &rest[end..];
            }
        }
        out.push_str(rest);
        repeats(&out)
    }

    fn call(&self, words: &str) -> Result<String, String> {
        let mut parts = words.split_whitespace();
        let name = parts.next().ok_or("$() names nothing")?;
        let args: Vec<&str> = parts.collect();
        if name == "world" {
            return world_call(&args);
        }
        let (params, body) = self.macros.get(name).ok_or_else(|| format!("no def of {name}"))?;
        if params.len() != args.len() {
            return Err(format!("{name} takes {} arguments", params.len()));
        }
        let bound = params.iter().cloned().zip(args.iter().map(|a| (*a).to_owned())).collect();
        self.expand(body, &bound)
    }
}

fn world_call(args: &[&str]) -> Result<String, String> {
    let [size, barbarians, land, climate, temperature, age, seed] = args else {
        return Err("world takes size, barbarians, land, climate, temperature, age and seed".to_owned());
    };
    let n = |s: &str| s.parse::<u32>().map_err(|_| format!("world: {s} is no number"));
    let or_random = |s: &str| if s == "r" { Ok(None) } else { n(s).map(Some) };
    Ok(world(&World {
        size: n(size)?,
        barbarians: n(barbarians)?,
        land: or_random(land)?,
        climate: or_random(climate)?,
        // Without a climate of its own the Random button sets all three.
        temperature: if *climate == "r" { 0 } else { n(temperature)? },
        age: if *climate == "r" { 0 } else { n(age)? },
        seed: n(seed)?,
    }))
}

/// `n*{text}` as the text n times.
fn repeats(text: &str) -> Result<String, String> {
    let mut out = String::new();
    let mut rest = text;
    while let Some(k) = rest.find("*{") {
        let digits = rest[..k].len() - rest[..k].trim_end_matches(|c: char| c.is_ascii_digit()).len();
        if digits == 0 {
            return Err(format!("no count before *{{ in {text}"));
        }
        let count: usize = rest[k - digits..k].parse().unwrap();
        let body = &rest[k + 2..];
        let end = body.find('}').ok_or_else(|| format!("no }} in {text}"))?;
        out.push_str(&rest[..k - digits]);
        out.push_str(&body[..end].repeat(count));
        rest = &body[end + 1..];
    }
    out.push_str(rest);
    Ok(out)
}

const KEYS: [&str; 9] = ["save", "autosaves", "saved", "seed", "seeded", "removes", "ini", "display", "script"];

/// The arguments of a session's line: ` key=` starts one, so a value may have spaces.
fn session_args(text: &str) -> Vec<(&str, &str)> {
    let mut starts: Vec<(usize, &str)> = Vec::new();
    for key in KEYS {
        let mark = format!("{key}=");
        // `script=` runs to the end of the line, whatever it holds.
        let mut from = 0;
        while let Some(k) = text[from..].find(&mark) {
            let at = from + k;
            if (at == 0 || text.as_bytes()[at - 1] == b' ') && starts.iter().all(|(s, n)| *n != "script" || at < *s) {
                starts.push((at, key));
            }
            from = at + mark.len();
        }
    }
    starts.sort();
    // What a script holds is not an argument.
    if let Some(k) = starts.iter().position(|(_, n)| *n == "script") {
        starts.truncate(k + 1);
    }
    let mut out = Vec::new();
    for (k, (at, key)) in starts.iter().enumerate() {
        let end = starts.get(k + 1).map_or(text.len(), |n| n.0);
        out.push((*key, text[at + key.len() + 1..end].trim_end()));
    }
    out
}

pub fn parse(text: &str) -> Result<Vec<Session>, String> {
    read(text, FILE, session)
}

/// Expands a sessions file's texts by what its lines named before.
pub struct Expander<'a>(&'a Names);

impl Expander<'_> {
    pub fn expand(&self, text: &str) -> Result<String, String> {
        self.0.expand(text, &HashMap::new())
    }
}

/// Reads a sessions file of `file`'s format: its names (`=`, `+=`, `def` and `for`),
/// and each `session` line, which `session` makes into what it defines with the names
/// so far. The multiplayer harness's file (crate::mp) is of the same format.
pub fn read<T>(text: &str, file: &str, mut session: impl FnMut(&Expander, &str) -> Result<T, String>) -> Result<Vec<T>, String> {
    let mut names = Names::default();
    let mut sessions = Vec::new();
    let none = HashMap::new();
    for (k, line) in text.lines().enumerate() {
        let located = |e: String| format!("{file}:{}: {e}", k + 1);
        if line.is_empty() || line.starts_with('#') {
            continue;
        }
        if let Some(rest) = line.strip_prefix("session ") {
            sessions.push(session(&Expander(&names), rest).map_err(located)?);
        } else if let Some(rest) = line.strip_prefix("def ") {
            let (head, body) = rest.split_once(" = ").ok_or_else(|| located("def needs =".to_owned()))?;
            let mut words = head.split_whitespace().map(str::to_owned);
            let name = words.next().ok_or_else(|| located("def names nothing".to_owned()))?;
            names.macros.insert(name, (words.collect(), body.to_owned()));
        } else if let Some(rest) = line.strip_prefix("for ") {
            let (head, assignment) = rest.split_once(": ").ok_or_else(|| located("for needs :".to_owned()))?;
            let (var, list) = head.split_once(" in ").ok_or_else(|| located("for needs in".to_owned()))?;
            for word in list.split_whitespace() {
                let bound = HashMap::from([(var.to_owned(), word.to_owned())]);
                assign(&mut names, assignment, &bound).map_err(located)?;
            }
        } else {
            assign(&mut names, line, &none).map_err(located)?;
        }
    }
    Ok(sessions)
}

fn assign(names: &mut Names, line: &str, bound: &HashMap<String, String>) -> Result<(), String> {
    if let Some((name, text)) = line.split_once(" += ") {
        let more = names.expand(text, bound)?;
        names.values.get_mut(name).ok_or_else(|| format!("{name} is not set"))?.push_str(&more);
    } else if let Some((name, text)) = line.split_once(" = ") {
        let value = names.expand(text, bound)?;
        names.values.insert(name.to_owned(), value);
    } else {
        return Err(format!("what is {line}?"));
    }
    Ok(())
}

fn session(names: &Expander, line: &str) -> Result<Session, String> {
    let mut words = line.splitn(3, ' ');
    let name = words.next().unwrap_or_default().to_owned();
    let hashes = words.next().and_then(|h| h.parse().ok()).ok_or("a session's second word is its hashes")?;
    let mut s = Session { name, hashes, autosaves: 1, ..Session::default() };
    for (key, value) in session_args(words.next().unwrap_or_default()) {
        let value = names.expand(value)?;
        match key {
            "save" => s.save = Some(value.clone()),
            "autosaves" => s.autosaves = value.parse().map_err(|_| "autosaves takes a number")?,
            "saved" => s.saved = value.parse().map_err(|_| "saved takes a number")?,
            "seed" => s.seed = Some(value.clone()),
            "seeded" => s.seeded = value.split_whitespace().map(str::to_owned).collect(),
            "removes" => s.removes = Some(value.clone()),
            "ini" if value.contains(';') => s.ini = value.split(';').map(|line| line.trim().to_owned()).collect(),
            "ini" => s.ini = value.split_whitespace().map(str::to_owned).collect(),
            "display" if value == "game" => s.game_display = true,
            "display" => return Err("display takes game".into()),
            _ => s.script = value.clone(),
        }
        s.args.push((key.to_owned(), value));
    }
    Ok(s)
}

pub fn load(repo: &Path) -> Result<Vec<Session>, String> {
    let path = repo.join(FILE);
    let text = std::fs::read_to_string(&path).map_err(|e| format!("{}: {e}", path.display()))?;
    parse(&text)
}

/// The load-<save> sessions' script: the save loaded, then saved again under the
/// name the Save dialog offers.
const LOAD_AGAIN: &str = "wait idle;click 287 425;wait idle;click 287 425;wait idle;click 622 557;wait idle\
;click 726 232;wait idle;key ctrl+s;wait idle;key RETURN;wait idle;quit";

/// LOAD_AGAIN for a hot seat game's save, whose load gives its turn to the
/// person to move with a message ("it is your turn", turn_loop.cpp), which the
/// Save dialog's key would not get past.
const LOAD_HANDED_OVER: &str = "wait idle;click 287 425;wait idle;click 287 425;wait idle;click 622 557;wait idle\
;click 726 232;wait idle;key RETURN;wait idle;key ctrl+s;wait idle;key RETURN;wait idle;quit";

/// The saves of saves/ that are hot seat games, which load-<save> plays with
/// LOAD_HANDED_OVER.
const HOT_SEAT_SAVES: &[&str] = &["hotseat_vikings_3400bc.SAV", "hotseat_ai_meeting.SAV"];

/// The prefix of the sessions that the stack audit adds to the golden master's.
pub const LOAD: &str = "load-";

/// One load-and-resave session per `.sav`/`.SAV` in `saves/`, paired with its
/// filename stem (used by both `golden audit` and `golden roundtrip`).
pub fn save_sessions(repo: &Path) -> Result<Vec<(String, Session)>, String> {
    let dir = repo.join("saves");
    let mut saves: Vec<String> = std::fs::read_dir(&dir)
        .map_err(|e| format!("{}: {e}", dir.display()))?
        .flatten()
        .filter_map(|e| e.file_name().into_string().ok())
        .filter(|n| Path::new(n).extension().is_some_and(|x| x.eq_ignore_ascii_case("sav")))
        .collect();
    saves.sort();
    let mut out = Vec::with_capacity(saves.len());
    for file in saves {
        let save = format!("saves/{file}");
        let stem = file[..file.rfind('.').unwrap()].to_owned();
        let script = if HOT_SEAT_SAVES.contains(&file.as_str()) { LOAD_HANDED_OVER } else { LOAD_AGAIN };
        let args = [("save", save.as_str()), ("autosaves", "0"), ("saved", "1"), ("script", script)];
        let session = Session {
            name: format!("{LOAD}{stem}"),
            save: Some(save.clone()),
            autosaves: 0,
            saved: 1,
            script: script.to_owned(),
            args: args.iter().map(|(k, v)| ((*k).to_owned(), (*v).to_owned())).collect(),
            ..Session::default()
        };
        out.push((stem, session));
    }
    Ok(out)
}

/// The stack audit's sessions (docs/re/stack.md, "The runs"): the golden master's,
/// then load-<save> for each save of saves/, by name, which loads it and saves it
/// again. Those are the audit's alone: the golden master has no use for them.
pub fn audit(repo: &Path) -> Result<Vec<Session>, String> {
    let mut all = load(repo)?;
    all.extend(save_sessions(repo)?.into_iter().map(|(_, s)| s));
    Ok(all)
}

impl Session {
    /// A line of `--list`: its name, the files its results depend on (space-separated,
    /// relative to the repository) and its definition, tab-separated, which the stack
    /// audit keeps its logs by.
    pub fn list_line(&self) -> String {
        let mut files = String::from("tools/tester/crates/golden/src/play.rs tools/tester/crates/golden/src/save.rs");
        for f in [&self.save, &self.seed].into_iter().flatten() {
            files.push(' ');
            files.push_str(f);
        }
        let mut line = format!("{}\t{files}\t{}", self.name, self.hashes);
        for (k, v) in &self.args {
            line.push_str(&format!("\t{k}={v}"));
        }
        line
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn expands_defs_loops_and_repeats() {
        let s = parse(
            "# a comment\n\
             def twice x = 2*{;key $x}\n\
             a = hash$(twice b)\n\
             a += ;wait 3\n\
             for k in 1 2: a += ;key F$k\n\
             session one 2 autosaves=0 saved=2 removes=Some file.SAV ini=A=1 B=2 script=$a;save=not an argument\n",
        )
        .unwrap();
        assert_eq!(s[0].script, "hash;key b;key b;wait 3;key F1;key F2;save=not an argument");
        assert_eq!(s[0].autosaves, 0);
        assert_eq!(s[0].saved, 2);
        assert_eq!(s[0].removes.as_deref(), Some("Some file.SAV"));
        assert_eq!(s[0].ini, ["A=1", "B=2"]);
    }

    #[test]
    fn world_clicks_where_setup_has_its_buttons() {
        let w = World { size: 1, barbarians: 1, land: Some(4), climate: Some(1), temperature: 1, age: 1, seed: 22 };
        let s = world(&w);
        assert!(s.starts_with("wait idle;click 287 341;wait idle;click 287 341;wait idle;click 230 158;wait idle;click 762 158;wait idle;click 511 315;wait idle"), "{s}");
        assert!(s.contains(";click 203 625;wait idle;click 509 625;wait idle;click 814 625;wait idle;click 760 34"), "{s}");
        assert!(s.contains(";key 2;key 2;wait idle;click 968 740"), "{s}");
    }

    #[test]
    fn parses_display_preferences_with_a_space_in_the_key() {
        let sessions = parse("session keep 1 display=game ini=KeepRes=1;Video Mode=1024 script=hash;quit").unwrap();
        assert!(sessions[0].game_display);
        assert_eq!(sessions[0].ini, ["KeepRes=1", "Video Mode=1024"]);
    }
}
