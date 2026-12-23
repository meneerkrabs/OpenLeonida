use pandamart_core::{Catalog, Config};
use pandamart_wallet::*;
use std::{fs, io::ErrorKind, path::PathBuf};

struct Temp(PathBuf);
impl Temp {
    fn new(name: &str) -> Self {
        let path = std::env::temp_dir().join(format!("pmw-{}-{name}", std::process::id()));
        fs::create_dir(&path).unwrap();
        Self(path)
    }
}
impl Drop for Temp {
    fn drop(&mut self) {
        fs::remove_dir_all(&self.0).unwrap();
    }
}

#[test]
fn container_before_cash_newest_within_a_minute_only() {
    let tmp = Temp::new("slots");
    let dir = &tmp.0;
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let (mut a, source) = Wallet::load(dir, 1, None).unwrap();
    assert_eq!(source, Loaded::New);
    a.sample(1).unwrap();
    a.buy(&cfg, "cat", Prices::Normal, 1).unwrap();
    a.sample(2000).unwrap();
    a.buy(&cfg, "cruise_ship", Prices::Free, 1).unwrap();
    a.sample(3000).unwrap();
    a.sell("cat").unwrap();
    a.buy(&cfg, "dog", Prices::Normal, 1).unwrap();
    a.save(dir, 61000).unwrap();
    let mut b = Wallet::new(2);
    b.buy(&cfg, "cat", Prices::Normal, 1).unwrap();
    b.save(dir, 61000).unwrap();
    let (mut prev, status) = Wallet::load(dir, 1, Some(1500)).unwrap();
    assert_eq!(status, Loaded::Earlier);
    assert_eq!(prev.count("cruise_ship"), 1);
    assert_eq!(prev.count("dog"), 0);
    assert_eq!(prev.sell("cat").unwrap().after.cash, 3000);
    let (other, status) = Wallet::load(dir, 2, Some(1500)).unwrap();
    assert_eq!(status, Loaded::Current);
    assert_eq!(other.count("cruise_ship"), 0);
    let (current, status) = Wallet::load(dir, 1, Some(3000)).unwrap();
    assert_eq!(status, Loaded::Unmatched);
    assert_eq!(current.count("dog"), 1);
    assert!(a.log().eq(current.log()));
    fs::copy(Wallet::path(dir, 1), Wallet::path(dir, 2)).unwrap();
    assert!(Wallet::load(dir, 2, None).is_err());
}

#[test]
fn partial_income_upgrades_and_prices_survive_reload() {
    let tmp = Temp::new("income");
    let dir = &tmp.0;
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let mut a = Wallet::funded(
        1,
        Funds {
            cash: 3,
            buckme: LIMIT - 100,
        },
    )
    .unwrap();
    let coffee = "bump_and_grind_coffee_price";
    for key in [coffee, "bump_and_grind_coffee_upgrade_1"] {
        a.buy(&cfg, key, Prices::Free, 1).unwrap();
    }
    a.payday(&cfg, 86401).unwrap();
    a.save(dir, 10).unwrap();
    let (mut b, _) = Wallet::load(dir, 1, None).unwrap();
    assert_eq!(b.funds(), a.funds());
    assert_eq!(b.takings(&cfg, coffee, 86401).unwrap().due, 1025);
    b.buy(&cfg, "dog", Prices::Normal, 86401).unwrap();
    b.payday(&cfg, 86401).unwrap();
    b.save(dir, 11).unwrap();
    let (mut c, _) = Wallet::load(dir, 1, None).unwrap();
    assert_eq!(c.payday(&cfg, 86401), Err(Error::NothingDue));
    assert_eq!(c.takings(&cfg, coffee, 172801).unwrap().due, 1125);
}

#[test]
fn interrupted_replace_corruption_and_explicit_recovery() {
    let tmp = Temp::new("damage");
    let dir = &tmp.0;
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let mut w = Wallet::new(1);
    w.save(dir, 0).unwrap();
    let path = Wallet::path(dir, 1);
    let bytes = fs::read(&path).unwrap();
    w.buy(&cfg, "dog", Prices::Normal, 1).unwrap();
    fs::write(path.with_extension("tmp"), b"interrupted").unwrap();
    assert!(w.save(dir, 1).is_err());
    assert_eq!(fs::read(&path).unwrap(), bytes);
    assert_eq!(Wallet::load(dir, 1, None).unwrap().0.count("dog"), 0);
    fs::remove_file(path.with_extension("tmp")).unwrap();
    let mut damaged = bytes.clone();
    *damaged.last_mut().unwrap() ^= 1;
    for bad in [&bytes[..0], &bytes[..bytes.len() - 1], &damaged] {
        fs::write(&path, bad).unwrap();
        assert_eq!(
            Wallet::load(dir, 1, None).err().unwrap().kind(),
            ErrorKind::InvalidData
        );
        assert!(w.save(dir, 1).is_err());
        assert_eq!(fs::read(&path).unwrap(), bad);
    }
    let fresh = Wallet::recover(dir, 1).unwrap();
    assert_eq!(fs::read(path.with_extension("bad")).unwrap(), damaged);
    assert_eq!(fresh.funds().cash, 3000);
    assert_eq!(fresh.log().len(), 0);
    fresh.save(dir, 2).unwrap();
    assert_eq!(Wallet::load(dir, 1, None).unwrap().1, Loaded::Current);
    assert!(Wallet::recover(dir, 1).is_err());
}

#[test]
fn bounded_history_rollover_and_future_schema_never_downgraded() {
    let tmp = Temp::new("history");
    let dir = &tmp.0;
    let catalog = Catalog::bundled();
    let mut cfg = Config::new(&catalog);
    cfg.parse("banshee=1", &mut |_| {});
    let mut w = Wallet::new(1);
    for i in 0..70 {
        w.sample(i).unwrap();
        w.buy(&cfg, "banshee", Prices::Normal, 1).unwrap();
    }
    assert!(w.sample(1).is_err());
    w.save(dir, 70).unwrap();
    assert_eq!(
        Wallet::load(dir, 1, Some(2971)).unwrap().1,
        Loaded::Unmatched
    );
    assert_eq!(Wallet::load(dir, 1, Some(2970)).unwrap().1, Loaded::Earlier);
    let (mut current, _) = Wallet::load(dir, 1, None).unwrap();
    assert!(current.log().eq(w.log()));
    for _ in 0..70 {
        current.sell("banshee").unwrap();
    }
    current.save(dir, 1).unwrap();
    assert_eq!(Wallet::load(dir, 1, None).unwrap().0.funds().cash, 3000);
    let path = Wallet::path(dir, 1);
    let mut bytes = fs::read(&path).unwrap();
    bytes[3] = b'2';
    fs::write(&path, &bytes).unwrap();
    assert_eq!(
        Wallet::load(dir, 1, None).err().unwrap().kind(),
        ErrorKind::Unsupported
    );
    assert!(Wallet::recover(dir, 1).is_err());
    assert!(w.save(dir, 70).is_err());
    assert_eq!(fs::read(&path).unwrap(), bytes);
}

#[test]
fn charge_entries_survive_save_and_reload_without_becoming_orders() {
    let tmp = Temp::new("charge");
    let dir = &tmp.0;
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let mut a = Wallet::funded(
        1,
        Funds {
            cash: 45_000,
            buckme: 0,
        },
    )
    .unwrap();
    a.buy(&cfg, "cat", Prices::Normal, 1).unwrap();
    a.sample(2000).unwrap();
    a.charge(&cfg, "yacht_deckhand").unwrap();
    assert!(
        a.log()
            .next_back()
            .is_some_and(|t| matches!(t.kind, Kind::Charge(_)))
    );
    assert_eq!(
        a.funds(),
        Funds {
            cash: 3_500,
            buckme: 0
        }
    );
    a.save(dir, 2100).unwrap();
    let (mut b, status) = Wallet::load(dir, 1, None).unwrap();
    assert_eq!(status, Loaded::Current);
    assert_eq!(b.funds(), a.funds());
    assert!(b.log().eq(a.log()));
    assert_eq!(b.count("cat"), 1);
    assert_eq!(b.count("yacht_deckhand"), 0);
    assert_eq!(b.sell("yacht_deckhand"), Err(Error::NotOwned));
    assert_eq!(b.sell("cat").unwrap().after.cash, 5_000);
    // Matching the total before the charge lands on the cat order alone.
    let (c, status) = Wallet::load(dir, 1, Some(43_500)).unwrap();
    assert_eq!(status, Loaded::Earlier);
    assert_eq!(c.count("cat"), 1);
    assert_eq!(c.log().len(), 1);
}

#[test]
fn withdraw_entries_survive_save_and_reload_without_becoming_orders() {
    let tmp = Temp::new("withdraw");
    let dir = &tmp.0;
    let mut a = Wallet::funded(
        1,
        Funds {
            cash: 20_000,
            buckme: 0,
        },
    )
    .unwrap();
    assert_eq!(a.withdraw(0), Err(Error::NothingDue));
    a.withdraw(10_000).unwrap();
    assert!(matches!(a.withdraw(20_000), Err(Error::Short(_))));
    a.withdraw(1).unwrap();
    assert_eq!(a.funds().cash, 9_999);
    a.save(dir, 2100).unwrap();
    let (b, status) = Wallet::load(dir, 1, None).unwrap();
    assert_eq!(status, Loaded::Current);
    assert_eq!(b.funds(), a.funds());
    assert!(b.log().eq(a.log()));
    assert_eq!(
        b.log().map(|t| t.kind).collect::<Vec<_>>(),
        [Kind::Withdraw(10_000), Kind::Withdraw(1)]
    );
}

#[test]
fn collected_income_and_arrears_survive_reload() {
    let tmp = Temp::new("collect");
    let dir = &tmp.0;
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let coffee = "bump_and_grind_coffee_price";
    for buckme in [0, LIMIT - 100] {
        let profile = u64::from(buckme) + 1;
        let mut a = Wallet::funded(profile, Funds { cash: 0, buckme }).unwrap();
        a.buy(&cfg, coffee, Prices::Free, 1).unwrap();
        a.collect(&cfg, coffee, 900, 86_401).unwrap();
        a.save(dir, 10).unwrap();
        let (b, _) = Wallet::load(dir, profile, None).unwrap();
        assert_eq!(b.funds(), a.funds());
        assert_eq!(
            b.takings(&cfg, coffee, 86_401).unwrap(),
            a.takings(&cfg, coffee, 86_401).unwrap()
        );
        assert!(b.log().eq(a.log()));
    }
}
