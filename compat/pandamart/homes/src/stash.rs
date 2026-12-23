//! The cash stash in the main home (shopstash.rs, the owner's request of 2026-12-11). The
//! player picks one of his mod-made homes as the main home. There, at a fixed spot, the line
//! offers moving cash into the stash or back; the amount is chosen by the line itself, which
//! steps through the amounts every 2.5 s: a tap of Y belongs to the title, so only a hold can
//! choose. Money moves only through the wallet (the title's own requests and limits): a stash
//! is a charge, a take is an income; what the accounts cannot take stays in the stash. The
//! stash has no limit of its own. A pile of the game's cash props stands at the spot while the
//! player is in the main home, bigger in clear steps with the amount. The cruise ship's
//! moving stash spot stays with slice 1.
use crate::pile;
use crate::room;
use crate::way::{
    BAYSIDE, BEACH_HOUSE, BELVILLE, CUBA_UPSTAIRS, EAST_GRACE, KEY_LENTO_HOUSE, MOTEL_ROOM,
    MOTEL_SUITE, MOTOR_LODGE, PENTHOUSE, SKY_LOFT, STAR_POINT, TRAILER, VICE_SEVEN_CONDO, WATSON,
    WAYS, is_home,
};
use crate::*;
use pandamart_wallet::Wallet;

/// The rows' keys: this | the way's index.
pub const ROW_KEY: u32 = 0x5354_4100;

/// One home's stash: where the pile stands (the floor under its middle), the way its front
/// faces (degrees, counter-clockwise from north), whether there is room for the trolleys at
/// its sides (4.4 m wide; else 1.9 m), room behind the pile for the trolleys, and a corner
/// the pile must stay inside (half its width, how far it reaches in front of and behind the
/// spot).
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct StashSpot {
    pub home: u32,
    pub at: Point,
    pub face: f32,
    pub wide: bool,
    pub deep: bool,
    pub room: Option<[f32; 3]>,
}

const fn spot(home: u32, at: Point, face: f32) -> StashSpot {
    StashSpot {
        home,
        at,
        face,
        wide: false,
        deep: false,
        room: None,
    }
}

/// From run 194's floor maps (free floor with something behind, facing the arrival point).
pub const SPOTS: [StashSpot; 15] = [
    // Vice Seven Condo: against the bedroom's north wall, facing the bed.
    spot(VICE_SEVEN_CONDO, [1361.90, 1381.20, 11.31], 180.0),
    // Pegassi Penthouse: the free west part of the gym, facing the gym.
    StashSpot {
        home: PENTHOUSE,
        at: [-11.00, -965.80, 183.38],
        face: 270.0,
        wide: true,
        deep: true,
        room: None,
    },
    spot(MOTEL_ROOM, [-5370.55, 3485.21, 65.80], 0.0),
    spot(MOTEL_SUITE, [-5365.29, 3475.75, 65.80], 0.0),
    // Key Lento House (designer's revision 6): the east room's south side (1.0 m wide, 1.5 m deep).
    StashSpot {
        home: KEY_LENTO_HOUSE,
        at: [-2345.55, -5571.95, 3.44],
        face: 0.0,
        wide: false,
        deep: false,
        room: Some([0.5, 0.75, 0.75]),
    },
    spot(BEACH_HOUSE, [-2323.80, -5523.76, 5.64], 180.0),
    spot(WATSON, [-4582.07, -2932.11, 5.23], 270.0),
    spot(TRAILER, [-2679.58, -6052.32, 3.06], 90.0),
    // Bayside: on the rug between the bed and the door, facing the bed.
    spot(BAYSIDE, [-471.60, 1237.30, 7.09], 215.0),
    // Belville, on the open floor along the garage shelves.
    StashSpot {
        home: BELVILLE,
        at: [-1435.30, 2994.37, 14.24],
        face: 180.0,
        wide: false,
        deep: false,
        room: Some([0.8, 0.8, 0.5]),
    },
    StashSpot {
        home: EAST_GRACE,
        at: [-1423.17, 2991.44, 13.84],
        face: 270.0,
        wide: false,
        deep: false,
        room: Some([0.55, 0.75, 0.50]),
    },
    spot(MOTOR_LODGE, [-5357.93, 3462.43, 65.80], 0.0),
    StashSpot {
        home: SKY_LOFT,
        at: [-1023.38, -1002.83, 35.51],
        face: 160.0,
        wide: false,
        deep: false,
        room: Some([0.80, 0.80, 0.50]),
    },
    StashSpot {
        home: STAR_POINT,
        at: [-7442.29, 669.08, 6.67],
        face: 342.0,
        wide: false,
        deep: false,
        room: Some([0.72, 0.70, 0.46]),
    },
    // Under the study window, clear of the desk and bedroom doorway.
    StashSpot {
        home: CUBA_UPSTAIRS,
        at: [-1145.14, 208.61, 5.41],
        face: 280.0,
        wide: false,
        deep: false,
        room: Some([0.55, 0.75, 0.50]),
    },
];

/// The stash spot of `home`.
pub fn spot_of(home: u32) -> Option<StashSpot> {
    SPOTS.iter().find(|x| x.home == home).copied()
}

/// The amounts the line steps through.
pub const STEPS: [u32; 3] = [10_000, 100_000, 1_000_000];
pub const STASH_STEP_MS: u64 = 2500;
pub const STASH_NEAR: f32 = 2.0;
/// The option shown when the hold began (0.6 s ago).
pub const HOLD_MS: u64 = 700;
/// The option shown at each moment of the last 1.5 s is remembered.
pub const SHOWN_MS: u64 = 1500;
pub const STASH_NOTICE_MS: u64 = 4000;
/// The pile's sizes come from GET_MODEL_DIMENSIONS; its fallbacks otherwise.
pub type Sizes<'a> = &'a dyn Fn(&'static str) -> pile::Size;

/// Both entrances settle the same ticket: leave any amount refused by a full account in the
/// stash. `moved` is what the accounts actually took or gave.
pub fn settle(amount: &mut i64, stash: bool, moved: i64) -> i64 {
    let moved = moved.max(0);
    *amount += if stash { moved } else { -moved };
    moved
}

/// The stash spot whose line is offered: the nearest of the main home's within NEAR (flat)
/// and 2.2 m in height.
pub fn nearby_spot(pos: Point, home: Option<Point>) -> Option<(Point, f32)> {
    home.into_iter()
        .filter_map(|at| {
            let d = flat(pos, at);
            (d < STASH_NEAR && (pos[2] - at[2]).abs() < 2.2).then_some((at, d))
        })
        .min_by(|a, b| a.1.total_cmp(&b.1))
}

#[derive(Default)]
pub struct Stash {
    main: Option<u32>,
    /// The main home left by the last change: its pile's extras are cleared by the host
    /// (shoprooms.rs `set_extras(old, Vec::new())`), once.
    vacated: Option<u32>,
    amount: i64,
    /// The line's options and when the line started showing them.
    since: Option<u64>,
    /// The option shown at each moment of the last 1.5 s.
    shown: Vec<(u64, Option<(bool, u32)>)>,
    pub notice: Option<(Notice, u64)>,
    /// The pile shown last (home, tier), to change props only when it changes.
    tier: Option<(u32, usize)>,
    /// The props of the pile shown now.
    pub shown_props: usize,
}

/// What the player holds this tick.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Sight {
    pub pos: Point,
    /// The home he came into through its door.
    pub inside: Option<u32>,
    pub pressed: bool,
    /// The script entity table (in use, capacity), when it could be read.
    pub table: Option<(i32, u32)>,
}

impl Stash {
    /// The main home's property key.
    pub fn main_home(&self) -> Option<u32> {
        self.main
    }
    pub fn amount(&self) -> i64 {
        self.amount
    }
    pub fn tier(&self) -> usize {
        pile::tier_of(self.amount)
    }

    /// The home whose pile extras the host clears (`Rooms::set_extras(home, 0, &[])`) after the
    /// main home changed or a save was read; answered once.
    pub fn take_vacated(&mut self) -> Option<u32> {
        self.vacated.take()
    }

    /// Makes `key` (a mod-made home with a spot) the main home; the stash moves with it.
    pub fn set_main_home(&mut self, key: u32) -> Status {
        let Some(i) = WAYS
            .iter()
            .position(|w| w.key == key && (is_home(w) || spot_of(key).is_some()))
        else {
            return Status::NotYourHome;
        };
        if self.main == Some(key) {
            return Status::AlreadyMain(i);
        }
        // The old main home's pile is taken away (the host clears its extras).
        self.vacated = self.main;
        self.main = Some(key);
        self.tier = None;
        Status::MainHome {
            way: i,
            amount: self.amount as u64,
        }
    }

    /// Money paid into the stash by another part of the mod (income the accounts could not
    /// hold). The stash has no limit.
    pub fn add(&mut self, amount: i64) {
        if amount > 0 {
            self.amount += amount;
            self.tier = None;
        }
    }

    /// The shop rows: one per mod-made home.
    pub fn row(way: usize) -> u32 {
        ROW_KEY | way as u32
    }

    pub fn is_ours(key: u32) -> bool {
        key & !0xff == ROW_KEY
    }

    /// The phone app's description of row `key`: the home whose page it is a button of.
    pub fn way_of_row(key: u32) -> Option<usize> {
        let i = (key & 0xff) as usize;
        (Self::is_ours(key) && WAYS.get(i).is_some_and(is_home)).then_some(i)
    }

    /// The rows' live state for the phone app: a button on each owned home's page ("Main
    /// home" on the one that is) and the rows to hide (homes not owned).
    pub fn live(&self, owned: &dyn Fn(u32) -> bool) -> (Vec<(u32, bool)>, Vec<u32>) {
        let mut live = Vec::new();
        let mut hidden = Vec::new();
        for (i, w) in WAYS.iter().enumerate().filter(|(_, w)| is_home(w)) {
            let key = Self::row(i);
            if !owned(w.key) {
                hidden.push(key);
            } else {
                live.push((key, self.main == Some(w.key)));
            }
        }
        (live, hidden)
    }

    /// The shop's menu asked for row `key`.
    pub fn ask(&mut self, key: u32, owned: &dyn Fn(u32) -> bool) -> Status {
        let Some(i) = Self::way_of_row(key) else {
            return Status::NotYourHome;
        };
        if owned(WAYS[i].key) {
            self.set_main_home(WAYS[i].key)
        } else {
            Status::BuyFirst(i)
        }
    }

    /// The state lines for the save (modsave tag `s`). Nothing stashed and no main home: no line.
    pub fn save_lines(&self) -> Vec<String> {
        if self.amount == 0 && self.main.is_none() {
            return Vec::new();
        }
        let mut v = vec![format!("s amount {}", self.amount)];
        if let Some(k) = self.main {
            v.push(format!("s main {k:08x}"));
        }
        v
    }

    /// The state of the save loaded. A main home without a stash spot is kept as saved.
    pub fn restore(&mut self, lines: &[String]) {
        self.vacated = self.main;
        self.main = None;
        self.amount = 0;
        self.since = None;
        self.shown.clear();
        self.notice = None;
        self.tier = None;
        for l in lines {
            let mut it = l.split_whitespace();
            if it.next() != Some("s") {
                continue;
            }
            match (it.next(), it.next()) {
                (Some("amount"), Some(v)) => self.amount = v.parse().unwrap_or(0),
                (Some("main"), Some(v)) => self.main = u32::from_str_radix(v, 16).ok(),
                _ => {}
            }
        }
    }

    /// The props of the pile at the main home for its amount: the largest tier that fits the
    /// corner and the script entity table (what is free past the game's reserve, and the props
    /// of the pile there now). Empty without a main home, a spot or an amount.
    pub fn pile(&mut self, size: Sizes, table: Option<(i32, u32)>) -> Vec<Prop> {
        let Some(main) = self.main else {
            return Vec::new();
        };
        let tier = pile::tier_of(self.amount);
        let Some(spot) = spot_of(main).filter(|_| tier > 0) else {
            self.shown_props = 0;
            self.tier = Some((main, tier));
            return Vec::new();
        };
        // The largest tier that fits the script entity table: what is free past the game's
        // reserve, and the props of the pile there now (they go when it changes).
        let room_left = table.map_or(i32::MAX, |(in_use, cap)| {
            cap as i32 - room::RESERVE_FOR_GAME - in_use + self.shown_props as i32
        });
        let mut t = tier.min(pile::max_tier(main));
        let mut pieces;
        loop {
            pieces = pile::tier_pile(t, spot.wide, spot.deep, size);
            pieces.retain(|p| !pile::LOOT.contains(&p.name));
            // A corner spot: the largest tier whose heap fits it.
            if let Some(room) = spot.room {
                match pile::fit_room(pieces, size, room) {
                    Some(fitted) => pieces = fitted,
                    None if t > 1 => {
                        t -= 1;
                        continue;
                    }
                    None => pieces = Vec::new(),
                }
            }
            if pieces.len() as i32 <= room_left || t <= 1 {
                break;
            }
            t -= 1;
        }
        let list = pile::place_pieces(&pieces, size, spot.at, spot.face);
        self.shown_props = list.len();
        self.tier = Some((main, tier));
        list
    }

    /// The pile to (re)make when its tier changed: the home and its props, to set as the
    /// home's channel-0 extras.
    pub fn pile_due(&self) -> bool {
        self.main
            .is_some_and(|m| self.tier != Some((m, pile::tier_of(self.amount))))
    }

    /// On every call of the shop's hook (100 ms): the line's options, a hold's transfer, the
    /// notices. Money and the amount change in the same tick.
    pub fn tick(&mut self, now: u64, sight: &Sight, wallet: &mut Wallet, out: &mut Vec<Intent>) {
        let here = sight.inside.filter(|k| self.main == Some(*k));
        let home = here.and_then(|k| spot_of(k).map(|x| x.at));
        let nearby = nearby_spot(sight.pos, home);
        let d = nearby.map(|(_, distance)| distance);
        if let Some((notice, _)) = self.notice.filter(|n| now < n.1) {
            self.since = None;
            self.shown.clear();
            out.push(Intent::Offer(
                Source::Stash,
                Some((d.unwrap_or(0.0), Line::Notice(notice))),
            ));
            return;
        }
        let Some(d) = d else {
            self.since = None;
            self.shown.clear();
            out.push(Intent::Offer(Source::Stash, None));
            return;
        };
        // The options: stash steps, then take steps while there is a stash.
        let mut options = [(true, 0u32); STEPS.len() * 2];
        let mut count = 0;
        let takes = STEPS
            .iter()
            .filter(|&&a| i64::from(a) <= self.amount)
            .map(|&a| (false, a));
        let rest = (self.amount > 0 && self.amount < i64::from(STEPS[0]))
            .then_some((false, self.amount as u32));
        for option in STEPS.iter().map(|&a| (true, a)).chain(takes).chain(rest) {
            options[count] = option;
            count += 1;
        }
        let since = *self.since.get_or_insert(now);
        let option = options[((now - since) / STASH_STEP_MS) as usize % count];
        if self.shown.capacity() == 0 {
            self.shown.reserve(32);
        }
        self.shown.push((now, Some(option)));
        self.shown.retain(|x| now < x.0 + SHOWN_MS);
        let line = Line::Stash {
            stash: option.0,
            amount: option.1,
        };
        out.push(Intent::Offer(Source::Stash, Some((d, line))));
        // Consume a queued press on arrival, but never apply a hold from a previous location or
        // the transfer notice to a newly offered option.
        if !sight.pressed || now <= since {
            return;
        }
        // The option that showed when the hold began (0.6 s ago).
        let chosen = self
            .shown
            .iter()
            .find(|x| now.saturating_sub(x.0) <= HOLD_MS)
            .and_then(|x| x.1)
            .unwrap_or(option);
        let moved = if chosen.0 {
            // A stash is a charge: what the accounts could not pay stays where it was.
            match wallet.withdraw(chosen.1) {
                Ok(tx) => {
                    (tx.before.cash as i64 + i64::from(tx.before.buckme))
                        - (tx.after.cash as i64 + i64::from(tx.after.buckme))
                }
                Err(_) => 0,
            }
        } else {
            // A take is an income into BuckMe: what the account could not hold stays stashed.
            match wallet.deposit(u64::from(chosen.1)) {
                Ok(tx) => i64::from(tx.after.buckme) - i64::from(tx.before.buckme),
                Err(_) => 0,
            }
        };
        let moved = settle(&mut self.amount, chosen.0, moved);
        let notice = if chosen.0 {
            Notice::Stashed {
                moved: moved as u32,
                amount: self.amount as u64,
            }
        } else {
            Notice::Taken {
                moved: moved as u32,
                amount: self.amount as u64,
                full: moved < i64::from(chosen.1),
            }
        };
        self.notice = Some((notice, now + STASH_NOTICE_MS));
        self.since = Some(now);
        self.tier = None;
    }
}
