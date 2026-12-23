//! Crew and deck purchases: the ask/pay/settle flow, the wallet charge without an order, the
//! shared deck spot, the live rows and the `y` state lines.
mod common;
use common::*;
use pandamart_core::{Catalog, Config};
use pandamart_wallet::{Kind, Wallet};
use pandamart_yachts::*;

fn owned(keys: &[u32]) -> Hired {
    let mut h = Hired::new(OWNER);
    h.observe(keys);
    h
}

fn buy(h: &mut Hired, w: &mut Wallet, cfg: &Config<'_>, ms: u64, k: u32) -> Receipt {
    h.ask(k, cfg).unwrap();
    h.pay(at(ms), cfg, w).unwrap();
    h.settle(at(ms + 1)).unwrap().unwrap()
}

#[test]
fn rows_are_hidden_until_the_yacht_is_owned() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let mut h = Hired::new(OWNER);
    let (live, hidden) = h.live(&cfg);
    assert!(live.is_empty());
    assert_eq!(hidden.len(), 15);
    assert!(!h.owned(0));
    h.observe(&[YACHTS[1].key, 0xdead_beef]);
    let (live, hidden) = h.live(&cfg);
    assert_eq!(hidden.len(), 8, "yakuruna's rows stay hidden");
    assert_eq!(live.len(), 7);
    assert_eq!(
        live[0],
        (key(1, CREW_PAGE), State::Page { done: 0, total: 3 })
    );
    assert_eq!(live[1], (key(1, 0), State::Offer(40_000)));
    assert_eq!(
        live[4],
        (key(1, DECK_PAGE), State::Page { done: 0, total: 2 })
    );
    assert_eq!(live[5], (key(1, PACK_BASE), State::Offer(30_000)));
}

#[test]
fn asking_checks_ownership_prior_hires_and_one_purchase_at_a_time() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let mut h = Hired::new(OWNER);
    assert_eq!(h.ask(key(0, 0), &cfg), Err(Note::NotOwned(0)));
    assert_eq!(
        h.ask(0x5943_0003, &cfg),
        Err(Note::NotOwned(0)),
        "not a row"
    );
    assert_eq!(h.ask(key(0, CREW_PAGE), &cfg), Err(Note::Crew { y: 0 }));
    h.observe(&[YACHTS[0].key]);
    let due = h.ask(key(0, 1), &cfg).unwrap();
    assert_eq!(
        due,
        Due {
            key: key(0, 1),
            y: 0,
            item: Item::Role(1),
            price: 60_000
        }
    );
    assert_eq!(h.buying(), Buying::Asked(key(0, 1)));
    assert_eq!(h.ask(key(0, 2), &cfg), Err(Note::Busy));
    let mut wallet = funded(100_000);
    h.pay(at(10), &cfg, &mut wallet).unwrap();
    assert_eq!(wallet.funds().cash, 40_000);
    let tx = wallet.log().next_back().unwrap();
    assert!(matches!(tx.kind, Kind::Charge(_)), "no order, no ownership");
    assert_eq!(wallet.count("yacht_bartender"), 0);
    assert_eq!(
        h.buying(),
        Buying::Paying {
            number: 1,
            key: key(0, 1),
            price: 60_000
        }
    );
    let (live, _) = h.live(&cfg);
    assert!(live.contains(&(key(0, 1), State::Paying)));
    assert_eq!(h.ask(key(0, 0), &cfg), Err(Note::Busy));
    let receipt = h.settle(at(11)).unwrap().unwrap();
    assert_eq!(
        receipt,
        Receipt {
            key: key(0, 1),
            y: 0,
            item: Item::Role(1),
            price: 60_000,
            gone: None,
            number: 1,
        }
    );
    assert!(h.crew(0, 1));
    assert!(!h.crew(0, 0));
    assert!(!h.crew(1, 1));
    assert_eq!(h.ask(key(0, 1), &cfg), Err(Note::Hired { y: 0, role: 1 }));
    assert_eq!(h.ask(key(1, 1), &cfg), Err(Note::NotOwned(1)));
    assert_eq!(h.settle(at(12)).unwrap(), None);
    let (live, _) = h.live(&cfg);
    assert!(live.contains(&(key(0, 1), State::Hired(1))));
    assert!(live.contains(&(key(0, CREW_PAGE), State::Page { done: 1, total: 3 })));
    // The same role on the other yacht is a second, independent charge: the ledger's
    // per-key ownership does not apply.
    h.observe(&[YACHTS[0].key, YACHTS[1].key]);
    h.ask(key(1, 1), &cfg).unwrap();
    assert_eq!(
        h.pay(at(13), &cfg, &mut wallet),
        Err(Error::Payment(pandamart_wallet::Error::Short(20_000)))
    );
    assert_eq!(h.buying(), Buying::Idle);
    assert!(!h.crew(1, 1));
    let mut wallet = funded(1_000_000);
    let r = buy(&mut h, &mut wallet, &cfg, 20, key(1, 1));
    assert_eq!(r.y, 1);
    assert!(h.crew(1, 1) && h.crew(0, 1));
    assert_eq!(wallet.log().len(), 1);
}

#[test]
fn a_short_balance_or_a_stale_owner_never_hires() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let mut h = owned(&[YACHTS[0].key]);
    let mut wallet = funded(50_000);
    h.ask(key(0, 1), &cfg).unwrap(); // $60,000
    assert_eq!(
        h.pay(at(1), &cfg, &mut wallet),
        Err(Error::Payment(pandamart_wallet::Error::Short(10_000)))
    );
    assert_eq!(h.buying(), Buying::Idle);
    assert_eq!(wallet.funds().cash, 50_000);
    assert_eq!(wallet.log().len(), 0, "a shortfall leaves no receipt");
    // A stale frame before the charge: nothing is paid and the ask survives.
    h.ask(key(0, 0), &cfg).unwrap();
    let stale = Frame {
        owner: Owner {
            generation: 2,
            ..OWNER
        },
        ms: 2,
    };
    assert_eq!(h.pay(stale, &cfg, &mut wallet), Err(Error::Stale));
    assert_eq!(h.buying(), Buying::Asked(key(0, 0)));
    assert_eq!(wallet.funds().cash, 50_000);
    h.pay(at(3), &cfg, &mut wallet).unwrap();
    // A stale owner between the charge and the settlement: nothing is hired until it returns.
    let moved = Frame {
        owner: Owner {
            actor: [8, 9],
            ..OWNER
        },
        ms: 4,
    };
    assert_eq!(h.settle(moved), Err(Error::Stale));
    assert!(!h.crew(0, 0));
    assert_eq!(h.settle(at(5)).unwrap().unwrap().item, Item::Role(0));
    assert!(h.crew(0, 0));
    assert_eq!(
        Hired::new(Owner {
            profile: 78,
            ..OWNER
        })
        .settle(at(1)),
        Err(Error::Stale)
    );
    // Paying without an ask, or settling twice, is inert.
    assert_eq!(h.pay(at(6), &cfg, &mut wallet), Err(Error::Stale));
    assert_eq!(h.settle(at(7)).unwrap(), None);
}

#[test]
fn a_shared_deck_spot_takes_the_other_pack_out() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let mut h = owned(&[YACHTS[0].key, YACHTS[1].key]);
    let mut wallet = funded(1_000_000);
    // Yakuruna's cockpit takes the dining table or the lounge table.
    let r = buy(&mut h, &mut wallet, &cfg, 1, key(0, PACK_BASE + 1));
    assert_eq!((r.gone, h.deck(0, 1), h.deck(0, 2)), (None, true, false));
    let r = buy(&mut h, &mut wallet, &cfg, 3, key(0, PACK_BASE + 2));
    assert_eq!((r.gone, h.deck(0, 1), h.deck(0, 2)), (Some(1), false, true));
    assert_eq!(
        h.ask(key(0, PACK_BASE + 2), &cfg),
        Err(Note::InPlace { y: 0, pack: 2 })
    );
    // The Dibnah's lounge table is its own purchase; it has no dining table row at all.
    let r = buy(&mut h, &mut wallet, &cfg, 5, key(1, PACK_BASE + 2));
    assert_eq!((r.gone, h.deck(1, 2), h.deck(0, 2)), (None, true, true));
    assert_eq!(h.ask(key(1, PACK_BASE + 1), &cfg), Err(Note::NotOwned(0)));
    assert_eq!(h.ask(key(0, DECK_PAGE), &cfg), Err(Note::Deck { y: 0 }));
    let (live, _) = h.live(&cfg);
    assert!(live.contains(&(key(0, DECK_PAGE), State::Page { done: 1, total: 3 })));
    assert!(live.contains(&(key(0, PACK_BASE + 2), State::InPlace(2))));
    assert_eq!(wallet.funds().cash, 1_000_000 - 20_000 - 15_000 - 15_000);
    assert_eq!(wallet.log().len(), 3);
    // The dining table is for sale again once the lounge table took its spot.
    assert_eq!(
        h.ask(key(0, PACK_BASE + 1), &cfg),
        Ok(Due {
            key: key(0, PACK_BASE + 1),
            y: 0,
            item: Item::Pack(1),
            price: 20_000
        })
    );
}

#[test]
fn state_lines_round_trip_and_mask_the_bits() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let mut h = owned(&[YACHTS[0].key]);
    let mut wallet = funded(1_000_000);
    for (ms, k) in [
        (1u64, key(0, 0)),
        (3, key(0, PACK_BASE)),
        (5, key(0, PACK_BASE + 1)),
    ] {
        buy(&mut h, &mut wallet, &cfg, ms, k);
    }
    let saved = h.save_lines();
    assert_eq!(saved, vec!["y d7bea08e 1 3".to_owned()]);
    let mut r = Hired::new(OWNER);
    r.restore(&saved);
    assert_eq!(r.bits, h.bits);
    assert!(
        !r.owned(0),
        "ownership comes from the phone's count, not the line"
    );
    // Masks, an unknown yacht, junk lines and a dropped unfinished purchase.
    h.ask(key(0, 2), &cfg).unwrap();
    assert_eq!(h.buying(), Buying::Asked(key(0, 2)));
    h.restore(&lines(
        "junk\ny 20beddd0 ff 1f\ny deadbeef 7 7\ny d7bea08e 8 0\ny zzz",
    ));
    assert_eq!(
        h.bits,
        Bits {
            crew: [0, 7],
            decks: [0, 7]
        }
    );
    assert_eq!(h.buying(), Buying::Idle);
    assert_eq!(h.save_lines(), vec!["y 20beddd0 7 7".to_owned()]);
    let mut empty = Hired::new(OWNER);
    empty.restore(&[]);
    assert_eq!(empty.save_lines(), Vec::<String>::new());
}
