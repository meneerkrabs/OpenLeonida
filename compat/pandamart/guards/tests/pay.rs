//! Hiring, wages, missed days, short money, dismissal and the save lines.
mod common;
use common::*;
use pandamart_guards::*;
use pandamart_wallet::{
    Error as Money, Funds, MuutatieAdapter, Prices, Session, Snapshot, Wallet, WriteError,
};

/// Loses the answer of every write after the first `self.1`.
struct Lossy(Snapshot, u32);
impl MuutatieAdapter for Lossy {
    fn read(&mut self) -> Result<Snapshot, Money> {
        Ok(self.0)
    }
    fn compare_write(&mut self, _: Snapshot, target: Funds) -> Result<Snapshot, WriteError> {
        if self.1 == 0 {
            return Err(WriteError::Uncertain);
        }
        self.1 -= 1;
        self.0.funds = target;
        Ok(self.0)
    }
}

#[test]
fn an_unconfirmed_wage_write_is_not_asked_again() {
    let session = Session {
        profile: 77,
        generation: 1,
    };
    let funds = Funds {
        cash: 100_000,
        buckme: 0,
    };
    let mut r = rig(0);
    let mut wallet = Wallet::connect(session, Lossy(Snapshot { session, funds }, 1)).unwrap();
    let f = r.frame();
    let cfg = r.cfg;
    r.guards
        .hire(f, true, 0, r.epoch, &cfg, &mut wallet, Prices::Normal)
        .unwrap();
    r.guards
        .money_tick(f, true, r.epoch + 2 * DAY, &cfg, &mut wallet, &mut r.out);
    assert!(wallet.frozen());
    assert_eq!(r.guards.paid_day(), 102);
    r.guards
        .money_tick(f, true, r.epoch + 3 * DAY, &cfg, &mut wallet, &mut r.out);
    assert_eq!(r.guards.paid_day(), 102, "a frozen wallet leaves it owed");
    assert_eq!(r.guards.count(), 1);
}

#[test]
fn hiring_charges_once_fills_three_slots_and_refuses_a_fourth() {
    let mut r = rig(200_000);
    assert_eq!(r.hire(0), Ok(0));
    assert_eq!(r.hire(1), Ok(1));
    assert_eq!(r.hire(2), Ok(2));
    assert_eq!(r.hire(0), Err(Refusal::Full));
    assert_eq!(r.hire(3), Err(Refusal::Unknown));
    assert_eq!(r.wallet.funds().cash, 200_000 - 5_000 - 20_000 - 75_000);
    assert_eq!(r.guards.paid_day(), 100);
}

#[test]
fn a_hire_that_cannot_be_paid_adds_nobody() {
    let mut r = rig(4_999);
    assert!(matches!(r.hire(0), Err(Refusal::Payment(Money::Short(1)))));
    assert_eq!(r.guards.count(), 0);
    assert!(r.guards.save_lines().is_empty());
}

#[test]
fn a_midnight_takes_one_day_and_missed_days_at_most_seven() {
    let mut r = rig(100_000);
    r.hire(0).unwrap();
    r.wages();
    assert_eq!(r.wallet.funds().cash, 95_000);
    r.epoch += DAY;
    r.wages();
    r.wages();
    assert_eq!(r.wallet.funds().cash, 94_750);
    r.epoch += 30 * DAY;
    r.wages();
    assert_eq!(r.wallet.funds().cash, 94_750 - 7 * 250);
    assert_eq!(r.guards.paid_day(), 131);
}

#[test]
fn a_clock_behind_owes_nothing() {
    let mut r = rig(100_000);
    r.hire(0).unwrap();
    r.epoch -= 20 * DAY;
    r.wages();
    assert_eq!((r.wallet.funds().cash, r.guards.paid_day()), (95_000, 80));
}

#[test]
fn short_wages_lose_the_dearest_first_and_ask_the_rest_again() {
    let mut r = rig(100_000 + 1_100);
    for t in [0, 2, 1] {
        r.hire(t).unwrap();
    }
    r.epoch += DAY;
    r.wages();
    // $3,500 owed with $1,100: the contractor in slot 2 goes, then $1,000 is paid.
    assert_eq!(r.guards.hired(), [Some(0), None, Some(1)]);
    assert_eq!(r.wallet.funds().cash, 1_100);
    r.wages();
    assert_eq!(r.wallet.funds().cash, 100);
    r.epoch += DAY;
    r.wages();
    assert_eq!(r.guards.hired(), [Some(0), None, None]);
    r.wages();
    assert_eq!(r.guards.hired(), [None; CAP]);
    assert_eq!(r.wallet.funds().cash, 100);
}

#[test]
fn dismissal_stops_the_wage() {
    let mut r = rig(100_000);
    r.hire(0).unwrap();
    let f = r.frame();
    assert_eq!(r.guards.dismiss(f, true, 1), Err(Refusal::NotHired));
    assert_eq!(r.guards.dismiss(f, true, 9), Err(Refusal::NotHired));
    r.guards.dismiss(f, true, 0).unwrap();
    r.epoch += DAY;
    r.wages();
    assert_eq!(r.wallet.funds().cash, 95_000);
    assert_eq!(r.guards.toggle_wait(f, true), Err(Refusal::NoGuards));
}

#[test]
fn a_stale_generation_changes_nothing() {
    let mut r = rig(100_000);
    r.hire(0).unwrap();
    let mut f = r.frame();
    f.owner.generation += 1;
    assert_eq!(r.guards.dismiss(f, true, 0), Err(Refusal::NotReady));
    r.epoch += DAY;
    r.guards
        .money_tick(f, true, r.epoch, &r.cfg, &mut r.wallet, &mut r.out);
    assert_eq!(r.out, [Intent::Offer(None)]);
    assert_eq!(r.wallet.funds().cash, 95_000);
}

#[test]
fn save_lines_are_v7s_and_read_back() {
    let mut r = rig(200_000);
    r.hire(2).unwrap();
    r.hire(0).unwrap();
    let f = r.frame();
    r.guards.toggle_wait(f, true).unwrap();
    let lines = r.guards.save_lines();
    assert_eq!(
        lines,
        [
            "g 1 3 # Private contractor",
            "g 2 1 # Doorman",
            "g paid 100 1"
        ]
    );
    let mut g = Guards::new(OWNER);
    let mut odd = lines.clone();
    odd.extend(["g 4 1".into(), "g 3 9".into(), "b 1 2 3".into()]);
    g.restore(OWNER, &odd);
    assert_eq!(g.hired(), [Some(2), Some(0), None]);
    assert_eq!((g.paid_day(), g.waiting()), (100, true));
}

#[test]
fn lines_show_one_at_a_time_for_six_seconds() {
    let mut r = rig(100_000);
    r.hire(0).unwrap();
    let f = r.frame();
    r.guards.dismiss(f, true, 0).unwrap();
    r.wages();
    assert!(matches!(
        r.out[0],
        Intent::Offer(Some(Notice::Hired { .. }))
    ));
    r.ms += 6_000;
    r.wages();
    assert!(matches!(
        r.out[0],
        Intent::Offer(Some(Notice::Dismissed { .. }))
    ));
    r.ms += 6_000;
    r.wages();
    assert_eq!(r.out, [Intent::Offer(None)]);
}
