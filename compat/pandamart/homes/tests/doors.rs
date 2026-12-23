//! Owner access to the streamed doors (shopdoors.rs's own tests, replayed offline) and the
//! access machine's requests: unlock in range, drive on approach, restore on leaving, one
//! request a tick.
mod common;
use pandamart_homes::doors::*;
use pandamart_homes::way::*;
use pandamart_homes::{Intent, Point};

/// The registry's live doors as the host reads them (model and place included).
const BELVILLE_HALL: LiveDoor = LiveDoor {
    id: 1,
    handle: 0x02_0005,
    model: PANELS[0].1,
    at: PANELS[0].2,
};
const BELVILLE_DRIVE: LiveDoor = LiveDoor {
    id: 2,
    handle: 0x02_0006,
    model: PANELS[1].1,
    at: PANELS[1].2,
};
const STAR_ROOF: LiveDoor = LiveDoor {
    id: 3,
    handle: 0x02_0007,
    model: PANELS[2].1,
    at: PANELS[2].2,
};
/// The same three once the core matched them.
const HALL: Door = Door {
    id: 1,
    handle: 0x02_0005,
    panel: Some(0),
};
const DRIVE: Door = Door {
    id: 2,
    handle: 0x02_0006,
    panel: Some(1),
};
const ROOF: Door = Door {
    id: 3,
    handle: 0x02_0007,
    panel: Some(2),
};
const SHUT: DoorStatus = DoorStatus {
    flags: 0x0100_0001,
    current: 0,
    target: 0,
    mode: 0,
};
const UNLOCKED_SHUT: DoorStatus = DoorStatus {
    flags: 0x0100_0000,
    current: 0,
    target: 0,
    mode: 0,
};

#[test]
fn pool_terrace_excludes_the_street_roof_and_living_room() {
    let balcony = [-4.71, -912.51, 184.05];
    assert_eq!(nearby(balcony), Some(PENTHOUSE));
    assert!(terrace(balcony));
    for pos in [
        [-4.71, -924.31, 184.93],
        [-28.60, -939.30, 10.20],
        [-4.71, -912.51, 188.33],
        [-4.71, -912.51, 193.55],
        [f32::NAN, -912.51, 184.05],
    ] {
        assert!(!terrace(pos));
    }
}

#[test]
fn only_exterior_panels_of_the_matching_property() {
    let at = [-4.71, -913.5, 183.33];
    assert!(matches_panel(PENTHOUSE, 0x16b3_13cd_6f64_1afe, at));
    assert!(!matches_panel(
        PENTHOUSE,
        0x16b3_13cd_6f64_1afe,
        [-7.79, -963.35, 193.55]
    ));
    assert!(!matches_panel(PENTHOUSE, PANELS[0].1, at));
    assert!(!matches_panel(BELVILLE, 0x16b3_13cd_6f64_1afe, at));
    for (key, model, p, _) in PANELS {
        assert_eq!(nearby(p), Some(key));
        assert!(matches_panel(key, model, p));
        assert!(!matches_panel(PENTHOUSE, model, p));
        assert!(!matches_panel(key, model, [p[0] + 0.5, p[1], p[2]]));
    }
}

#[test]
fn excludes_unloaded_reused_inert_and_broken_objects() {
    assert!(valid_slot(0x02_0005, 0x03_ffff, 0x01_ffff));
    assert!(!valid_slot(0x02_0005, 0x05_ffff, 0x01_ffff));
    assert!(!valid_slot(0x02_0005, 0x02_0000, 0x01_ffff));
    assert!(!valid_slot(0x01_ffff, 0x01_ffff, 0x01_ffff));
    assert!(unlockable(0x0100_10c3, false));
    assert!(!unlockable(0x0100_10c2, true));
    assert!(!unlockable(0x0100_0001, false));
    assert!(unlockable(0x0100_0001, true));
    assert!(!unlockable(0x0108_0001, true));
}

#[test]
fn roof_door_is_limited_to_the_top_landing() {
    let landing = [-7440.60, 669.61, 11.70];
    assert!(ROOF.in_range(landing, false));
    assert_eq!(nearby(landing), Some(STAR_POINT));
    assert!(ROOF.in_range([-7436.22, 668.20, 11.70], true));
    assert!(!ROOF.in_range([-7439.77, 668.77, 7.69], false));
    assert!(!matches_panel(
        STAR_POINT,
        PANELS[2].1,
        [-7436.15, 667.18, 2.67]
    ));
    assert!(!matches_panel(BELVILLE, PANELS[2].1, PANELS[2].2));
    assert!(matches_panel(STAR_POINT, STAR_ROOF.model, STAR_ROOF.at));
}

#[test]
fn only_the_measured_thresholds_drive_on_approach() {
    let start = [-1436.92, 2998.47, 15.27]; // run 160733, before crossing
    assert!(HALL.in_range(start, false));
    assert!(!DRIVE.in_range(start, false));
    assert!(DRIVE.in_range([-1435.24, 2985.20, 15.21], false));
    assert!(
        !Door {
            panel: None,
            ..HALL
        }
        .in_range(start, true)
    );
    assert!(!HALL.in_range([-1437.0, 2994.05, 15.27], false));
    assert!(HALL.in_range([-1437.0, 2994.05, 15.27], true));
    assert!(!HALL.in_range([-1437.0, 2989.93, 15.27], true));
    assert!(!HALL.in_range([-1437.0, 2997.01, 19.5], false));
}

#[test]
fn drive_requires_verified_unlock_and_a_resting_closed_panel() {
    let shut = DoorStatus {
        flags: 0x0100_10c2,
        current: 0,
        target: 0,
        mode: 0,
    };
    assert!(shut.can_drive(true));
    assert!(!shut.can_drive(false));
    for flags in [0x0100_0001, 0x0100_10c3, 0x0108_0000] {
        assert!(!DoorStatus { flags, ..shut }.can_drive(true));
    }
    assert!(
        !DoorStatus {
            current: 0xbc00,
            ..shut
        }
        .can_drive(true)
    );
    let opening = DoorStatus {
        target: 0x3c00,
        mode: 2,
        ..shut
    };
    assert!(!opening.can_drive(true));
    assert!(opening.our_target());
    assert!(!DoorStatus { mode: 3, ..opening }.our_target());
    assert!(
        !DoorStatus {
            target: 0,
            ..opening
        }
        .our_target()
    );
    assert!(
        shut.closed()
            && !opening.closed()
            && !DoorStatus {
                current: 0x3000,
                ..shut
            }
            .closed()
    );
    assert!(
        !DoorStatus {
            target: 0x3c00,
            ..shut
        }
        .closed()
    );
}

/// A registry whose doors change as the host would apply the intents.
struct Registry {
    status: Vec<(LiveDoor, DoorStatus)>,
}

impl Registry {
    fn get(&self, d: &Door) -> Option<DoorStatus> {
        self.status
            .iter()
            .find(|(x, _)| x.id == d.id && x.handle == d.handle)
            .map(|(_, s)| *s)
    }
    /// The host applies a request: bit 0 of the flags, or the target and mode of the ratio.
    fn apply(&mut self, i: &Intent) {
        match *i {
            Intent::DoorFlags { door, locked } => {
                if let Some((_, s)) = self.status.iter_mut().find(|(x, _)| x.id == door) {
                    if locked { s.flags |= 1 } else { s.flags &= !1 }
                }
            }
            Intent::DoorRatio { door, open } => {
                if let Some((_, s)) = self.status.iter_mut().find(|(x, _)| x.id == door) {
                    s.target = if open >= 1.0 { 0x3c00 } else { 0 };
                    s.mode = 2;
                }
            }
            _ => {}
        }
    }
}

/// The status as a synchronous host would read it back: the request of this tick is applied
/// before the readback, as the native's own effect is.
fn status_after(status: &[(u64, DoorStatus)], out: &[Intent], d: &Door) -> Option<DoorStatus> {
    let s = status.iter().find(|(id, _)| *id == d.id).map(|(_, s)| *s)?;
    let mut s = s;
    for i in out {
        match *i {
            Intent::DoorFlags { door, locked } if door == d.id => {
                if locked {
                    s.flags |= 1
                } else {
                    s.flags &= !1
                }
            }
            Intent::DoorRatio { door, open } if door == d.id => {
                s.target = if open >= 1.0 { 0x3c00 } else { 0 };
                s.mode = 2;
            }
            _ => {}
        }
    }
    Some(s)
}

fn step(
    access: &mut Access,
    now: u64,
    near: Option<u32>,
    pos: Point,
    reg: &mut Registry,
    out: &mut Vec<Intent>,
) {
    let live: Vec<LiveDoor> = reg.status.iter().map(|(d, _)| *d).collect();
    let status: Vec<(u64, DoorStatus)> = reg.status.iter().map(|(d, s)| (d.id, *s)).collect();
    access.tick(
        now,
        near,
        pos,
        &live,
        |d, out| status_after(&status, out, d),
        out,
    );
    for i in out.iter() {
        reg.apply(i);
    }
}

#[test]
fn an_owned_hard_lock_is_unlocked_once_in_range_and_restored_on_leaving() {
    let mut reg = Registry {
        status: vec![(BELVILLE_HALL, SHUT)],
    };
    let hall = [-1436.92, 2998.47, 15.27];
    let mut a = Access::default();
    let mut out = Vec::new();
    // Near an owned property: the hard lock (0x0100_0001) is requested only at an exact panel
    // within reach.
    step(
        &mut a,
        0,
        Some(BELVILLE),
        [-1437.0, 2994.05, 15.27],
        &mut reg,
        &mut out,
    );
    assert!(out.is_empty(), "out of reach: nothing asked");
    step(&mut a, 600, Some(BELVILLE), hall, &mut reg, &mut out);
    assert_eq!(
        out,
        vec![Intent::DoorFlags {
            door: 1,
            locked: false
        }]
    );
    assert_eq!(reg.get(&HALL).unwrap().flags & 1, 0, "the host unlocked it");
    // The same tick's readback accepted it: no second request. Unlocked, closed and in reach,
    // the measured panel then drives open.
    out.clear();
    step(&mut a, 1200, Some(BELVILLE), hall, &mut reg, &mut out);
    assert_eq!(out, vec![Intent::DoorRatio { door: 1, open: 1.0 }]);
    // Walking away: the target we changed is restored first, then the lock, one a tick, and
    // only for the exact object we changed.
    out.clear();
    step(
        &mut a,
        1800,
        None,
        [-1437.0, 2994.05, 15.27],
        &mut reg,
        &mut out,
    );
    assert_eq!(out, vec![Intent::DoorRatio { door: 1, open: 0.0 }]);
    out.clear();
    step(
        &mut a,
        2400,
        None,
        [-1437.0, 2994.05, 15.27],
        &mut reg,
        &mut out,
    );
    assert_eq!(
        out,
        vec![Intent::DoorFlags {
            door: 1,
            locked: true
        }]
    );
    assert_eq!(reg.get(&HALL).unwrap().flags & 1, 1);
    out.clear();
    step(
        &mut a,
        3000,
        None,
        [-1437.0, 2994.05, 15.27],
        &mut reg,
        &mut out,
    );
    assert!(out.is_empty());
    assert_eq!(a.key(), None);
}

#[test]
fn a_refused_lock_is_not_asked_again_and_a_new_world_forgets_it() {
    let hall = [-1436.92, 2998.47, 15.27];
    let mut a = Access::default();
    let mut out = Vec::new();
    // The host refuses: the flags stay.
    a.tick(
        0,
        Some(BELVILLE),
        hall,
        &[BELVILLE_HALL],
        |_, _| Some(SHUT),
        &mut out,
    );
    assert_eq!(out.len(), 1);
    out.clear();
    a.tick(
        600,
        Some(BELVILLE),
        hall,
        &[BELVILLE_HALL],
        |_, _| Some(SHUT),
        &mut out,
    );
    assert!(out.is_empty(), "refused once: not asked again");
    // Another character: the refusal is forgotten, the restore list kept.
    a.reset_player();
    a.tick(
        1200,
        Some(BELVILLE),
        hall,
        &[BELVILLE_HALL],
        |_, _| Some(SHUT),
        &mut out,
    );
    assert_eq!(out.len(), 1);
}

#[test]
fn a_verified_panel_drives_open_on_approach_and_closes_when_he_steps_away() {
    let mut reg = Registry {
        status: vec![(BELVILLE_HALL, UNLOCKED_SHUT)],
    };
    let hall = [-1436.92, 2998.47, 15.27];
    let mut a = Access::default();
    let mut out = Vec::new();
    step(&mut a, 0, Some(BELVILLE), hall, &mut reg, &mut out);
    assert_eq!(out, vec![Intent::DoorRatio { door: 1, open: 1.0 }]);
    let s = reg.get(&HALL).unwrap();
    assert!(s.our_target() && !s.closed(), "the host took the target");
    // Within reach (held margin): nothing more.
    out.clear();
    step(&mut a, 1000, Some(BELVILLE), hall, &mut reg, &mut out);
    assert!(out.is_empty());
    // Away: the closed target we changed is restored.
    step(
        &mut a,
        2000,
        Some(BELVILLE),
        [-1437.0, 2990.0, 15.27],
        &mut reg,
        &mut out,
    );
    assert_eq!(out, vec![Intent::DoorRatio { door: 1, open: 0.0 }]);
    // A locked panel is never driven through.
    out.clear();
    reg.status[0].1 = SHUT;
    step(&mut a, 3000, Some(BELVILLE), hall, &mut reg, &mut out);
    assert_eq!(
        out,
        vec![Intent::DoorFlags {
            door: 1,
            locked: false
        }]
    );
}

#[test]
fn the_penthouse_sliders_get_the_lock_request_only_and_one_request_a_tick() {
    let sliders: Vec<(LiveDoor, DoorStatus)> = (0..3)
        .map(|i| {
            (
                LiveDoor {
                    id: 10 + i as u64,
                    handle: 0x10_0000 + i,
                    model: 0x16b3_13cd_6f64_1afe,
                    at: [-4.71 - i as f32, -913.5, 183.33],
                },
                DoorStatus {
                    flags: 0x0100_10c1,
                    ..SHUT
                },
            )
        })
        .collect();
    let mut reg = Registry { status: sliders };
    let balcony = [-4.71, -912.51, 184.05];
    let mut a = Access::default();
    let mut out = Vec::new();
    step(&mut a, 0, Some(PENTHOUSE), balcony, &mut reg, &mut out);
    assert_eq!(out.len(), 1, "at most one request a tick");
    assert!(matches!(out[0], Intent::DoorFlags { locked: false, .. }));
    // The next request waits 150 ms (the listing itself every second at the penthouse).
    out.clear();
    step(&mut a, 100, Some(PENTHOUSE), balcony, &mut reg, &mut out);
    assert!(out.is_empty());
    step(&mut a, 200, Some(PENTHOUSE), balcony, &mut reg, &mut out);
    assert_eq!(out.len(), 1);
    out.clear();
    step(&mut a, 300, Some(PENTHOUSE), balcony, &mut reg, &mut out);
    assert!(out.is_empty());
    step(&mut a, 400, Some(PENTHOUSE), balcony, &mut reg, &mut out);
    assert_eq!(out.len(), 1);
    assert_eq!(
        out[0],
        Intent::DoorFlags {
            door: 12,
            locked: false
        },
        "one door a tick, in registry order"
    );
}

#[test]
fn a_rising_overhead_panel_stays_tracked_until_he_steps_away() {
    // Belville's garage door, verified shut at its hinge and driven open; the panel then rises
    // out of the 0.20 m closed-position tolerance (shopdoors.rs `listed` keeps it).
    let mut reg = Registry {
        status: vec![(BELVILLE_DRIVE, UNLOCKED_SHUT)],
    };
    let drive_at = [-1435.24, 2985.20, 15.21];
    let mut a = Access::default();
    let mut out = Vec::new();
    step(&mut a, 0, Some(BELVILLE), drive_at, &mut reg, &mut out);
    assert_eq!(out, vec![Intent::DoorRatio { door: 2, open: 1.0 }]);
    // Risen: no longer an exact panel, still the one we opened.
    reg.status[0].0.at[2] += 0.5;
    out.clear();
    step(&mut a, 1000, Some(BELVILLE), drive_at, &mut reg, &mut out);
    assert!(out.is_empty(), "still within reach: nothing");
    step(
        &mut a,
        2000,
        Some(BELVILLE),
        [-1435.24, 2975.0, 15.21],
        &mut reg,
        &mut out,
    );
    assert_eq!(
        out,
        vec![Intent::DoorRatio { door: 2, open: 0.0 }],
        "the risen panel is closed again when he walks away"
    );
    // The same model 0.5 m off its hinge, never verified shut, is not an owner entrance.
    let mut stray = Registry {
        status: vec![(
            LiveDoor {
                at: [PANELS[1].2[0] + 0.5, PANELS[1].2[1], PANELS[1].2[2]],
                ..BELVILLE_DRIVE
            },
            UNLOCKED_SHUT,
        )],
    };
    let mut b = Access::default();
    let mut out = Vec::new();
    step(&mut b, 0, Some(BELVILLE), drive_at, &mut stray, &mut out);
    assert!(out.is_empty());
}
