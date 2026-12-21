// Adapted from PandaMart v7 (c) 2026 Leering, MIT. See LICENSE-PandaMart-MIT.txt.
use crate::{Config, K};
use core::fmt::{Display, from_fn};

pub fn count(n: i64, one: &str, many: &str) -> impl Display {
    from_fn(move |f| write!(f, "{n} {}", if n == 1 { one } else { many }))
}

pub fn word(n: i64) -> impl Display {
    const WORDS: [&str; 13] = [
        "no", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten",
        "eleven", "twelve",
    ];
    from_fn(
        move |f| match usize::try_from(n).ok().and_then(|i| WORDS.get(i)) {
            Some(name) => f.write_str(name),
            None => write!(f, "{n}"),
        },
    )
}

impl Config<'_> {
    pub fn fill(&self, text: &str) -> impl Display {
        from_fn(move |f| {
            let mut rest = text;
            while let Some((head, tail)) = rest.split_once('{') {
                f.write_str(head)?;
                let (key, after) = if let Some(after) = tail.strip_prefix("meal}") {
                    (K::MEAL_MINUTES, after)
                } else if let Some(after) = tail.strip_prefix("shower}") {
                    (K::SHOWER_MINUTES, after)
                } else {
                    f.write_str("{")?;
                    rest = tail;
                    continue;
                };
                write!(f, "{}", count(self.get(key) as i64, "minute", "minutes"))?;
                rest = after;
            }
            f.write_str(rest)
        })
    }
}

pub fn short_money(v: u32) -> impl Display {
    from_fn(move |f| {
        if v >= 1000 && v.is_multiple_of(1000) {
            return write!(f, "${}k", v / 1000);
        }
        let mut unit = 1;
        while v / unit >= 1000 {
            unit *= 1000;
        }
        write!(f, "${}", v / unit)?;
        while unit > 1 {
            unit /= 1000;
            write!(f, ",{:03}", v / unit % 1000)?;
        }
        Ok(())
    })
}

pub fn clock(minutes: i64) -> [u64; 3] {
    let m = minutes.max(0) as u64;
    [m / 60, m % 60, 0]
}
