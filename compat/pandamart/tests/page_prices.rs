use pandamart_core::*;
use std::collections::BTreeSet;

const PAGE: &str = include_str!("page_prices.tsv");

#[test]
fn garage_poster_is_free_decor_not_an_ini_setting() {
    let catalog = Catalog::bundled();
    let mut config = Config::new(&catalog);
    assert_eq!(config.price("GARAGE_POSTER"), Some(0));
    assert!(Catalog::parse("1\tGarage_Poster").is_err());
    assert_eq!(config.parse("garage_poster=9", &mut |_| {}).faults, 1);
    let mut shop = Shop::new(&config, 0);
    assert_eq!(shop.execute("buy garage_poster").unwrap().balance, 0);
    assert_eq!(
        shop.execute("buy garage_poster"),
        Err(ShopError::AlreadyOwned)
    );
    assert_eq!(shop.execute("sell garage_poster").unwrap().balance, 0);
}

#[test]
fn submersible_has_a_title_price_not_an_unsold_price() {
    let catalog = Catalog::bundled();
    let mut config = Config::new(&catalog);
    assert_eq!(config.price("Submersible"), Some(5_250_000));
    assert_eq!(config.vehicle_price(0xaa1f_d368), None);
    for (setting, price) in [("0", 0), ("123", 123), ("default", 5_250_000)] {
        let ini = format!("unsold_vehicle=1\nsubmersible={setting}");
        assert_eq!(config.parse(&ini, &mut |_| {}).faults, 0);
        assert_eq!(config.price("submersible"), Some(price));
        assert_eq!(config.price("buzzard"), Some(1));
    }
}

#[test]
fn unlisted_cruise_packs_are_configurable_v7_products() {
    let catalog = Catalog::bundled();
    let mut config = Config::new(&catalog);
    for (key, price) in [
        ("cruise_security", 2_000_000),
        ("cruise_party", 500_000),
        ("cruise_stash", 250_000),
    ] {
        assert_eq!(config.price(key), Some(price));
        assert_eq!(config.parse(&format!("{key}=0"), &mut |_| {}).faults, 0);
        assert_eq!(config.price(key), Some(0));
        assert_eq!(config.price("cruise_ship"), Some(15_000_000));
    }
}

fn usd(text: &str) -> u32 {
    text.strip_prefix('$')
        .unwrap()
        .replace(',', "")
        .parse()
        .unwrap()
}

// The first three columns come from the public lists, not the INI. A row can
// cover several classes or combine purchase and daily amounts. Rate-card
// examples check the v7 formula inputs; they aren't additional shop products.
fn check_page(config: &Config<'_>) {
    let price = |key: &str| {
        config
            .price(key)
            .unwrap_or_else(|| panic!("missing quote: {key}"))
    };
    let rate = |key: &str, unit: &str| {
        let t = TABLE.iter().find(|t| t.key == key).unwrap();
        assert_eq!(t.unit, unit, "{key}");
        assert_eq!(config.price(key), None, "rate sold as product: {key}");
        config.get(t.id) as u32
    };
    let mut matched = 0;
    for line in PAGE.lines().skip(1) {
        let [list, item, amount, targets]: [&str; 4] =
            line.split('\t').collect::<Vec<_>>().try_into().unwrap();
        let keys: Vec<_> = targets.split_whitespace().collect();
        match (list, keys.as_slice()) {
            (_, ["included" | "none"]) => {
                assert_eq!(amount, targets);
                assert_eq!(config.price(item), None);
                continue;
            }
            ("vehicles", ["title"]) => {
                assert_eq!(amount, "the game's price");
                continue;
            }
            ("vehicles", ["unidentified"]) => {
                assert_eq!(usd(amount), 34_750); // No model name in the Markdown.
                continue;
            }
            ("house staff", [condo, beach]) => {
                // The page groups both at $30k. v7 shoppacks.rs puts the condo in Mid.
                assert_eq!((price(condo), price(beach)), (20_000, usd(amount)));
                assert_eq!(usd(amount), 30_000);
                continue;
            }
            ("garages", ["garage_poster"]) => {
                assert_eq!(amount, "free");
                assert_eq!(price(targets), 0);
            }
            (_, [key]) => assert_eq!(price(key), usd(amount), "{item}"),
            ("fixtures" | "garages", _) => {
                assert_eq!(keys.len(), if list == "garages" { 8 } else { 4 });
                let (low, high) = amount.split_once(" to ").unwrap();
                let values = keys.iter().map(|k| price(k));
                assert_eq!(values.clone().min(), Some(usd(low)), "{item}");
                assert_eq!(values.max(), Some(usd(high)), "{item}");
            }
            ("businesses" | "bodyguards", _) => {
                let (_, daily) = item
                    .strip_suffix(" a day")
                    .unwrap()
                    .rsplit_once(' ')
                    .unwrap();
                assert_eq!(
                    keys.len(),
                    if item.starts_with("All three") { 6 } else { 2 }
                );
                let pairs = keys.as_chunks::<2>().0.iter();
                assert_eq!(
                    pairs.clone().map(|p| price(p[0])).sum::<u32>(),
                    usd(amount),
                    "{item}"
                );
                assert_eq!(
                    pairs.map(|p| rate(p[1], "dollars a day")).sum::<u32>(),
                    usd(daily),
                    "{item}"
                );
            }
            ("clear wanted level", [first, step]) => {
                let stars: u32 = item.split_once(' ').unwrap().0.parse().unwrap();
                let factor = rate(step, "percent");
                assert_eq!(factor, 200);
                assert_eq!(price(first) * (factor / 100).pow(stars - 1), usd(amount));
            }
            ("police look away", [fee, minutes]) => {
                assert_eq!(rate(minutes, "real minutes"), 5);
                assert_eq!(price(fee), usd(amount));
            }
            ("clear the road", [per_m, round]) if item.starts_with("Each metre") => {
                assert_eq!(rate(per_m, "dollars a metre"), usd(amount));
                assert_eq!(price(round), usd(item.rsplit_once(' ').unwrap().1));
            }
            ("clear the road", [cap, min]) => {
                assert_eq!(price(cap), usd(amount));
                assert_eq!(rate(min, "metres"), 100);
            }
            ("clear the road", [base, per_m, round, cap]) => {
                let metres = match item {
                    "600 m" => 600,
                    "3.3 km" => 3300,
                    _ => panic!("{item}"),
                };
                let raw = price(base) + rate(per_m, "dollars a metre") * metres;
                let step = price(round);
                let rounded = (raw + step / 2) / step * step;
                assert_eq!(rounded.min(price(cap)), usd(amount));
            }
            _ => panic!("unmapped row: {line}"),
        }
        matched += 1;
    }
    assert_eq!(matched, 67); // 66 numeric rows and one free poster.
}

#[test]
fn public_prices_match_builtins_and_shipped_ini_except_documented_cases() {
    let catalog = Catalog::bundled();
    let mut config = Config::new(&catalog);
    check_page(&config);
    let report = config.parse(include_str!("pandamart.ini"), &mut |_| {});
    assert_eq!(report.faults, 0);
    check_page(&config);
}

#[test]
fn unlisted_dollar_settings() {
    assert_eq!(PAGE.lines().skip(1).count(), 73);
    let mapped: BTreeSet<_> = PAGE
        .lines()
        .skip(1)
        .flat_map(|line| line.rsplit_once('\t').unwrap().1.split_whitespace())
        .collect();
    let mut counts = [0; 3];
    for t in TABLE.iter().filter(|t| !mapped.contains(t.key)) {
        match t.unit {
            "dollars" => counts[0] += 1,
            "dollars a day" => counts[1] += 1,
            "dollars a unit" => counts[2] += 1,
            unit if unit.starts_with("dollars") => panic!("unlisted rate: {}", t.key),
            _ => continue,
        }
        println!("{}\t{}\t{}\t{}", t.section, t.key, t.default, t.unit);
    }
    assert_eq!(counts, [840, 8, 14]);
}
