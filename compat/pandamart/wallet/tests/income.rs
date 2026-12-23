use pandamart_core::{Catalog, Config};
use pandamart_wallet::*;

const COFFEE: &str = "bump_and_grind_coffee_price";
const WASH: &str = "ron_car_wash_price";
const COMPANY: &str = "pandamart_price";
const T1: &str = "bump_and_grind_coffee_upgrade_1";
const T2: &str = "bump_and_grind_coffee_upgrade_2";
const SAFE: &str = "bump_and_grind_coffee_night_safe";
const DAY: u64 = 86_400;

#[test]
fn tier_order_part_days_safe_and_clock_rewind() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let mut w = Wallet::funded(
        1,
        Funds {
            cash: 10,
            buckme: 1,
        },
    )
    .unwrap();
    assert_eq!(
        w.buy(&cfg, SAFE, Prices::Free, DAY),
        Err(Error::Prerequisite)
    );
    w.buy(&cfg, COFFEE, Prices::Free, DAY).unwrap();
    assert_eq!(w.buy(&cfg, T2, Prices::Free, DAY), Err(Error::Prerequisite));
    for key in [T1, T2, SAFE] {
        w.buy(&cfg, key, Prices::Free, DAY).unwrap();
    }
    let half = DAY + DAY / 2;
    assert_eq!(w.takings(&cfg, COFFEE, half).unwrap().waiting, 675);
    assert_eq!(w.payday(&cfg, half), Err(Error::NothingDue));
    assert_eq!(w.payday(&cfg, half + DAY).unwrap().after.buckme, 1351);
    assert_eq!(w.takings(&cfg, COFFEE, half + DAY).unwrap().waiting, 675);
    assert_eq!(w.payday(&cfg, DAY), Err(Error::NothingDue));
    assert_eq!(w.payday(&cfg, half + DAY), Err(Error::NothingDue));
    assert_eq!(w.payday(&cfg, 10 * DAY).unwrap().after.buckme, 6751);
    assert_eq!(w.payday(&cfg, 10 * DAY), Err(Error::NothingDue));
}

#[test]
fn only_confirmed_credit_is_settled_in_catalogue_order_company_last() {
    let catalog = Catalog::bundled();
    let mut cfg = Config::new(&catalog);
    let mut w = Wallet::funded(
        1,
        Funds {
            cash: 8,
            buckme: LIMIT - 1000,
        },
    )
    .unwrap();
    for key in [COMPANY, WASH, COFFEE] {
        w.buy(&cfg, key, Prices::Free, DAY).unwrap();
    }
    let tx = w.payday(&cfg, 2 * DAY).unwrap();
    assert_eq!(
        tx.after,
        Funds {
            cash: 8,
            buckme: LIMIT
        }
    );
    assert_eq!(w.takings(&cfg, COFFEE, 2 * DAY).unwrap().due, 0);
    assert_eq!(w.takings(&cfg, WASH, 2 * DAY).unwrap().due, 1700);
    assert_eq!(w.takings(&cfg, COMPANY, 2 * DAY).unwrap().due, 2_500_000);
    assert_eq!(w.payday(&cfg, 2 * DAY), Err(Error::Full));
    cfg.parse("ron_car_wash_per_day=0\npandamart_per_day=0", &mut |_| {});
    w.buy(&cfg, "dog", Prices::Normal, 2 * DAY).unwrap();
    assert_eq!(w.payday(&cfg, 2 * DAY).unwrap().after.buckme, LIMIT - 1300);
    assert_eq!(w.payday(&cfg, 2 * DAY), Err(Error::NothingDue));
}

#[test]
fn maximum_rate_days_and_tiers_have_wide_intermediates() {
    let catalog = Catalog::bundled();
    let mut cfg = Config::new(&catalog);
    cfg.parse(
        "takings_wait_days=31\ntakings_rise_percent=500\nbump_and_grind_coffee_per_day=10000001",
        &mut |_| {},
    );
    let mut w = Wallet::new(1);
    for key in [COFFEE, T1, T2] {
        w.buy(&cfg, key, Prices::Free, 1).unwrap();
    }
    assert_eq!(
        w.takings(&cfg, COFFEE, u64::MAX).unwrap().due,
        2_700_000_000
    );
    assert_eq!(w.payday(&cfg, u64::MAX), Err(Error::Inactive));
    assert_eq!(
        w.takings(&cfg, COFFEE, u64::MAX).unwrap().due,
        2_700_000_000
    );
}

#[test]
fn every_v7_deed_and_legal_upgrade_matches_the_shipped_ini() {
    use pandamart_core::TABLE;
    let catalog = Catalog::bundled();
    let mut cfg = Config::new(&catalog);
    let report = cfg.parse(include_str!("../../tests/pandamart.ini"), &mut |_| {});
    assert_eq!(report.faults, 0);
    let mut w = Wallet::funded(1, Funds { cash: 0, buckme: 1 }).unwrap();
    let mut deeds = 0;
    let mut upgrades = 0;
    for t in TABLE
        .iter()
        .filter(|s| s.unit == "dollars" && matches!(s.section, "businesses" | "business_upgrades"))
    {
        w.buy(&cfg, t.key, Prices::Free, 1).unwrap();
        assert_eq!(w.offer(&cfg, t.key), Ok(Offer::Owned));
        assert_eq!(w.sell(t.key), Err(Error::Permanent));
        if t.section == "businesses" {
            deeds += 1;
            let rate = t.key.strip_suffix("_price").unwrap().to_owned() + "_per_day";
            let row = TABLE.iter().find(|r| r.key == rate).unwrap();
            assert_eq!(
                w.takings(&cfg, t.key, DAY + 1).unwrap().due,
                cfg.get(row.id) as u32
            );
        } else {
            upgrades += 1;
        }
    }
    assert_eq!((deeds, upgrades), (15, 42));
}

#[test]
fn storefront_collection_takes_the_quote_once_and_keeps_what_does_not_fit() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let mut w = Wallet::funded(
        1,
        Funds {
            cash: 0,
            buckme: LIMIT - 400,
        },
    )
    .unwrap();
    w.buy(&cfg, COFFEE, Prices::Free, DAY).unwrap();
    let at = DAY + DAY / 2;
    assert_eq!(w.collect(&cfg, COFFEE, 449, at), Err(Error::Stale));
    assert_eq!(w.collect(&cfg, COMPANY, 1, at), Err(Error::Unknown));
    assert_eq!(w.collect(&cfg, WASH, 0, at), Err(Error::NotOwned));
    let tx = w.collect(&cfg, COFFEE, 450, at).unwrap();
    assert_eq!((tx.kind, tx.after.buckme), (Kind::Income, LIMIT));
    assert_eq!(w.takings(&cfg, COFFEE, at).unwrap().waiting, 50);
    assert_eq!(w.collect(&cfg, COFFEE, 50, at), Err(Error::Full));
    assert_eq!(w.collect(&cfg, COFFEE, 450, at), Err(Error::Stale));
    assert_eq!(w.takings(&cfg, COFFEE, at).unwrap().waiting, 50);
}

#[test]
fn income_without_a_buckme_stack_goes_to_cash_and_dates_start_once() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let mut w = Wallet::new(1);
    w.buy(&cfg, COFFEE, Prices::Free, 0).unwrap();
    assert_eq!(w.takings(&cfg, COFFEE, 5 * DAY).unwrap().waiting, 0);
    w.start_dates(5 * DAY);
    w.start_dates(9 * DAY);
    assert_eq!(w.due(&cfg, 6 * DAY), 900);
    assert_eq!(w.receive(0), Err(Error::NothingDue));
    let tx = w.collect(&cfg, COFFEE, 900, 6 * DAY).unwrap();
    assert_eq!((tx.after.cash, tx.after.buckme), (tx.before.cash + 900, 0));
    assert_eq!(w.business_terms(&cfg, COFFEE), Ok((900, 2)));
}
