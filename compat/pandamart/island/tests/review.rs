//! Regressions from the comparison of this crate with PandaMart v7.
mod common;

use common::*;
use pandamart_island::couriers::Leg;
use pandamart_island::*;

const SITE: Point = deed::SITE;
const BACK: Point = [
    couriers::SAFE[0] + 0.7,
    couriers::SAFE[1] - 1.05,
    couriers::SAFE[2] + 1.0,
];

/// The complete island with stock sold and the safe standing.
fn sold() -> Rig {
    let mut r = tycoon();
    r.island();
    r.stock(1);
    r.island.sell(&mut r.empire, at(r.ms), true, &r.cfg);
    r.run(SITE, 8_000, 100);
    assert!(r.island.couriers.safe_ready(OWNER.generation));
    r
}

/// Runs in the hall until the trip satisfies `when`.
fn until(r: &mut Rig, when: impl Fn(&couriers::Trip) -> bool) -> couriers::Trip {
    for _ in 0..3_000 {
        r.run(HALL, 16, 16);
        if let Some(t) = r.island.couriers.trip.as_ref().filter(|t| when(t)) {
            return t.clone();
        }
    }
    panic!("the trip never got there");
}

#[test]
fn entering_the_villa_keeps_the_vault_standing() {
    let mut r = sold();
    r.ms += 500;
    r.tick(HALL);
    assert!(r.island.clearing.interior);
    assert!(r.island.couriers.safe_ready(OWNER.generation));
    assert!(r.island.sites.get(couriers::SAFE_SITE).is_some());
}

#[test]
fn the_porter_walks_back_to_the_landing_after_his_deposit() {
    let mut r = sold();
    let t = until(&mut r, |t| matches!(t.leg, Leg::Leaving(_)));
    let start = r.ms;
    while r
        .island
        .couriers
        .trip
        .as_ref()
        .is_some_and(|x| x.ped == t.ped)
    {
        r.run(HALL, 16, 16);
        assert!(r.ms - start < couriers::LEAVE_DEADLINE_MS, "he stood still");
    }
    assert!(r.world.log.contains(&Asked::Walk(t.ped, couriers::LANDING)));
    assert!(r.world.log.contains(&Asked::Deleted(t.ped)));
}

#[test]
fn a_missing_hand_or_an_absent_safe_does_not_end_the_frames() {
    let mut r = sold();
    until(&mut r, |t| t.leg == Leg::Walking);
    r.world.hand = None;
    r.frame(16);
    r.world.hand = Some([0.42, 0.0, 0.28]);
    assert!(!r.frame(16).is_empty());
    let ready = r.island.couriers.ready.take();
    assert!(r.frame(16).is_empty());
    r.island.couriers.ready = ready;
    assert!(!r.frame(16).is_empty());
}

#[test]
fn a_duffel_made_after_the_trip_stopped_is_deleted() {
    let mut r = sold();
    let t = until(&mut r, |t| t.bag_request.is_some());
    let task = t.bag_request.unwrap().task;
    for _ in 0..20 {
        r.ms += 100;
        r.tick_as(HALL, OWNER.generation + 1, true);
    }
    assert!(r.island.couriers.trip.is_none());
    assert!(!r.world.requests.contains_key(&task));
    assert_eq!(r.world.prop_count(), 0);
}

#[test]
fn a_recycled_porter_handle_is_never_deleted() {
    let mut r = sold();
    let t = until(&mut r, |t| t.leg == Leg::Walking);
    r.world.remove_ped(t.ped);
    r.world.add_bystander(t.ped);
    r.run(HALL, 500, 100);
    assert!(r.world.has_ped(t.ped));
}

#[test]
fn the_patrol_waits_without_a_maker_and_is_set_up_again_on_a_new_one() {
    let mut r = tycoon();
    r.island();
    r.run(SITE, 6_000, 100);
    let relations = |r: &mut Rig| {
        r.ms += 400;
        r.tick(SITE)
            .iter()
            .filter(|i| matches!(i, Intent::Relation(..)))
            .count()
    };
    assert_eq!(relations(&mut r), 0);
    r.world.maker = None;
    r.ms += 400;
    let out = r.tick(AWAY);
    assert!(!out.iter().any(|i| matches!(i, Intent::DeletePed(_))));
    r.world.maker = Some(4);
    assert_eq!(relations(&mut r), 3);
    assert_eq!(relations(&mut r), 0);
}

#[test]
fn leaving_the_vault_drops_the_visit_and_its_notice() {
    let mut r = rig(funded(100, 5_000));
    r.island();
    r.island.couriers.ready = Some(OWNER.generation);
    r.island.ledger.safe = 500;
    assert_eq!(r.hold(BACK), Line::Counting);
    assert!(r.deposit_wallet(BACK));
    r.island.ledger.safe = 300;
    r.ms += 100;
    r.prompt(HALL, false, false);
    assert!(r.out.contains(&Intent::Offer(None)));
    // A late bank answer has no visit left to write on.
    assert!(!r.island.visit.notice(Line::Waiting, r.ms, OWNER.generation));
    r.ms += 100;
    r.prompt(BACK, false, false);
    assert_eq!(r.line(), Some(Line::Collect(300)));
}

#[test]
fn a_receipt_names_its_bank() {
    let mut r = rig(funded(100, 5_000));
    r.island();
    r.island.couriers.ready = Some(OWNER.generation);
    r.island.ledger.safe = 500;
    let mut bank = SlowBank::default();
    assert_eq!(r.hold(BACK), Line::Counting);
    assert!(!r.deposit(BACK, &mut bank));
    if let Transfer::Pending(p) = &mut r.island.ledger.transfer {
        p.bank = pay::PRIMARY;
    }
    bank.answers.push(pay::Outcome::Credited(500));
    assert_eq!(
        r.island.settle(&mut bank, r.ms, OWNER.generation),
        Some(Line::PaidBank {
            paid: 500,
            rest: false
        })
    );
}

#[test]
fn a_damaged_courier_line_cannot_panic_the_load() {
    let mut ledger = Ledger::default();
    ledger.restore(&[format!("e courier op {} amount 5", i64::MIN)]);
    assert!(!ledger.waiting());
}
