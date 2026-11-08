//! The commands' arguments, as argparse takes them: options before, between or
//! after the positional arguments, `--name value` or `--name=value`.

use crate::util::FxMap;

pub struct Args {
    positional: Vec<String>,
    values: FxMap<String, Vec<String>>,
    flags: Vec<String>,
}

fn usage(message: &str) -> ! {
    eprintln!("recomp: error: {message}");
    std::process::exit(2);
}

impl Args {
    /// `single` options take one value, `lists` all that follow up to the next
    /// option, `flags` none.
    pub fn parse(argv: &[String], single: &[&str], flags: &[&str], lists: &[&str]) -> Args {
        let mut out = Args {
            positional: Vec::new(),
            values: FxMap::default(),
            flags: Vec::new(),
        };
        let mut k = 0;
        while k < argv.len() {
            let arg = &argv[k];
            k += 1;
            if !arg.starts_with("--") {
                out.positional.push(arg.clone());
                continue;
            }
            let (name, inline) = match arg.split_once('=') {
                Some((n, v)) => (n, Some(v.to_string())),
                None => (arg.as_str(), None),
            };
            if flags.contains(&name) {
                out.flags.push(name.to_string());
            } else if single.contains(&name) {
                let value = inline.or_else(|| {
                    k += 1;
                    argv.get(k - 1).cloned()
                });
                match value {
                    Some(v) => {
                        out.values.insert(name.to_string(), vec![v]);
                    }
                    None => usage(&format!("argument {name}: expected one argument")),
                }
            } else if lists.contains(&name) {
                let list = out.values.entry(name.to_string()).or_default();
                list.clear();
                list.extend(inline);
                while k < argv.len() && !argv[k].starts_with("--") {
                    list.push(argv[k].clone());
                    k += 1;
                }
                if list.is_empty() {
                    usage(&format!("argument {name}: expected at least one argument"));
                }
            } else {
                usage(&format!("unrecognized arguments: {arg}"));
            }
        }
        out
    }

    pub fn positional(&self, k: usize, name: &str) -> String {
        match self.positional.get(k) {
            Some(v) => v.clone(),
            None => usage(&format!("the following arguments are required: {name}")),
        }
    }

    pub fn value(&self, name: &str) -> Option<String> {
        self.values.get(name).map(|v| v[0].clone())
    }

    pub fn values(&self, name: &str) -> Vec<String> {
        self.values.get(name).cloned().unwrap_or_default()
    }

    pub fn required(&self, name: &str) -> String {
        match self.value(name) {
            Some(v) => v,
            None => usage(&format!("the following arguments are required: {name}")),
        }
    }

    pub fn flag(&self, name: &str) -> bool {
        self.flags.iter().any(|f| f == name)
    }

    /// Refuses positional arguments past those the command takes.
    pub fn finish(&mut self, positional: usize) {
        if let Some(extra) = self.positional.get(positional) {
            usage(&format!("unrecognized arguments: {extra}"));
        }
    }
}
