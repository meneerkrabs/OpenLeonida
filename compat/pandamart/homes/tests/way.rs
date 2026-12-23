//! The ways in: doors, places inside, approaches, resumed visits and the deeds (shopentry.rs's
//! own tests, replayed offline).
mod common;
use common::*;
use pandamart_core::{Catalog, Config};
use pandamart_homes::palmer::Site;
use pandamart_homes::way::*;
use pandamart_homes::*;

fn way(key: u32) -> &'static Way {
    WAYS.iter().find(|w| w.key == key).unwrap()
}

#[test]
fn vice_seven_condo_uses_the_lobby_and_keeps_the_loft_separate() {
    let condo = way(VICE_SEVEN_CONDO);
    assert!(!is_deed(condo.key) && needs_ready_room(condo.key));
    let lobby = [-1050.49, -1049.05, 2.76];
    let loft = way(SKY_LOFT);
    let [x, y, z, heading] = condo.door();
    assert_eq!([x, y], [lobby[0], lobby[1]]);
    assert!((z + 0.7 - lobby[2]).abs() < 0.001);
    assert_eq!(condo.approach(lobby).1, Some(heading));
    assert_eq!(condo.approach([-1050.33, -1012.98, 6.39]).1, None);
    assert_eq!(loft.approach(lobby).1, None);
    assert_eq!(loft.door(), [-1068.10, -1015.84, 2.70, 70.0]);
    assert_ne!(condo.inside(), loft.inside());
}

#[test]
fn motel_prompts_follow_the_front_portals_and_exclude_the_service_lane() {
    for (key, threshold, rear) in [
        (
            MOTEL_ROOM,
            [-5366.43, 3489.51, 66.30],
            [-5374.71, 3483.87, 66.17],
        ),
        (
            MOTEL_SUITE,
            [-5361.18, 3480.03, 66.30],
            [-5369.45, 3474.41, 66.18],
        ),
        (
            MOTOR_LODGE,
            [-5353.81, 3466.73, 66.30],
            [-5362.09, 3461.09, 66.17],
        ),
    ] {
        let w = way(key);
        let [x, y, _, heading] = w.door();
        assert!((x - threshold[0] - 0.875).abs() < 0.02);
        assert!((y - threshold[1] - 0.485).abs() < 0.02);
        assert_eq!(heading, 299.0);
        assert_eq!(w.approach(threshold).1, Some(heading));
        assert!(w.approach(rear).1.is_none());
    }
}

#[test]
fn upstairs_entry_needs_the_balcony_and_does_not_overlap_the_exit() {
    let w = way(CUBA_UPSTAIRS);
    let [x, y, z, heading] = w.door();
    assert_eq!(w.approach([x, y, z + 0.5]).1, Some(heading));
    assert_eq!(w.approach([x, y, z - 2.5]).1, None);
    let [a, b, c, _] = w.inside();
    assert_eq!(w.approach([a, b, c + 0.5]).1, None);
}

#[test]
fn star_point_resumes_inside_and_does_not_treat_the_roof_as_the_front_door() {
    let owned = vec![true; WAYS.len()];
    let w = way(STAR_POINT);
    assert_eq!(w.approach([-7434.42, 667.67, 11.70]).1, None);
    for pos in [[-7437.55, 668.68, 3.70], [-7444.58, 670.58, 7.70]] {
        let visit = resumed_visit(pos, &owned, true, 0, |_| Shell {
            shell: 0x38701,
            here: 0x38701,
            valid: true,
        });
        assert!(matches!(visit, Some(Where::Inside { i, .. }) if WAYS[i].key == STAR_POINT));
    }
}

#[test]
fn restored_owners_leave_through_their_own_exterior() {
    // NewHomes 080957: both Vice Seven properties are owned.
    let mut owned = vec![true; WAYS.len()];
    for (key, pos, shell, door) in [
        (
            STAR_POINT,
            [-7437.55, 668.68, 3.70],
            0x38701,
            [-7434.42, 667.67, 3.17, 252.0],
        ),
        (
            CUBA_UPSTAIRS,
            [-1140.62, 207.50, 6.53],
            0x99a01,
            [-1137.22, 207.24, 5.91, 280.0],
        ),
        (
            VICE_SEVEN_CONDO,
            [1359.84, 1382.26, 12.33],
            0x9ea01,
            [-1050.49, -1049.05, 2.06, 340.0],
        ),
        (
            SKY_LOFT,
            [-1025.33, -1012.86, 36.53],
            0x53f01,
            [-1068.10, -1015.84, 2.70, 70.0],
        ),
        (
            EAST_GRACE,
            [-1419.24, 2991.40, 14.89],
            0x60901,
            [-1419.24, 2987.90, 14.35, 180.0],
        ),
        (
            MOTOR_LODGE,
            [-5357.33, 3463.84, 66.85],
            0x18101,
            [-5352.94, 3467.22, 66.30, 299.0],
        ),
    ] {
        let i = way_of(key).unwrap();
        let visit = resumed_visit(pos, &owned, true, 1234, |at| {
            assert_eq!(at, way(key).inside());
            Shell {
                shell,
                here: shell,
                valid: true,
            }
        });
        let Some(Where::Inside {
            i: which,
            interior,
            from,
            since,
        }) = visit
        else {
            panic!("missing visit for {key:x}")
        };
        assert_eq!((which, interior, from, since), (i, shell, door, 1234));
        assert!(
            flat(
                pos,
                [
                    way(key).inside()[0],
                    way(key).inside()[1],
                    way(key).inside()[2]
                ]
            ) < DOOR_NEAR
        );
        assert!(resumed_visit(pos, &owned, false, 0, |_| unreachable!()).is_none());
        let d = way(key).door();
        assert!(resumed_visit([d[0], d[1], d[2]], &owned, true, 0, |_| unreachable!()).is_none());
        owned[i] = false;
        assert!(resumed_visit(pos, &owned, true, 0, |_| unreachable!()).is_none());
        owned[i] = true;
    }
}

#[test]
fn loft_needs_the_matching_ready_shell_on_the_right_floor() {
    let owned: Vec<_> = WAYS.iter().map(|w| w.key == SKY_LOFT).collect();
    let bed = [-1021.60, -1006.44, 36.53];
    for probe in [
        (0, 0, true),
        (0x53f01, 0, true),
        (0x53f01, 0x9ea01, true),
        (0x53f01, 0x53f01, false),
    ] {
        assert!(
            resumed_visit(bed, &owned, true, 0, |_| Shell {
                shell: probe.0,
                here: probe.1,
                valid: probe.2
            })
            .is_none()
        );
    }
    assert!(
        resumed_visit(bed, &owned, true, 0, |_| Shell {
            shell: 0x53f01,
            here: 0x53f01,
            valid: true
        })
        .is_some()
    );
    for pos in [
        [-1021.60, -1006.44, 2.75],
        [-1068.10, -1015.84, 36.53],
        [1361.3, 1382.95, 12.3],
        [f32::NAN; 3],
    ] {
        assert!(resumed_visit(pos, &owned, true, 0, |_| unreachable!()).is_none());
    }
}

#[test]
fn only_a_loaded_watson_owner_gets_all_three_entrances() {
    let i = way_of(WATSON).unwrap();
    assert!(!is_deed(WATSON) && needs_ready_room(WATSON));
    assert_eq!(way(WATSON).door(), [-4590.25, -2926.61, 5.73, 60.0]);
    let mut owned = vec![true; WAYS.len()];
    for (pos, heading) in [
        ([-4551.90, -2961.90, 3.20], 225.0), // gate
        ([-4592.70, -2925.13, 2.40], 60.0),  // yard
        ([-4590.25, -2926.61, 2.50], 60.0),  // below the blip
        ([-4590.25, -2926.61, 6.26], 60.0),  // veranda
    ] {
        owned[i] = false;
        assert!(!approaches(pos, &owned, true).any(|(_, _, h)| h.is_some()));
        owned[i] = true;
        assert!(!approaches(pos, &owned, false).any(|(_, _, h)| h.is_some()));
        let mut doors = approaches(pos, &owned, true).filter(|(_, _, h)| h.is_some());
        let (which, distance, h) = doors.next().unwrap();
        assert_eq!((which, h), (i, Some(heading)));
        assert!(distance < 4.0 && doors.next().is_none());
    }
    for pos in [
        [-4554.00, -2975.12, 3.75], // street
        [-4551.90, -2961.90, 9.20], // above gate
        [-4580.72, -2932.11, 6.26], // inside
        [-4590.25, -2926.61, 10.0], // roof
        [f32::NAN; 3],
    ] {
        assert!(way(WATSON).approach(pos).1.is_none());
    }
}

#[test]
fn belville_footprint_includes_the_hall_and_garage_but_not_the_driveway_or_roof() {
    assert!(within_belville([-1437.00, 2998.15, 15.2]));
    assert!(within_belville([-1436.95, 2989.72, 15.2]));
    assert!(!within_belville([-1435.24, 2987.05, 15.2]));
    assert!(!within_belville([-1436.95, 2989.72, 18.2]));
}

#[test]
fn only_an_explicit_saved_deed_confers_ownership() {
    let mut d = Deeds::default();
    assert_eq!(d.0, 0);
    d.restore(&lines(
        "f 504d4801 1\nh 398a64a7\nh 504d4801 invalid\nh 504d48ff",
    ));
    assert_eq!(d.0, 0);
    d.restore(&lines("h 504d4801\nh 504d4801"));
    assert_eq!(d.0, 1);
    assert!(!needs_ready_room(0x504d_4901));
    for bits in 0..(1u32 << DEED_KEYS.len()) {
        let l = Deeds(bits).lines();
        assert_eq!(l.len(), bits.count_ones() as usize);
        let mut r = Deeds::default();
        r.restore(&l);
        assert_eq!(r.0, bits);
    }
    // Buying sets a bit once; an inventory item alone never does.
    let mut d = Deeds::default();
    assert!(!d.buy(WATSON));
    assert!(d.buy(BELVILLE));
    assert!(!d.buy(BELVILLE));
    assert!(d.has(BELVILLE) && !d.has(EAST_GRACE));
    assert!(Site::Way(BELVILLE).owns_with(|_| false, &d));
    assert!(!Site::Way(BELVILLE).owns_with(|_| true, &Deeds::default()));
    assert!(Site::Way(WATSON).owns_with(|k| k == WATSON, &Deeds::default()));
}

#[test]
fn new_deeds_use_independent_doors_and_furnished_rooms() {
    for (i, key, price) in [
        (29, EAST_GRACE, 395_000),
        (30, MOTOR_LODGE, 35_000),
        (31, SKY_LOFT, 1_800_000),
        (32, STAR_POINT, 1_650_000),
        (33, CUBA_UPSTAIRS, 65_000),
    ] {
        let w = &WAYS[i];
        assert_eq!(w.key, key);
        assert!(is_deed(key) && is_home(w));
        let cat = Catalog::bundled();
        let cfg = Config::new(&cat);
        assert_eq!(
            home_price_setting(key).and_then(|k| cfg.price(k)),
            Some(price)
        );
        for other in WAYS.iter().filter(|o| is_home(o) && o.key != key) {
            let d = w.door();
            assert!(
                flat(
                    [d[0], d[1], d[2]],
                    [other.door()[0], other.door()[1], other.door()[2]]
                ) > DOOR_NEAR * 2.0
            );
            assert_ne!(w.inside(), other.inside());
        }
    }
    // Way indices are saved in pack and main-home keys: the order is v7's.
    assert_eq!(way_of(BELVILLE), Some(28));
    assert_eq!(way_of(PENTHOUSE), Some(18));
    assert_eq!(way_of(0x23c5_7523), Some(27));
    assert_eq!(WAYS[27].kind, Kind::Business);
    assert!(!is_home(&WAYS[27]));
    assert_eq!(WAYS.iter().filter(|w| w.kind == Kind::Garage).count(), 18);
    assert_eq!(WAYS.iter().filter(|w| is_home(w)).count(), 15);
}

#[test]
fn belville_is_one_priced_home_outside_the_native_inventory() {
    let w = &WAYS[28];
    assert_eq!(w.key, BELVILLE);
    assert_eq!(w.name, "RASPUTIN's vacation home");
    assert!(is_home(w));
    assert_eq!(WAYS.iter().filter(|w| w.key == BELVILLE).count(), 1);
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    assert_eq!(
        home_price_setting(BELVILLE).and_then(|k| cfg.price(k)),
        Some(475_000)
    );
    assert!(home_price_setting(0x03a8_c82a).is_none());
}

#[test]
fn a_furnished_room_leads_into_its_own_place_and_garages_derive_theirs() {
    // The condo's door lands at its room's `enter`, not 1.5 m from the lobby.
    let condo = way(VICE_SEVEN_CONDO);
    assert_eq!(condo.inside(), [1361.3, 1382.95, 12.3, 0.0]);
    assert_eq!(
        room::home_inside(VICE_SEVEN_CONDO),
        Some([1361.3, 1382.95, 12.3, 0.0])
    );
    assert_eq!(
        room::home_inside(BELVILLE),
        None,
        "only the condo's room names where its door lands"
    );
    assert_eq!(way(BELVILLE).inside(), [-1444.20, 2990.02, 15.24, 0.0]);
    assert_eq!(room::home_inside(0x03a8_c82a), None);
    let garage = &WAYS[14];
    let d = garage.door();
    // 1 m outside the map point, facing away from the interior, half a metre up.
    assert!(
        (d[0] + 978.27).abs() < 0.01
            && (d[1] - 1383.35).abs() < 0.01
            && (d[2] - 5.55).abs() < 0.001
    );
    assert!(
        (d[3] - 360.0).abs() < 1.0,
        "facing south, away from the interior: {}",
        d[3]
    );
    let i = garage.inside();
    // 1.5 m in from the map point, facing in.
    assert!(
        (i[0] + 978.27).abs() < 0.01
            && (i[1] - 1380.85).abs() < 0.01
            && (i[2] - 5.55).abs() < 0.001
    );
    assert!((i[3] - 180.0).abs() < 1.0);
    assert_eq!(class_of(0xba1c_a319), Class::Luxury);
    assert!(
        motel(MOTOR_LODGE) && !motel(BAYSIDE) && upper_home(STAR_POINT) && !upper_home(CONDKEY)
    );
}

const CONDKEY: u32 = VICE_SEVEN_CONDO;

#[test]
fn classes_follow_the_designers_table() {
    assert_eq!(class_of(TRAILER), Class::Budget);
    assert_eq!(class_of(KEY_LENTO_HOUSE), Class::Mid);
    assert_eq!(class_of(BEACH_HOUSE), Class::Upper);
    assert_eq!(class_of(PENTHOUSE), Class::Luxury);
    assert_eq!(class_of(SKY_LOFT), Class::Luxury);
}

#[test]
fn helpers_print_as_v7_does() {
    assert_eq!(money(1_800), "$1,800");
    assert_eq!(money(0), "$0");
    assert_eq!(money(4_294_967_296), "$4,294,967,296");
    assert_eq!(clock_text(0, 5), "12:05 am");
    assert_eq!(clock_text(12, 54), "12:54 pm");
    assert_eq!(clock_text(20, 0), "8:00 pm");
    assert_eq!(count(1, "minute", "minutes"), "1 minute");
    assert_eq!(count(45, "minute", "minutes"), "45 minutes");
    assert_eq!(lower("TV"), "TV");
    assert_eq!(lower("53 lb kettlebell"), "53 lb kettlebell");
    assert_eq!(lower("Snack machine"), "snack machine");
    assert_eq!(joaat("larp_home_sleep"), 0x98b2_4d3b);
    assert_eq!(joaat("rel_player_ally"), 0xa448_ef1c);
}
