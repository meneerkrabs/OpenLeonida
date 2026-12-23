//! Stamina from working out (shopfitness.rs). The title keeps four attribute ranks per
//! character (0 to 100), the second of them stamina. A Work out raises the player's rank by
//! `workout_stamina_gain` once an in-game day; the day is kept per character in the save.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::Intent;
use pandamart_core::{Config, K};

/// The two protagonists.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Character {
    Lucia,
    Jason,
}

impl Character {
    /// From VI_GET_PLAYER_CHARACTER_HASH; `None` for anyone else.
    pub fn of_player(hash: u32) -> Option<Self> {
        match hash {
            0xD058_819F => Some(Self::Lucia),
            0x072B_3FF4 => Some(Self::Jason),
            _ => None,
        }
    }
    /// The hash the stat natives take, and the day is saved under.
    pub const fn stat_hash(self) -> u32 {
        match self {
            Self::Lucia => 0x2FE5_AF54,
            Self::Jason => 0x257E_5BAC,
        }
    }
    pub const fn scope(self) -> u32 {
        match self {
            Self::Lucia => 0xB363_4B85,
            Self::Jason => 0x2535_0E5C,
        }
    }
}

/// The stamina attribute's stat item, and the two stat kinds.
pub const STAMINA_ITEM: u32 = 0xBCE5_4899;
pub const KINDS: [u32; 2] = [0xE118_B47E, 0x87F4_1B44];
/// The rank's index, and its paired statistic.
pub const RANK: i32 = 1;
pub const PAIRED: i32 = 31;

/// A stat id: kind and item, scope and index -1.
pub fn stat_id(kind: u32, item: u32, scope: u32) -> [u64; 2] {
    [
        u64::from(kind) | u64::from(item) << 32,
        u64::from(scope) | 0xFFFF_FFFF_0000_0000,
    ]
}

/// What the host reads before a Work out.
#[derive(Clone, Copy, Debug)]
pub struct Sight {
    /// VI_GET_PLAYER_CHARACTER_HASH.
    pub player: u32,
    /// VI_GET_CLOCK_EPOCH_SECONDS; 0 or less when unknown.
    pub epoch: i64,
    /// The player's ranks at [`RANK`] and [`PAIRED`].
    pub rank: i32,
    pub paired: i32,
}

/// The line a Work out ends with.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Outcome {
    /// "Your stamina rises once a day. Work out again tomorrow to raise it."
    AlreadyToday,
    /// "Your stamina is at its highest."
    Highest,
    /// "Your stamina rose from {from} to {to}."
    Rose { from: i32, to: i32 },
}

/// The day each character last gained.
#[derive(Default)]
pub struct Fitness {
    trained: [Option<(u32, i64)>; 8],
}

impl Fitness {
    /// Answers homes' `Intent::Train`. `None`: not a protagonist, or a rank out of range.
    pub fn train(
        &mut self,
        cfg: &Config<'_>,
        sight: Sight,
        out: &mut Vec<Intent>,
    ) -> Option<Outcome> {
        let who = Character::of_player(sight.player)?;
        let ch = who.stat_hash();
        let day = sight.epoch.div_euclid(86_400);
        if sight.epoch > 0 && self.trained.contains(&Some((ch, day))) {
            return Some(Outcome::AlreadyToday);
        }
        let before = sight.rank;
        if !(0..=100).contains(&before) {
            return None;
        }
        if before >= 100 {
            return Some(Outcome::Highest);
        }
        let after = (before + cfg.get(K::STAMINA_GAIN) as i32).min(100);
        out.push(Intent::SetCharStat {
            character: ch,
            index: RANK,
            value: after,
        });
        if sight.paired == before {
            out.push(Intent::SetCharStat {
                character: ch,
                index: PAIRED,
                value: after,
            });
        }
        for kind in KINDS {
            out.push(Intent::SetStat {
                id: stat_id(kind, STAMINA_ITEM, who.scope()),
                value: after,
            });
        }
        if sight.epoch > 0 {
            self.keep(ch, day);
        }
        Some(Outcome::Rose {
            from: before,
            to: after,
        })
    }

    fn keep(&mut self, ch: u32, day: i64) {
        let slot = self
            .trained
            .iter()
            .position(|t| t.is_some_and(|t| t.0 == ch))
            .or_else(|| self.trained.iter().position(Option::is_none));
        if let Some(i) = slot {
            self.trained[i] = Some((ch, day));
        }
    }

    /// `t <character> <day>` lines for the host's save.
    pub fn save_lines(&self) -> Vec<String> {
        self.trained
            .iter()
            .flatten()
            .map(|(c, d)| format!("t {c:08x} {d}"))
            .collect()
    }

    /// The days of a save's state lines; other lines are ignored.
    pub fn restore(&mut self, lines: &[String]) {
        self.trained = Default::default();
        for line in lines {
            let mut words = line.split_whitespace();
            if words.next() != Some("t") {
                continue;
            }
            if let (Some(c), Some(d)) = (
                words.next().and_then(|c| u32::from_str_radix(c, 16).ok()),
                words.next().and_then(|d| d.parse().ok()),
            ) {
                self.keep(c, d);
            }
        }
    }
}
