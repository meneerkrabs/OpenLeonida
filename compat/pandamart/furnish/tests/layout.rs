//! Save lines, resets and limits (v7 shoplayout.rs tests).
use pandamart_furnish::layout::{MAX_HOMES, MAX_PLACEMENTS, MAX_PURCHASES};
use pandamart_furnish::{Layout, Placement};

const STAR: u32 = 0x504d_4805;
const CUBA: u32 = 0x504d_4806;
const ITEM: u32 = 0xa000_0001;
const CHAIR: Placement = Placement {
    at: [-7440.125, 669.0625, 2.67],
    heading: -12.5,
    stored: false,
};

fn read(lines: &[&str]) -> Layout {
    let mut l = Layout::default();
    l.restore(&lines.iter().map(|s| s.to_string()).collect::<Vec<_>>());
    l
}

fn reload(l: &Layout) -> Layout {
    let mut fresh = Layout::default();
    fresh.restore(&l.lines());
    fresh
}

#[test]
fn placements_round_trip_and_reset_keeps_only_the_purchase() {
    let mut layout = Layout::default();
    let hidden = Placement {
        stored: true,
        ..CHAIR
    };
    assert!(layout.set(STAR, 0, Some(hidden)));
    assert!(layout.grant(STAR, ITEM));
    assert!(!layout.grant(STAR, ITEM));
    assert!(layout.set(STAR, ITEM, Some(CHAIR)));
    assert!(layout.set(CUBA, 0, Some(CHAIR)));
    let lines = layout.lines();
    let mut loaded = reload(&layout);
    assert_eq!(loaded.lines(), lines);
    assert_eq!(loaded.get(STAR, 0), Some(hidden));
    assert_eq!(loaded.get(STAR, ITEM), Some(CHAIR));
    assert!(loaded.can_grant(CUBA, ITEM));
    loaded.reset(STAR);
    assert_eq!(loaded.get(STAR, ITEM), None);
    assert!(loaded.owned(STAR, ITEM));
    assert_eq!(loaded.get(CUBA, 0), Some(CHAIR));
    assert!(loaded.set(CUBA, 0, None));
    assert_eq!(loaded.lines(), ["furniture 504d4805 a0000001"]);
}

#[test]
fn older_and_malformed_records_leave_defaults_and_preserve_valid_unlocks() {
    assert!(read(&["h 504d4805", "f 504d4805 ff ff"]).lines().is_empty());
    let loaded = read(&[
        "furniture 504d4805 a0000001",
        "furniture 504d4805 a0000001",
        "furniture 00000000 a0000002",
        "furniture 504d4805 ff extra",
        "layout 504d4805 a0000001 NaN 0 0 0 0",
        "layout 504d4805 1 0 inf 0 0 0",
        "layout 504d4805 2 0 0 1e6 0 1",
        "layout 504d4805 3 0 0 0 -inf 1",
        "layout 504d4805 4 0 0 0 0 2",
        "layout 504d4805 5 0 0 0 0",
    ]);
    assert_eq!(loaded.lines(), ["furniture 504d4805 a0000001"]);
}

#[test]
fn revisions_only_grow_and_ignore_unchanged_writes() {
    let mut l = Layout::default();
    assert!(l.set(STAR, 1, Some(CHAIR)));
    let r = l.revision();
    assert!(l.set(STAR, 1, Some(CHAIR)));
    assert_eq!(l.revision(), r);
    l.restore(&[]);
    assert!(l.revision() > r);
}

#[test]
fn limits_allow_updates_and_refuse_the_rest() {
    let mut layout = Layout::default();
    for id in 0..MAX_PLACEMENTS as u32 {
        assert!(layout.set(STAR, id, Some(CHAIR)));
    }
    assert!(!layout.set(STAR, ITEM, Some(CHAIR)));
    assert!(!layout.has_placement_slot(STAR, ITEM));
    assert!(layout.set(
        STAR,
        0,
        Some(Placement {
            heading: 45.0,
            ..CHAIR
        })
    ));
    for id in 0..MAX_PURCHASES as u32 {
        assert!(layout.grant(STAR, id));
    }
    assert!(!layout.can_grant(STAR, ITEM));
    for home in 1..MAX_HOMES as u32 {
        assert!(layout.set(home, 0, Some(CHAIR)));
    }
    assert!(!layout.grant(CUBA, ITEM));
    layout.reset(1);
    assert!(layout.grant(CUBA, ITEM));
}
