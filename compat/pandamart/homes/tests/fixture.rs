//! Switchable fixtures: defaults, the bought state, the groups each home sells, the paid
//! fridge's own spot, and the save lines with their known-bits merge (shoprooms.rs).
mod common;
use common::*;
use pandamart_homes::fixture::*;
use pandamart_homes::way::*;
use pandamart_homes::{life, packs};

#[test]
fn a_fresh_save_keeps_every_original_fixture_and_a_bought_home_only_its_bed() {
    // Bits 0-3 and 6 (bed, fridge, shower, kettlebell, snacks) and 10 (decor) on; the look
    // packs, the second kettlebell, the bench and the treadmill off; the five bits no group
    // uses stay as they were.
    assert_eq!(fixture_default(0), 0xF800_044F);
    let mut f = Fixtures::default();
    for w in WAYS.iter().filter(|w| is_home(w)) {
        assert!(f.has(w.key, "bed") && f.has(w.key, "fridge") && f.has(w.key, "shower"));
        assert!(
            f.has(w.key, "workout:kettlebell")
                && !f.has(w.key, "workout:bench")
                && !f.has(w.key, "workout:treadmill")
        );
        assert!(
            !f.has(w.key, "tv")
                && !f.has(w.key, "wardrobe")
                && !f.has(w.key, "staff")
                && !f.has(w.key, "staff:cook")
        );
        // Bought from now on: the bed and the free decor only.
        assert!(f.bought(w.key));
        assert!(f.has(w.key, "bed") && f.has(w.key, "decor"));
        assert!(
            !f.has(w.key, "fridge")
                && !f.has(w.key, "shower")
                && !f.has(w.key, "workout:kettlebell")
        );
        // Owned before this version, or bought again: the bed and the free decor only, whatever
        // it had (shoprooms.rs `home_bought` replaces the flags).
        assert!(f.set(w.key, "fridge", true));
        assert!(f.bought(w.key));
        assert!(f.has(w.key, "bed") && f.has(w.key, "decor") && !f.has(w.key, "fridge"));
    }
    let mut again = Fixtures::default();
    again.bought(KEY_LENTO_HOUSE);
    assert_eq!(
        again.flags(KEY_LENTO_HOUSE),
        1 | 1 << group_bit("decor").unwrap()
    );
}

#[test]
fn set_refuses_the_bed_and_an_unknown_group_and_reports_a_change() {
    let mut f = Fixtures::default();
    assert!(!f.set(BAYSIDE, "bed", false));
    assert!(!f.set(BAYSIDE, "no_such_group", true));
    assert!(!f.set(BAYSIDE, "fridge", true), "already on by default");
    assert!(f.set(BAYSIDE, "fridge", false));
    assert!(!f.has(BAYSIDE, "fridge"));
    assert!(!f.set(BAYSIDE, "fridge", false));
    let known = (1u32 << FIXTURE_GROUPS.len()) - 1;
    let expected = format!(
        "f {BAYSIDE:08x} {:x} {known:x}",
        fixture_default(BAYSIDE) & !(1 << 1) | 1
    );
    assert_eq!(f.lines(), vec![expected]);
    // Back to the default: no line.
    assert!(f.set(BAYSIDE, "fridge", true));
    assert!(f.lines().is_empty());
}

#[test]
fn the_groups_each_home_sells_follow_the_room_table_and_the_staff_posts() {
    let f = Fixtures::default();
    for w in WAYS.iter().filter(|w| is_home(w)) {
        let groups = f.groups_of(w.key);
        if !matches!(w.key, WATSON | TRAILER | VICE_SEVEN_CONDO) {
            assert!(groups.contains(&"decor"), "{}", w.name);
        }
        assert!(!groups.contains(&"bed"), "the bed is never sold");
        for g in &groups {
            assert!(FIXTURE_GROUPS.contains(g));
        }
    }
    // Watson Bay keeps its shell's own decor; the trailer sells only its kettlebell; the
    // condo its look packs, gym and staff, with neither fridge nor decor as a group.
    assert_eq!(
        f.groups_of(WATSON),
        ["fridge", "workout:kettlebell", "workout:treadmill", "staff"]
    );
    assert_eq!(f.groups_of(TRAILER), ["workout:kettlebell"]);
    assert_eq!(
        f.groups_of(VICE_SEVEN_CONDO),
        [
            "workout:kettlebell",
            "workout:bench",
            "workout:treadmill",
            "workout:kettlebell2",
            "tv",
            "wardrobe",
            "staff",
            "staff:cook"
        ]
    );
    // Every pack's group is one the rooms know.
    for p in &packs::PACKS {
        assert!(FIXTURE_GROUPS.contains(&p.group), "{}", p.group);
    }
    let penthouse = f.groups_of(PENTHOUSE);
    assert_eq!(
        penthouse
            .iter()
            .filter(|g| g.starts_with("workout:"))
            .collect::<Vec<_>>(),
        [&"workout:bench"]
    );
    assert!(penthouse.contains(&"staff:butler") && !penthouse.contains(&"staff:cook"));
    assert!(
        !f.groups_of(TRAILER).contains(&"staff"),
        "no staff in the trailer"
    );
    assert!(!f.groups_of(BEACH_HOUSE).contains(&"staff:cook"));
    // Garages with groups sell theirs; Shore Court has none.
    let g = f.groups_of(0xba1c_a319);
    assert!(
        g.contains(&"garage:storage")
            && g.contains(&"garage:tools")
            && g.contains(&"garage:bench")
            && g.contains(&"decor")
    );
    assert!(f.groups_of(0xd113_02f8).contains(&"garage:storage"));
    assert!(f.groups_of(0x8239_8b06).is_empty());
    assert!(packs::is_garage(0xba1c_a319) && !packs::is_garage(VICE_SEVEN_CONDO));
}

#[test]
fn every_paid_fridge_has_its_own_interaction_on_the_original_floor() {
    let f = Fixtures::default();
    let mut checked = 0;
    for &(home, _, at, group) in life::SPOTS {
        if group != "fridge" {
            continue;
        }
        let actual = f.fridge_at(home).expect("missing fridge fixture");
        assert!(
            actual.iter().zip(at).all(|(&a, b)| (a - b).abs() < 0.002),
            "{home:08x}"
        );
        // The fixture drops from 10 cm above the listed floor.
        let (listed, _) = f.pose(home, "fridge", "prop_am_fridge_01a").unwrap();
        assert!((actual[2] - (listed[2] - 0.10)).abs() < 1e-6);
        checked += 1;
    }
    assert_eq!(checked, 3);
    // Only the upgrade carries an interaction: an unknown group or model has no pose.
    assert!(
        f.pose(TRAILER, "no_such_group", "prop_am_fridge_01a")
            .is_none()
    );
    assert!(
        f.pose(KEY_LENTO_HOUSE, "fridge", "prop_am_wardrobe_01a")
            .is_none()
    );
    assert!(f.wardrobe_at(VICE_SEVEN_CONDO).is_some());
}

#[test]
fn a_disabled_gym_hides_the_workout_flags_but_keeps_them() {
    let mut f = Fixtures::default();
    f.bought(BAYSIDE);
    f.set(BAYSIDE, "workout:kettlebell", true);
    f.set(BAYSIDE, "fridge", true);
    let flags = f.flags(BAYSIDE);
    let shown = display_flags(flags, false);
    assert_eq!(shown >> group_bit("workout:kettlebell").unwrap() & 1, 0);
    assert_eq!(shown >> group_bit("fridge").unwrap() & 1, 1);
    assert_eq!(display_flags(flags, true), flags);
    assert_eq!(
        f.flags(BAYSIDE),
        flags,
        "the purchased flags stay for the next launch"
    );
}

#[test]
fn save_lines_round_trip_and_a_line_without_its_known_field_merges_the_default() {
    let mut f = Fixtures::default();
    f.bought(VICE_SEVEN_CONDO);
    f.set(VICE_SEVEN_CONDO, "fridge", true);
    f.set(VICE_SEVEN_CONDO, "staff:cook", true);
    let saved = f.lines();
    assert_eq!(saved.len(), 1);
    assert!(saved[0].starts_with(&format!("f {VICE_SEVEN_CONDO:08x} ")));
    let mut r = Fixtures::default();
    r.restore(&saved);
    let known = (1u32 << FIXTURE_GROUPS.len()) - 1;
    assert_eq!(
        r.flags(VICE_SEVEN_CONDO) & known,
        f.flags(VICE_SEVEN_CONDO) & known
    );
    assert_eq!(
        r.flags(VICE_SEVEN_CONDO) & !known,
        fixture_default(0) & !known,
        "the unused bits take the default"
    );
    assert!(
        r.has(VICE_SEVEN_CONDO, "staff:cook")
            && r.has(VICE_SEVEN_CONDO, "fridge")
            && !r.has(VICE_SEVEN_CONDO, "shower")
    );
    // A line made when the home was bought (the bed and what was bought, bits 19-31 clear)
    // knows the groups up to ship:crew; a line from the old default (bits 19-31 set) knows a
    // batch when one of its look packs is not bought, and every batch before it.
    let known = legacy_known(VICE_SEVEN_CONDO, 1, &[]);
    assert_eq!(known, (1 << 18) - 1);
    let merged = fixture_merge(VICE_SEVEN_CONDO, 1, known);
    assert_eq!(
        merged >> 1 & 1,
        0,
        "the fridge is not granted by an absent bit"
    );
    assert_eq!(
        merged >> 18 & 1,
        fixture_default(VICE_SEVEN_CONDO) >> 18 & 1,
        "an unknown group takes the default"
    );
    // The owner's report: a line written between the garage's and the staff's batches reads
    // ffffc4ff with the fridge bought and every bit after staff set.
    let groups = Fixtures::default().groups_of(KEY_LENTO_HOUSE);
    let k = legacy_known(KEY_LENTO_HOUSE, 0xffff_c4ff, &groups);
    assert_eq!(
        k >> 14 & 1,
        0,
        "staff was not sold then: unknown, so the default (off)"
    );
    assert_eq!(k >> 11 & 1, 1, "the garage batch was known by then");
    let m = fixture_merge(KEY_LENTO_HOUSE, 0xffff_c4ff, k);
    assert_eq!(m >> 14 & 1, 0);
    assert_eq!(m >> 1 & 1, 1);
    // A line without its third field loads through legacy_known.
    let mut r = Fixtures::default();
    r.restore(&lines(&format!("f {KEY_LENTO_HOUSE:08x} ffffc4ff")));
    assert!(!r.has(KEY_LENTO_HOUSE, "staff") && r.has(KEY_LENTO_HOUSE, "fridge"));
    // Rubbish lines are skipped, not fatal.
    let mut r = Fixtures::default();
    r.restore(&lines("f zz ffff\nf\nx 1 2\nf 5c9c70e7 1 7"));
    assert_eq!(
        r.flags(VICE_SEVEN_CONDO),
        1 | (fixture_default(VICE_SEVEN_CONDO) & !7)
    );
    assert!(
        !r.has(VICE_SEVEN_CONDO, "fridge")
            && !r.has(VICE_SEVEN_CONDO, "shower")
            && r.has(VICE_SEVEN_CONDO, "workout:kettlebell")
    );
}
