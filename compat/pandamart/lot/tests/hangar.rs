mod common;
use common::*;
use pandamart_core::{Catalog, Config};
use pandamart_lot::*;
use pandamart_wallet::{Prices, Wallet};

#[test]
fn deed_first_then_one_of_each_aircraft() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let mut h = Hangar::default();
    let mut w = wallet();
    let buy = |h: &mut Hangar, w: &mut Wallet, key, ok| h.buy(key, &cfg, w, Prices::Normal, ok);
    assert_eq!(buy(&mut h, &mut w, MAMMATUS, true), Err(Error::NotOwned));
    assert_eq!(
        buy(&mut h, &mut w, AIRFIELD, false),
        Err(Error::Unavailable)
    );
    assert!(w.log().next().is_none() && h.state_line().is_empty());
    buy(&mut h, &mut w, AIRFIELD, true).unwrap();
    assert_eq!(w.funds().cash, 98_500_000);
    assert_eq!(h.state_line(), "a fac10001 0\n");
    assert_eq!(buy(&mut h, &mut w, AIRFIELD, true), Err(Error::Owned));
    buy(&mut h, &mut w, MAMMATUS, true).unwrap();
    assert_eq!(w.funds().cash, 98_494_600);
    for key in [AIRLINER, 0, 0x909c_7668] {
        assert_eq!(buy(&mut h, &mut w, key, true), Err(Error::Unsupported));
    }
    assert_eq!(buy(&mut h, &mut w, MAMMATUS, true), Err(Error::Owned));
    buy(&mut h, &mut w, SWIFT, true).unwrap();
    assert_eq!(h.state_line(), "a fac10001 2 cb7d618d 15734375\n");
    // The ledger with the deed and aircraft charges loads again.
    let dir = std::env::temp_dir().join(format!("pandamart-hangar-{}", std::process::id()));
    std::fs::create_dir_all(&dir).unwrap();
    w.save(&dir, 1).unwrap();
    let (back, _) = Wallet::load(&dir, 77, None).unwrap();
    std::fs::remove_dir_all(&dir).unwrap();
    assert_eq!((back.funds(), back.log().len()), (w.funds(), 3));
    let mut poor = Wallet::new(77);
    assert!(matches!(
        buy(&mut Hangar::default(), &mut poor, AIRFIELD, true),
        Err(Error::Payment(_))
    ));
}

#[test]
fn records_are_independent_of_garages_and_the_lot() {
    let other = "l lot 50\nh cb7d618d\n";
    assert_eq!(Hangar::restore(other).unwrap(), Hangar::default());
    let h = Hangar::restore(&format!("{other}a fac10001 1 cb7d618d\n")).unwrap();
    assert_eq!(h.aircraft(), [MAMMATUS]);
    assert_eq!(Hangar::restore(&h.state_line()).unwrap(), h);
    for bad in [
        "a fac10001",
        "a fac10001 2 cb7d618d",
        "a fac10001 0 cb7d618d",
        "a 00000000 0",
        "a fac10001 1 909c7668",
        "a fac10001 1 69e4eb10",
        "a fac10001 1 fac10001",
        "a fac10001 2 15734375 15734375",
        "a fac10001 0\na fac10001 0",
    ] {
        assert_eq!(Hangar::restore(bad), Err(Error::Damaged), "{bad}");
    }
}

#[test]
fn hangar_rows_follow_the_deed_and_the_stored_aircraft() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let none = Hangar::default();
    assert_eq!(
        none.airfield_row(&cfg, Prices::Normal),
        AirfieldRow::Buy { price: 1_500_000 }
    );
    let row = |h: &Hangar, spec| h.aircraft_row(spec, &cfg, Prices::Normal);
    assert_eq!(row(&none, MAMMATUS), Some(AircraftRow::HangarRequired));
    assert_eq!(row(&none, AIRLINER), Some(AircraftRow::Unavailable));
    assert_eq!(row(&none, AIRFIELD), None);
    let owned = Hangar::restore("a fac10001 1 cb7d618d\n").unwrap();
    assert_eq!(
        owned.airfield_row(&cfg, Prices::Normal),
        AirfieldRow::Owned { aircraft: 1 }
    );
    assert_eq!(row(&owned, MAMMATUS), Some(AircraftRow::Stored));
    assert_eq!(row(&owned, SWIFT), Some(AircraftRow::Buy { price: 5_400 }));
    assert_eq!(
        owned.aircraft_row(SWIFT, &cfg, Prices::Free),
        Some(AircraftRow::Buy { price: 0 })
    );
}
