use pandamart_core::*;

#[test]
fn compact_rules_match_every_v7_quote() {
    let catalog = Catalog::bundled();
    let config = Config::new(&catalog);
    for t in TABLE {
        let price = (t.unit == "dollars").then_some(t.default as u32);
        assert_eq!(config.price(t.key), price, "{}", t.key);
    }
    for d in dealer() {
        let key = format!("dealer_{:08x}", d.id);
        assert_eq!(config.price(&key), Some(d.price), "{key}");
    }
}

#[test]
fn full_catalogue_and_checked_tsv() {
    let catalog = Catalog::bundled();
    assert_eq!(catalog.vehicles().len(), 147);
    assert_eq!(dealer().count(), 171);
    assert_eq!(
        Catalog::parse("0xff\tvan\r\n").unwrap().vehicles(),
        &[Vehicle {
            id: 255,
            name: "van"
        }]
    );
    for input in [
        "no tab",
        "no\tmodel",
        "1\t",
        "1\ta b",
        "1\tcar\t2",
        "1\tcar\t",
        "1\ta\n1\tb",
        "1\ta\n2\tA",
        "1\tcat",
        "1\tdealer_12345678",
    ] {
        assert!(Catalog::parse(input).is_err(), "{input:?}");
    }
    let too_many = format!(
        "{}\n0x1234\textra",
        include_str!("../src/vehicles.tsv").trim_end()
    );
    assert_eq!(
        Catalog::parse(&too_many).err(),
        Some(CatalogError {
            line: 148,
            kind: CatalogFault::Full
        })
    );
}

#[test]
fn price_lookup_uses_the_right_fallback_and_replaces_previous_ini() {
    let catalog = Catalog::bundled();
    let mut c = Config::new(&catalog);
    assert_eq!(c.price("CAT"), Some(1500));
    assert_eq!(c.price("Bmx"), Some(5400));
    assert_eq!(c.price("yakuruna"), Some(7_500_000));
    assert_eq!(c.price("dibnah"), Some(6_000_000));
    assert_eq!(c.price("dealer_743D4F54"), Some(45));
    for key in [
        "missing",
        "sleep_hours",
        "dealer_00000000",
        "dealer_6370187",
        "dealer_+3701876",
        "dealer_63701876a",
    ] {
        assert_eq!(c.price(key), None);
    }
    let result = c.parse(
        "cat=0\nBMX=0\ndealer_743d4F54=0\nyakuruna=7\nyakuruna_yacht=3\nunsold_vehicle=1",
        &mut |_| {},
    );
    assert_eq!((result.set, result.faults), (6, 0));
    assert_eq!(c.price("cat"), Some(0));
    assert_eq!(c.price("bmx"), Some(0));
    assert_eq!(c.price("airbus"), Some(1));
    assert_eq!(c.price("dealer_743d4f54"), Some(0));
    assert_eq!(c.price("yakuruna"), Some(7));
    let result = c.parse("yakuruna_yacht=3\nyakuruna=4\nyakuruna=DEFAULT\ndealer_743d4f54=12\nDEALER_743d4f54=default\ncat=30\ncat=abc", &mut |_| {});
    assert_eq!((result.set, result.faults), (4, 3));
    assert_eq!(c.price("cat"), Some(30));
    assert_eq!(c.price("yakuruna"), Some(3));
    assert_eq!(c.price("dealer_743d4f54"), Some(45));
    assert_eq!(c.price("bmx"), Some(5400));
}

#[test]
fn bad_overrides_and_oversized_numbers_leave_valid_prices_in_place() {
    let catalog = Catalog::bundled();
    let mut c = Config::new(&catalog);
    let input = format!(
        "dealer_743d4f54=-1\ndealer_743d4f54=12.50\nbmx=9\nbmx=NaN\ncat=18\ncat={}1\n",
        "0".repeat(512)
    );
    let report = c.parse(&input, &mut |_| {});
    assert_eq!((report.set, report.faults), (3, 4));
    assert_eq!(c.price("dealer_743d4f54"), Some(0));
    assert_eq!(c.price("bmx"), Some(9));
    assert_eq!(c.price("cat"), Some(18));
}
