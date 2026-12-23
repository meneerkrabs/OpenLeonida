//! Switchable fixtures (shoprooms.rs, the owner, 2026-12-11: the app may sell them). A prop
//! of the room table with `group <name>` is one of the fixtures the mod ADDS to a home: it
//! is made only while the home's owned flags have its group on. Beds stay on always. The
//! flags live per save (`f <home hex> <flags hex> <known hex>` lines).
use crate::*;

/// When true, a home bought from now on has only its bed until its added fixtures are bought
/// (PandaMart's packs, packs.rs, call [`Fixtures::set`]). A home with no flags of its own in
/// the save (owned before this version, or the story's) keeps every fixture.
pub const FIXTURES_SOLD: bool = true;

/// The groups (bit = place in the list; new groups only at the end, the saved flags keep
/// their bits). "bed" is never switched off.
pub const FIXTURE_GROUPS: [&str; 27] = [
    "bed",
    "fridge",
    "shower",
    "workout:kettlebell",
    "workout:bench",
    "workout:treadmill",
    "snacks",
    "workout:kettlebell2",
    "tv",
    "wardrobe",
    "decor",
    "garage:storage",
    "garage:tools",
    "garage:bench",
    "staff",
    "ship:suite",
    "ship:gym",
    "ship:crew",
    "staff:cook",
    "staff:butler",
    "ship:security",
    "ship:party",
    "ship:stash",
    "pet:macaw",
    "pet:cat",
    "pet:dog",
    "pet:iguana",
];

/// Packs no home had before they were sold: off by default, also in a home (or garage) owned
/// before this version.
pub const LOOK_GROUPS: [&str; 18] = [
    "tv",
    "wardrobe",
    "garage:storage",
    "garage:tools",
    "garage:bench",
    "staff",
    "ship:suite",
    "ship:gym",
    "ship:crew",
    "staff:cook",
    "staff:butler",
    "ship:security",
    "ship:party",
    "ship:stash",
    "pet:macaw",
    "pet:cat",
    "pet:dog",
    "pet:iguana",
];

pub fn group_bit(group: &str) -> Option<u8> {
    FIXTURE_GROUPS
        .iter()
        .position(|g| *g == group)
        .map(|i| i as u8)
}

/// A `group`/`unless` rule of a hide or prop line: both halves share the bit.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct FixtureRule {
    pub bit: u8,
    pub installed: bool,
}

impl FixtureRule {
    pub fn visible(self, flags: u32) -> bool {
        (flags >> self.bit & 1 != 0) == self.installed
    }
}

/// Old saves without a fixture line retain the original furnishings. An absent bit cannot
/// grant new workout packs. Explicit paid bits, including retired heavy weights at small
/// homes, still win on restore.
pub fn fixture_default(_home: u32) -> u32 {
    LOOK_GROUPS
        .iter()
        .copied()
        .chain(["workout:bench", "workout:treadmill", "workout:kettlebell2"])
        .filter_map(group_bit)
        .fold(u32::MAX, |f, b| f & !(1 << b))
}

/// A disabled gym must not leave a hovering barbell or remove the dining table. Keep the
/// purchased flags intact for the next launch.
pub fn display_flags(flags: u32, gym: bool) -> u32 {
    if gym {
        return flags;
    }
    FIXTURE_GROUPS
        .iter()
        .enumerate()
        .filter(|(_, name)| name.starts_with("workout:"))
        .fold(flags, |mask, (bit, _)| mask & !(1 << bit))
}

/// The groups a save line written by this version knows (one bit a group).
fn fixture_known() -> u32 {
    if FIXTURE_GROUPS.len() >= 32 {
        u32::MAX
    } else {
        (1u32 << FIXTURE_GROUPS.len()) - 1
    }
}

/// What a line without its third field knew: the groups up to "ship:crew" (bits 0-17).
const FIXTURE_KNOWN_LEGACY: u32 = (1 << 18) - 1;

/// The packs in the order they came, for a line without its third field.
const LEGACY_BATCHES: [&[&str]; 4] = [
    &["tv", "wardrobe", "decor"],
    &["garage:storage", "garage:tools", "garage:bench"],
    &["staff"],
    &["ship:suite", "ship:gym", "ship:crew"],
];

/// What a line without its third field knew. A line made when the home was bought holds the
/// bed and what was bought: the groups it did not know are 0 already. A line made from the
/// old default has every group its version did not know at 1: its version knew a batch when
/// one of the batch's look packs is 0 (not bought), and every batch before that one.
pub fn legacy_known(_home: u32, saved: u32, groups_of_home: &[&str]) -> u32 {
    if saved >> 19 != u32::MAX >> 19 {
        return FIXTURE_KNOWN_LEGACY;
    }
    let bits = |b: &[&str], looks: bool| {
        b.iter()
            .filter(|&g| !looks || LOOK_GROUPS.contains(g))
            .filter_map(|g| group_bit(g))
            .fold(0u32, |m, x| m | 1 << x)
    };
    let by_bits = LEGACY_BATCHES
        .iter()
        .rposition(|b| saved & bits(b, true) != bits(b, true));
    let batch_of = |g: &str| LEGACY_BATCHES.iter().position(|b| b.contains(&g));
    let by_home =
        if groups_of_home.is_empty() || groups_of_home.iter().any(|g| batch_of(g).is_none()) {
            None
        } else {
            groups_of_home.iter().filter_map(|g| batch_of(g)).min()
        };
    let last = match (by_bits, by_home) {
        (Some(a), Some(b)) => Some(a.max(b)),
        (a, b) => a.or(b),
    };
    let first = (1u32 << 8) - 1;
    last.map_or(first, |k| {
        LEGACY_BATCHES[..=k]
            .iter()
            .fold(first, |m, b| m | bits(b, false))
    })
}

/// A saved line's flags, its unknown groups at the home's default.
pub fn fixture_merge(home: u32, saved: u32, known: u32) -> u32 {
    (saved & known) | (fixture_default(home) & !known)
}

/// The per-save flags of every home whose flags differ from the default.
#[derive(Default)]
pub struct Fixtures {
    pub(crate) flags: Vec<(u32, u32)>,
}

impl Fixtures {
    pub fn flags(&self, home: u32) -> u32 {
        self.flags
            .iter()
            .find(|x| x.0 == home)
            .map_or(fixture_default(home), |x| x.1)
            | 1
    }

    /// Whether `home` has the added fixture `group`. Beds: always.
    pub fn has(&self, home: u32, group: &str) -> bool {
        group_bit(group).is_some_and(|b| self.flags(home) >> b & 1 == 1)
    }

    /// The app sells (on) or takes back (off) an added fixture of `home`. False for an
    /// unknown group or the bed. True when the flags changed.
    pub fn set(&mut self, home: u32, group: &str, on: bool) -> bool {
        let Some(b) = group_bit(group).filter(|&b| b > 0) else {
            return false;
        };
        let old = self
            .flags
            .iter()
            .find(|x| x.0 == home)
            .map_or(fixture_default(home), |x| x.1);
        let new = if on { old | 1 << b } else { old & !(1 << b) };
        if new == old {
            return false;
        }
        self.flags.retain(|x| x.0 != home);
        if new != fixture_default(home) {
            self.flags.push((home, new));
        }
        true
    }

    /// A home was just bought: with FIXTURES_SOLD it has its bed and the free decor only until
    /// its packs are bought, whatever it had (shoprooms.rs `home_bought` replaces the flags).
    /// False only when fixtures are not sold.
    pub fn bought(&mut self, home: u32) -> bool {
        if !FIXTURES_SOLD {
            return false;
        }
        let new = 1 | group_bit("decor").map_or(0, |b| 1 << b);
        self.flags.retain(|x| x.0 != home);
        if new != fixture_default(home) {
            self.flags.push((home, new));
        }
        true
    }

    /// The added-fixture groups (not the bed) the room table has for `home`, in
    /// FIXTURE_GROUPS order. The staff groups have no props: a home with a place for that
    /// role has it.
    pub fn groups_of(&self, home: u32) -> Vec<&'static str> {
        let t = room::table();
        FIXTURE_GROUPS
            .iter()
            .enumerate()
            .skip(1)
            .filter(|(b, g)| {
                t.fixtures
                    .iter()
                    .any(|x| x.home == home && x.installed && usize::from(x.group) == *b)
                    || staff::has_place(home, g)
            })
            .map(|(_, g)| *g)
            .collect()
    }

    /// Only the upgrade carries an interaction (shoprooms.rs `fixture_pose`): the first
    /// fixture prop of the group with that model.
    pub fn pose(&self, home: u32, group: &str, model: &str) -> Option<(Point, f32)> {
        let bit = group_bit(group)?;
        // The callers' names are lower case already: no copy of them on a tick.
        let key = if model.bytes().any(|b| b.is_ascii_uppercase()) {
            pandamart_vehicles::model_key(&model.to_ascii_lowercase())
        } else {
            pandamart_vehicles::model_key(model)
        };
        room::table()
            .fixtures
            .iter()
            .find(|f| f.home == home && f.installed && f.group == bit && f.prop.model == key)
            .map(|f| (f.prop.at, f.prop.heading))
    }

    /// The wardrobe's place (shoprooms.rs `wardrobe_at`).
    pub fn wardrobe_at(&self, home: u32) -> Option<(Point, f32)> {
        self.pose(home, "wardrobe", "prop_am_wardrobe_01a")
    }

    /// The fridge's place: these fixtures drop from 10 cm above the listed floor.
    pub fn fridge_at(&self, home: u32) -> Option<Point> {
        let (mut at, _) = self.pose(home, "fridge", "prop_am_fridge_01a")?;
        at[2] -= 0.10;
        Some(at)
    }

    /// The per-save lines (only homes whose flags differ from the default): home, flags, the
    /// groups this version knows.
    pub fn lines(&self) -> Vec<String> {
        let known = fixture_known();
        self.flags
            .iter()
            .map(|(h, f)| format!("f {h:08x} {f:x} {known:x}"))
            .collect()
    }

    /// The flags of a save read (no line: the default for every home).
    pub fn restore(&mut self, lines: &[String]) {
        self.flags.clear();
        for l in lines {
            let mut it = l.split_whitespace();
            if it.next() != Some("f") {
                continue;
            }
            let (Some(h), Some(v)) = (
                it.next().and_then(|h| u32::from_str_radix(h, 16).ok()),
                it.next().and_then(|v| u32::from_str_radix(v, 16).ok()),
            ) else {
                continue;
            };
            let groups = self.groups_of(h);
            let known = it
                .next()
                .and_then(|k| u32::from_str_radix(k, 16).ok())
                .unwrap_or_else(|| legacy_known(h, v, &groups));
            self.flags.push((h, fixture_merge(h, v, known)));
        }
    }
}
