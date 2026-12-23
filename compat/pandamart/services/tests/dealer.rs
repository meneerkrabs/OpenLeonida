//! Call the truck, buy at the window: ammunition cap, closet checks, failed grants and refunds.
mod common;
use common::*;
use pandamart_core::dealer;
use pandamart_services::*;
use pandamart_wallet::{
    Error as Money, Funds, MuutatieAdapter, Session, Snapshot, Wallet, WriteError,
};

fn garment(character: u32) -> u32 {
    dealer()
        .find(|p| item(p) == Item::Garment && available(p, character))
        .unwrap()
        .id
}

fn cash(r: &Rig) -> u32 {
    r.wallet.funds().cash
}

#[test]
fn a_weapon_is_bought_at_the_window_and_verified_in_the_inventory() {
    let mut r = rig();
    r.open_counter();
    r.buy(PISTOL);
    r.run(2_000);
    assert_eq!(r.bag.weapons, [PISTOL]);
    assert_eq!(
        r.notices(),
        [DealerNotice::Bought {
            id: PISTOL,
            paid: 450
        }]
    );
    assert_eq!(cash(&r), 2_000_000 - 450);
}

#[test]
fn nothing_can_be_bought_away_from_the_window() {
    let mut r = rig();
    r.open_counter();
    r.scene.player = [200.0, 0.0, 3.0];
    r.run(2_000);
    assert!(!r.services.counter_open());
    for key in [Key::Confirm, Key::Confirm, Key::Confirm] {
        r.key(key);
    }
    assert!(r.bag.asked.is_empty());
    assert_eq!(cash(&r), 2_000_000);
}

#[test]
fn a_menu_or_a_vehicle_keeps_the_counter_shut() {
    let mut r = rig();
    r.open_counter();
    r.menu_open = true;
    r.step();
    assert!(!r.services.counter_open());
    r.menu_open = false;
    r.run(2_000);
    r.in_vehicle = true;
    r.press = Some(Channel::Dealer);
    r.step();
    assert!(!r.services.counter_open());
}

#[test]
fn ammunition_stops_at_the_cap_and_needs_a_firearm() {
    let mut r = rig();
    r.open_counter();
    r.buy(ROUNDS);
    assert_eq!(r.notices(), [DealerNotice::Declined(Declined::NoFirearm)]);
    r.bag.weapons.push(PISTOL);
    r.bag.rounds = 97;
    r.key(Key::Confirm);
    r.key(Key::Confirm);
    assert_eq!(
        r.notices().last(),
        Some(&DealerNotice::Declined(Declined::NoRoom))
    );
    assert_eq!(cash(&r), 2_000_000);
    r.bag.rounds = 96;
    r.key(Key::Confirm);
    r.key(Key::Confirm);
    r.run(500);
    assert_eq!(r.bag.rounds, 120);
    assert_eq!(cash(&r), 2_000_000 - 45);
}

#[test]
fn an_owned_item_or_an_ambiguous_closet_is_refused_before_payment() {
    let mut r = rig();
    let id = garment(JASON);
    r.bag.closet_unknown = true;
    r.open_counter();
    r.buy(id);
    assert_eq!(
        r.notices(),
        [DealerNotice::Declined(Declined::CannotVerify)]
    );
    r.bag.closet_unknown = false;
    r.bag.closet.push(id);
    r.key(Key::Confirm);
    r.key(Key::Confirm);
    assert_eq!(
        r.notices().last(),
        Some(&DealerNotice::Declined(Declined::Owned))
    );
    assert_eq!(cash(&r), 2_000_000);
    assert!(r.bag.asked.is_empty());
}

#[test]
fn each_protagonist_sees_only_his_or_her_wardrobe() {
    for (character, garments, watches) in [(JASON, 57, 16), (LUCIA, 43, 11)] {
        let mine = || dealer().filter(move |p| available(p, character));
        assert_eq!(mine().count(), 71 + garments);
        assert_eq!(mine().filter(|p| p.category == "Watches").count(), watches);
    }
    let mut r = rig();
    r.character = LUCIA;
    r.open_counter();
    r.buy(garment(LUCIA));
    r.run(2_000);
    assert_eq!(r.bag.closet, [garment(LUCIA)]);
}

#[test]
fn a_character_switch_closes_the_counter() {
    let mut r = rig();
    r.open_counter();
    r.character = LUCIA;
    r.step();
    assert!(!r.services.counter_open());
}

#[test]
fn a_refused_grant_is_refunded_in_full() {
    let mut r = rig();
    r.bag.refuse = true;
    r.open_counter();
    r.buy(PISTOL);
    r.run(8_000);
    assert_eq!(
        r.notices(),
        [DealerNotice::Returned {
            id: PISTOL,
            amount: 450
        }]
    );
    assert_eq!(cash(&r), 2_000_000);
    assert!(r.bag.weapons.is_empty());
}

#[test]
fn a_pending_grant_is_neither_refunded_nor_repeated() {
    let mut r = rig();
    r.bag.pending = true;
    r.open_counter();
    r.buy(PISTOL);
    r.run(60_000);
    assert!(r.services.order_pending());
    assert_eq!(cash(&r), 2_000_000 - 450);
    assert_eq!(r.bag.asked, [PISTOL]);
    r.bag.pending = false;
    r.run(3_000);
    assert!(!r.services.order_pending());
    assert_eq!(cash(&r), 2_000_000 - 450);
}

/// Accepts the charge, then refuses or loses every payment in.
struct Flaky {
    snapshot: Snapshot,
    writes: u32,
    answer: WriteError,
}
impl MuutatieAdapter for Flaky {
    fn read(&mut self) -> Result<Snapshot, Money> {
        Ok(self.snapshot)
    }
    fn compare_write(&mut self, _: Snapshot, target: Funds) -> Result<Snapshot, WriteError> {
        self.writes += 1;
        if target.cash > self.snapshot.funds.cash {
            return Err(self.answer);
        }
        self.snapshot.funds = target;
        Ok(self.snapshot)
    }
}

#[test]
fn a_refund_that_cannot_be_paid_stays_owed_and_an_uncertain_one_is_never_repeated() {
    for (answer, stays) in [(WriteError::Refused, true), (WriteError::Uncertain, false)] {
        let session = Session {
            profile: 77,
            generation: 0,
        };
        let wallet = Wallet::connect(
            session,
            Flaky {
                snapshot: Snapshot {
                    session,
                    funds: Funds {
                        cash: 10_000,
                        buckme: 0,
                    },
                },
                writes: 0,
                answer,
            },
        )
        .unwrap();
        let mut r = funded(wallet);
        r.bag.refuse = true;
        r.services.ask_dealer().unwrap();
        r.until(60_000, |r| {
            r.services.visit_phase() == Some(VisitPhase::Trading)
        });
        let p = r.thing("stockade").unwrap().1.body.pos;
        r.scene.player = [p[0] + 2.0, p[1], p[2] + 0.5];
        r.step();
        r.press = Some(Channel::Dealer);
        r.step();
        r.buy(PISTOL);
        r.run(30_000);
        assert!(r.services.order_pending());
        assert_eq!(r.wallet.funds().cash, 9_550);
        assert_eq!(
            r.notices(),
            [DealerNotice::Owed {
                id: PISTOL,
                amount: 450
            }]
        );
        assert_eq!(r.wallet.frozen(), !stays);
    }
}

#[test]
fn not_enough_money_orders_nothing() {
    let mut r = funded(
        Wallet::funded(
            77,
            Funds {
                cash: 100,
                buckme: 0,
            },
        )
        .unwrap(),
    );
    r.open_counter();
    r.buy(PISTOL);
    assert!(matches!(
        r.notices()[..],
        [DealerNotice::Declined(Declined::Payment(Money::Short(_)))]
    ));
    assert!(r.bag.asked.is_empty());
}

#[test]
fn dismissing_or_losing_the_truck_hands_the_pair_back() {
    let mut r = rig();
    r.open_counter();
    r.services.ask_dealer().unwrap();
    r.step();
    assert!(r.services.visit_phase().is_none());
    assert!(!r.services.counter_open());
    assert!(r.heard("Dealer dismissed."));
    assert_eq!(r.count(|i| matches!(i, Intent::NoLongerNeeded(_))), 2);
    assert_eq!(r.count(|i| matches!(i, Intent::Delete(_))), 0);
}

#[test]
fn a_dispatch_that_never_answers_times_out() {
    let mut r = rig();
    r.scene.stuck_spawns = true;
    r.services.ask_dealer().unwrap();
    r.run(40_000);
    assert!(r.heard("Dealer dispatch timed out."), "{:?}", r.said);
    assert!(r.services.visit_phase().is_none());
}

#[test]
fn a_blocked_street_spawns_no_truck() {
    let mut r = rig();
    r.scene.blocked = true;
    r.services.ask_dealer().unwrap();
    r.run(10_000);
    assert!(
        r.heard("No clear lane. Try another street."),
        "{:?}",
        r.said
    );
    assert_eq!(r.count(|i| matches!(i, Intent::Spawn { .. })), 0);
}
