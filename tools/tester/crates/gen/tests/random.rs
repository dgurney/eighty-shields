//! `Random` against random.txt, recorded draws of this generator: each line a seed,
//! or a draw with its arguments and what it gave.

use civ3_gen::random::Random;

fn int(s: &str) -> i128 {
    s.parse().unwrap_or_else(|_| panic!("not an integer: {s}"))
}

fn bits(s: &str) -> f64 {
    f64::from_bits(s.parse().unwrap())
}

fn hex(s: &str) -> Vec<u8> {
    if s == "-" {
        return Vec::new();
    }
    (0..s.len() / 2).map(|k| u8::from_str_radix(&s[2 * k..2 * k + 2], 16).unwrap()).collect()
}

#[test]
fn fixture_values() {
    let text = include_str!("random.txt");
    let mut r = Random::from_int(0);
    let mut lines = 0;
    for line in text.lines() {
        lines += 1;
        let f: Vec<&str> = line.split(' ').collect();
        match f[0] {
            "S" => {
                r = match f[1] {
                    "s" => Random::from_bytes(&hex(f[2])),
                    _ => Random::from_int(int(f[2])),
                }
            }
            "random" => assert_eq!(r.random().to_bits(), f[1].parse::<u64>().unwrap(), "{line}"),
            "bits" => assert_eq!(r.getrandbits_u128(f[1].parse().unwrap()), f[2].parse::<u128>().unwrap(), "{line}"),
            "bytes" => assert_eq!(r.randbytes(f[1].parse().unwrap()), hex(f[2]), "{line}"),
            "below" => assert_eq!(r.randbelow_u128(int(f[1]) as u128) as i128, int(f[2]), "{line}"),
            "range" => assert_eq!(r.randrange(int(f[1]) as i64, int(f[2]) as i64) as i128, int(f[3]), "{line}"),
            "step" => {
                let v = r.randrange_step(int(f[1]) as i64, int(f[2]) as i64, int(f[3]) as i64);
                assert_eq!(v as i128, int(f[4]), "{line}")
            }
            "randint" => assert_eq!(r.randint(int(f[1]) as i64, int(f[2]) as i64) as i128, int(f[3]), "{line}"),
            "choice" => {
                let n = int(f[1]) as usize;
                let pop: Vec<usize> = (0..n).collect();
                assert_eq!(r.choice(&pop) as i128, int(f[2]), "{line}")
            }
            "choices" => {
                let pop: Vec<usize> = (0..int(f[1]) as usize).collect();
                let got = r.choices(&pop, int(f[2]) as usize);
                let want: Vec<usize> = f[3..].iter().map(|s| int(s) as usize).collect();
                assert_eq!(got, want, "{line}")
            }
            "weighted" => {
                let n = int(f[1]) as usize;
                let weights: Vec<f64> = f[2..2 + n].iter().map(|s| s.parse().unwrap()).collect();
                let k = int(f[2 + n]) as usize;
                let pop: Vec<usize> = (0..n).collect();
                let got = r.choices_weighted(&pop, &weights, k);
                let want: Vec<usize> = f[3 + n..].iter().map(|s| int(s) as usize).collect();
                assert_eq!(got, want, "{line}")
            }
            "sample" => {
                let got = r.sample_indices(int(f[1]) as usize, int(f[2]) as usize);
                let want: Vec<usize> = f[3..].iter().map(|s| int(s) as usize).collect();
                assert_eq!(got, want, "{line}")
            }
            "shuffle" => {
                let mut x: Vec<usize> = (0..int(f[1]) as usize).collect();
                r.shuffle(&mut x);
                let want: Vec<usize> = f[2..].iter().map(|s| int(s) as usize).collect();
                assert_eq!(x, want, "{line}")
            }
            "uniform" => assert_eq!(r.uniform(bits(f[1]), bits(f[2])).to_bits(), f[3].parse::<u64>().unwrap(), "{line}"),
            other => panic!("unknown operation {other}"),
        }
    }
    assert!(lines > 6000);
}
