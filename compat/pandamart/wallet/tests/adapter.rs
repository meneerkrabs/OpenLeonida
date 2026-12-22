use pandamart_core::{Catalog, Config};
use pandamart_wallet::*;
use std::cell::Cell;

const SESSION: Session = Session {
    profile: 41,
    generation: 7,
};
const OPEN: Funds = Funds {
    cash: 1555,
    buckme: 0,
};
struct Spy<'a> {
    current: Cell<Snapshot>,
    writes: Cell<usize>,
    reply: &'a Cell<Result<Snapshot, WriteError>>,
}

impl MuutatieAdapter for &Spy<'_> {
    fn read(&mut self) -> Result<Snapshot, Error> {
        Ok(self.current.get())
    }
    fn compare_write(&mut self, expected: Snapshot, target: Funds) -> Result<Snapshot, WriteError> {
        assert_eq!(expected, self.current.get());
        assert_eq!(target.cash, 55);
        self.writes.set(self.writes.get() + 1);
        self.reply.get()
    }
}

#[test]
fn reject_between_plan_and_grant_preserves_everything_and_uncertainty_freezes() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let start = Snapshot {
        session: SESSION,
        funds: OPEN,
    };
    let reply = Cell::new(Err(WriteError::Refused));
    let spy = Spy {
        current: Cell::new(start),
        writes: Cell::new(0),
        reply: &reply,
    };
    let mut wallet = Wallet::connect(SESSION, &spy).unwrap();
    assert_eq!(wallet.funds(), OPEN);
    let buy = |w: &mut Wallet<&Spy>| w.buy(&cfg, "cat", Prices::Normal, 1);
    assert_eq!(buy(&mut wallet), Err(Error::Refused));
    assert_eq!(spy.writes.get(), 1);
    assert_eq!(wallet.count("cat"), 0);
    assert_eq!(wallet.log().len(), 0);
    assert_eq!(wallet.funds(), OPEN);
    let other = Session {
        generation: 8,
        ..SESSION
    };
    spy.current.set(Snapshot {
        session: other,
        ..start
    });
    assert_eq!(buy(&mut wallet), Err(Error::Stale));
    assert_eq!(spy.writes.get(), 1);
    spy.current.set(start);
    reply.set(Err(WriteError::Uncertain));
    assert_eq!(buy(&mut wallet), Err(Error::Uncertain));
    assert_eq!(buy(&mut wallet), Err(Error::Uncertain));
    assert_eq!(
        wallet.buy(&cfg, "cat", Prices::Free, 1),
        Err(Error::Uncertain)
    );
    assert_eq!(wallet.count("cat"), 0);
    assert_eq!(wallet.funds(), OPEN);
    assert_eq!(wallet.log().len(), 0);
    assert_eq!(spy.writes.get(), 2);
}

#[test]
fn only_the_exact_verified_post_image_commits() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let start = Snapshot {
        session: SESSION,
        funds: OPEN,
    };
    let expected = Snapshot {
        funds: Funds {
            cash: 55,
            buckme: 0,
        },
        ..start
    };
    for seen in [
        start,
        Snapshot {
            session: Session {
                profile: 40,
                ..SESSION
            },
            ..expected
        },
        expected,
    ] {
        let reply = Cell::new(Ok(seen));
        let spy = Spy {
            current: Cell::new(start),
            writes: Cell::new(0),
            reply: &reply,
        };
        let mut wallet = Wallet::connect(SESSION, &spy).unwrap();
        let result = wallet.buy(&cfg, "cat", Prices::Normal, 1);
        if seen == expected {
            assert_eq!(result.unwrap().after, expected.funds);
            assert_eq!(wallet.count("cat"), 1);
        } else {
            assert_eq!(result, Err(Error::Uncertain));
            assert_eq!(wallet.log().len(), 0);
        }
        assert_eq!(spy.writes.get(), 1);
    }
}

#[test]
fn a_stale_read_is_not_a_shortfall_and_free_never_writes() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let start = Snapshot {
        session: SESSION,
        funds: OPEN,
    };
    let reply = Cell::new(Err(WriteError::Refused));
    let spy = Spy {
        current: Cell::new(start),
        writes: Cell::new(0),
        reply: &reply,
    };
    let mut wallet = Wallet::connect(SESSION, &spy).unwrap();
    wallet.buy(&cfg, "cat", Prices::Free, 1).unwrap();
    assert_eq!(wallet.sell("cat").unwrap().after, OPEN);
    spy.current.set(Snapshot {
        funds: Funds {
            cash: 3000,
            buckme: 0,
        },
        ..start
    });
    assert_eq!(
        wallet.buy(&cfg, "dog", Prices::Normal, 1),
        Err(Error::Stale)
    );
    assert_eq!(spy.writes.get(), 0);
}

#[test]
fn a_refused_credit_does_not_consume_a_payday_or_advance_the_clock() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let start = Snapshot {
        session: SESSION,
        funds: Funds {
            cash: 55,
            buckme: 1,
        },
    };
    let reply = Cell::new(Err(WriteError::Refused));
    let spy = Spy {
        current: Cell::new(start),
        writes: Cell::new(0),
        reply: &reply,
    };
    let mut wallet = Wallet::connect(SESSION, &spy).unwrap();
    let deed = "bump_and_grind_coffee_price";
    wallet.buy(&cfg, deed, Prices::Free, 1).unwrap();
    assert_eq!(wallet.payday(&cfg, 86401), Err(Error::Refused));
    assert_eq!(wallet.takings(&cfg, deed, 86401).unwrap().due, 900);
    assert_eq!(wallet.funds(), start.funds);
    assert_eq!(wallet.log().len(), 1);
    reply.set(Ok(Snapshot {
        session: SESSION,
        funds: Funds {
            cash: 55,
            buckme: 901,
        },
    }));
    wallet.payday(&cfg, 86401).unwrap();
    assert_eq!(wallet.takings(&cfg, deed, 86401).unwrap().due, 0);
    assert_eq!(spy.writes.get(), 2);
}
