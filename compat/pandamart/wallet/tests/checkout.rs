use pandamart_core::{Catalog, Config};
use pandamart_wallet::*;

#[test]
fn price_uses_ini_bounds_and_free_does_not_invent_an_item() {
    let catalog = Catalog::bundled();
    let mut cfg = Config::new(&catalog);
    assert_eq!(Prices::Normal.quote(&cfg, "cruise_ship"), Ok(15_000_000));
    let report = cfg.parse("cat = -3\ndog = 1000000001\nbanshee = 0", &mut |_| {});
    assert_eq!(report.faults, 2);
    assert_eq!(Prices::Normal.quote(&cfg, "cat"), Ok(0));
    assert_eq!(Prices::Normal.quote(&cfg, "DOG"), Ok(1_000_000_000));
    assert_eq!(Prices::Normal.quote(&cfg, "banshee"), Ok(0));
    assert_eq!(Prices::Free.quote(&cfg, "dog"), Ok(0));
    for key in ["no_such_key", "takings_wait_days"] {
        assert_eq!(Prices::Free.quote(&cfg, key), Err(Error::Unknown));
    }
}

#[test]
fn exact_shortfall_does_not_spend_or_leave_an_order() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let mut wallet = Wallet::new(1);
    assert_eq!(
        wallet.funds(),
        Funds {
            cash: 3000,
            buckme: 0
        }
    );
    let err = wallet
        .buy(&cfg, "cruise_ship", Prices::Normal, 1)
        .unwrap_err();
    assert_eq!(err, Error::Short(14_997_000));
    assert_eq!(
        err.to_string(),
        "Not enough money. You are $14,997,000 short."
    );
    assert_eq!(
        Error::Short(1).to_string(),
        "Not enough money. You are $1 short."
    );
    assert_eq!(wallet.count("cruise_ship"), 0);
    assert_eq!(wallet.log().len(), 0);
    let receipt = wallet.buy(&cfg, "Dog", Prices::Normal, 1).unwrap();
    assert_eq!(receipt.before.cash, 3000);
    assert_eq!(receipt.after.cash, 0);
    assert_eq!(wallet.count("dog"), 1);
    assert_eq!(wallet.log().next(), Some(&receipt));
    assert_eq!(
        wallet.buy(&cfg, "dog", Prices::Normal, 1),
        Err(Error::Owned)
    );
    assert_eq!(wallet.log().len(), 1);
}

#[test]
fn buy_another_refunds_one_receipt_at_a_time_not_the_current_quote() {
    let catalog = Catalog::bundled();
    let mut cfg = Config::new(&catalog);
    cfg.parse("banshee=123", &mut |_| {});
    let mut w = Wallet::new(1);
    w.buy(&cfg, "banshee", Prices::Normal, 1).unwrap();
    assert_eq!(w.offer(&cfg, "Banshee"), Ok(Offer::BuyAnother));
    cfg.parse("banshee=0", &mut |_| {});
    w.buy(&cfg, "BANSHEE", Prices::Normal, 1).unwrap();
    assert_eq!(w.count("banshee"), 2);
    cfg.parse("banshee=4000", &mut |_| {});
    assert_eq!(w.sell("Banshee").unwrap().after.cash, 2877);
    assert_eq!(w.sell("banshee").unwrap().after.cash, 3000);
    assert_eq!(w.sell("banshee"), Err(Error::NotOwned));
    assert_eq!(w.offer(&cfg, "Banshee"), Ok(Offer::Buy));
    assert_eq!(w.log().len(), 4);
}

#[test]
fn cruise_upgrades_need_the_non_refundable_deed_even_in_free_mode() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let mut w = Wallet::new(1);
    assert_eq!(
        w.buy(&cfg, "cruise_crew", Prices::Free, 1),
        Err(Error::Prerequisite)
    );
    w.buy(&cfg, "cruise_ship", Prices::Free, 1).unwrap();
    assert_eq!(w.offer(&cfg, "CRUISE_SHIP"), Ok(Offer::Owned));
    w.buy(&cfg, "cruise_crew", Prices::Free, 1).unwrap();
    assert_eq!(w.sell("cruise_ship"), Err(Error::Permanent));
    assert_eq!(w.sell("cruise_crew"), Err(Error::Permanent));
    assert_eq!(w.funds().cash, 3000);
}

#[test]
fn buckme_never_opens_an_absent_stack_or_spills_past_the_cap() {
    let mut w = Wallet::new(1);
    assert_eq!(w.deposit(1), Err(Error::Inactive));
    assert!(matches!(
        Wallet::funded(
            1,
            Funds {
                cash: 7,
                buckme: 1_000_000_001
            }
        ),
        Err(Error::InvalidFunds)
    ));
    let mut w = Wallet::funded(
        1,
        Funds {
            cash: 7,
            buckme: 399_999,
        },
    )
    .unwrap();
    let tx = w.deposit(u64::MAX).unwrap();
    assert_eq!(
        tx.after,
        Funds {
            cash: 7,
            buckme: 1_000_000_000
        }
    );
    assert_eq!(tx.kind, Kind::Deposit);
    assert_eq!(w.deposit(1), Err(Error::Full));
    assert_eq!(w.deposit(0), Err(Error::NothingDue));
    assert_eq!(w.log().len(), 1);
}

#[test]
fn split_charge_keeps_the_last_dollar_and_never_partially_refunds() {
    let catalog = Catalog::bundled();
    let mut cfg = Config::new(&catalog);
    cfg.parse("banshee=400001", &mut |_| {});
    let mut w = Wallet::funded(
        1,
        Funds {
            cash: 2,
            buckme: 399_999,
        },
    )
    .unwrap();
    assert_eq!(
        w.buy(&cfg, "banshee", Prices::Normal, 1),
        Err(Error::Short(2))
    );
    w.deposit(1).unwrap();
    let before = w.funds();
    w.buy(&cfg, "banshee", Prices::Normal, 1).unwrap();
    assert_eq!(w.funds(), Funds { cash: 0, buckme: 1 });
    assert_eq!(w.sell("banshee").unwrap().after, before);
    w.buy(&cfg, "banshee", Prices::Normal, 1).unwrap();
    w.deposit(u64::MAX).unwrap();
    assert_eq!(w.sell("banshee"), Err(Error::Full));
    assert_eq!(w.count("banshee"), 1);
    assert_eq!(w.funds().cash, 0);
}

#[test]
fn charge_pays_the_quote_once_without_an_order_or_ownership() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let mut w = Wallet::funded(
        1,
        Funds {
            cash: 150_000,
            buckme: 0,
        },
    )
    .unwrap();
    let tx = w.charge(&cfg, "yacht_deckhand").unwrap();
    assert!(matches!(tx.kind, Kind::Charge(k) if k.name() == "yacht_deckhand"));
    assert_eq!(
        tx.after,
        Funds {
            cash: 110_000,
            buckme: 0
        }
    );
    assert_eq!(w.count("yacht_deckhand"), 0);
    assert_eq!(w.offer(&cfg, "yacht_deckhand"), Ok(Offer::Buy));
    assert_eq!(w.sell("yacht_deckhand"), Err(Error::NotOwned));
    // The yacht keeps the ownership per hull; the ledger only pays, so a second ask pays again.
    let tx = w.charge(&cfg, "Yacht_Bartender").unwrap();
    assert_eq!(
        tx.after,
        Funds {
            cash: 50_000,
            buckme: 0
        }
    );
    let tx = w.charge(&cfg, "yacht_steward").unwrap();
    assert_eq!(tx.after, Funds { cash: 0, buckme: 0 });
    assert_eq!(w.charge(&cfg, "yacht_sun_deck"), Err(Error::Short(30_000)));
    assert_eq!(w.charge(&cfg, "no_such_key"), Err(Error::Unknown));
    assert_eq!(w.charge(&cfg, "not a key"), Err(Error::Unknown));
    assert_eq!(w.funds(), Funds { cash: 0, buckme: 0 });
    assert_eq!(w.log().len(), 3);
    // The debit takes BuckMe first and keeps its $2 reserve, like every other charge.
    let mut s = Wallet::funded(
        1,
        Funds {
            cash: 10_000,
            buckme: 50_000,
        },
    )
    .unwrap();
    let tx = s.charge(&cfg, "yacht_steward").unwrap();
    assert_eq!(
        tx.after,
        Funds {
            cash: 9_998,
            buckme: 2
        }
    );
    assert_eq!(s.offer(&cfg, "yacht_steward"), Ok(Offer::Buy));
}
