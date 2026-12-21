// Adapted from PandaMart v7 (c) 2026 Leering, MIT. See LICENSE-PandaMart-MIT.txt.
// The original shopconfig.rs assertions, using host collections only for comparisons.
use pandamart_core::*;

use std::collections::BTreeMap;
use std::sync::OnceLock;

fn catalog() -> &'static Catalog<'static> {
    static CATALOG: OnceLock<Catalog<'static>> = OnceLock::new();
    CATALOG.get_or_init(Catalog::bundled)
}

// Snapshot the no_std results into the same shapes that v7's tests compare.
struct Read {
    values: Vec<f64>,
    vehicle_prices: BTreeMap<u32, u32>,
    dealer_prices: BTreeMap<u32, u32>,
    faults: Vec<String>,
    set: usize,
}

fn defaults() -> Vec<f64> {
    TABLE.iter().map(|t| t.default).collect()
}

fn parse(text: &str) -> Read {
    let mut config = Config::new(catalog());
    let mut faults = Vec::new();
    let report = config.parse(text, &mut |fault| faults.push(fault.to_string()));
    assert_eq!(report.faults, faults.len());
    Read {
        faults,
        set: report.set,
        values: TABLE.iter().map(|t| config.get(t.id)).collect(),
        vehicle_prices: catalog()
            .vehicles()
            .iter()
            .filter_map(|v| config.vehicle_price(v.id).map(|p| (v.id, p)))
            .collect(),
        dealer_prices: dealer()
            .filter_map(|d| config.dealer_override(d.id).map(|p| (d.id, p)))
            .collect(),
    }
}

fn default_file() -> String {
    let mut output = String::new();
    catalog().write_defaults(&mut output).unwrap();
    output
}

#[test]
fn the_table_is_whole() {
    assert_eq!(TABLE.len(), 999);
    for (i, t) in TABLE.iter().enumerate() {
        assert_eq!(t.id as usize, i, "{} is out of order", t.key);
        assert!(
            t.min <= t.default && t.default <= t.max,
            "{}: default {} outside {}..{}",
            t.key,
            t.default,
            t.min,
            t.max
        );
        assert!(
            SECTIONS.iter().any(|s| s.0 == t.section),
            "{}: section {} not listed",
            t.key,
            t.section
        );
        assert!(
            t.key
                .chars()
                .all(|c| c.is_ascii_lowercase() || c.is_ascii_digit() || c == '_'),
            "{}: key not plain",
            t.key
        );
        assert_eq!(
            TABLE.iter().filter(|o| o.key == t.key).count(),
            1,
            "{}: key twice",
            t.key
        );
        assert!(t.max <= MONEY as f64);
        let scale = 10f64.powi(i32::from(t.decimals));
        assert_eq!(
            (t.default * scale).round() / scale,
            t.default,
            "{}: default has more digits than allowed",
            t.key
        );
    }
}

#[test]
fn the_default_file_reads_back_as_the_defaults() {
    let text = default_file();
    let r = parse(&text);
    assert!(r.faults.is_empty(), "{:?}", r.faults);
    assert_eq!(
        r.set,
        TABLE.len() + catalog().vehicles().len() + dealer().count()
    );
    assert!(r.dealer_prices.is_empty());
    assert!(r.vehicle_prices.is_empty());
    assert_eq!(r.values, defaults());
    // CRLF, a BOM, and LF without a last newline read the same.
    let crlf = format!("\u{feff}{}", text.replace('\n', "\r\n"));
    let r = parse(&crlf);
    assert!(r.faults.is_empty(), "{:?}", r.faults);
    assert_eq!(r.values, defaults());
    let r = parse(text.trim_end());
    assert!(r.faults.is_empty());
    assert_eq!(r.values, defaults());
}

#[test]
fn dealer_prices_are_distinct_and_overridable() {
    let r = parse("[dealer]\ndealer_63701876 = 0\ndealer_9519b992 = 1500\ndealer_743d4f54 = 99\n");
    assert!(r.faults.is_empty());
    assert_eq!(
        r.dealer_prices,
        BTreeMap::from([(0x63701876, 0), (0x9519b992, 1500), (0x743d4f54, 99)])
    );
    assert!(r.vehicle_prices.is_empty());
    assert_eq!(parse("dealer_00000000 = 9").faults.len(), 1);
}

#[test]
fn the_shipped_file_is_the_default_file() {
    // The fixture is the shipped v7 INI, not the output of this port.
    let shipped = include_str!("pandamart.ini");
    assert!(
        shipped.replace("\r\n", "\n") == default_file(),
        "generated defaults differ from the shipped v7 INI"
    );
}

#[test]
fn platinum_has_a_default_for_old_files_and_a_separate_one_time_price() {
    let price = K::PANDAMED_PLATINUM as usize;
    assert_eq!(
        parse("[bodyguards]\ndoorman_fee = 15\n").values[price],
        500_000.
    );
    for amount in [0, 325_000] {
        let custom = parse(&format!("[insurance]\npandamed_platinum = {amount}\n"));
        assert!(custom.faults.is_empty());
        assert_eq!(custom.values[price], f64::from(amount));
    }
}

#[test]
fn island_security_and_gym_prices_are_independent_in_old_and_new_files() {
    let prices = [K::ISLAND_DOCK, K::ISLAND_SECURITY, K::ISLAND_GYM];
    let old = parse("[homes]\nisland_dock = 123\n");
    assert!(old.faults.is_empty());
    assert_eq!(
        prices.map(|k| old.values[k as usize]),
        [123., 450_000., 150_000.]
    );
    let custom = parse("[homes]\nisland_security = 0\nisland_gym = 12500\n");
    assert!(custom.faults.is_empty());
    assert_eq!(
        prices.map(|k| custom.values[k as usize]),
        [250_000., 0., 12_500.]
    );
}

#[test]
fn pandamart_terms_are_independent_of_storefronts_and_support_old_files() {
    let terms = [
        K::BIZ_PANDAMART_PRICE,
        K::BIZ_PANDAMART_DAY,
        K::BIZ_SALON_PRICE,
    ];
    let old = parse("[businesses]\nsalon_belle_price = 19\n");
    assert_eq!(
        terms.map(|k| old.values[k as usize]),
        [500_000_000., 2_500_000., 19.]
    );
    let custom = parse("[businesses]\npandamart_price = 1234\npandamart_per_day = 0\n");
    assert!(custom.faults.is_empty());
    assert_eq!(
        terms.map(|k| custom.values[k as usize]),
        [1_234., 0., 50_000.]
    );
}

#[test]
fn every_spec_has_an_independent_price_and_legacy_files_still_work() {
    let mut ini = String::from("[vehicles]\n");
    let mut expected = BTreeMap::new();
    for (index, row) in include_str!("../src/vehicles.tsv").lines().enumerate() {
        let (key, name) = row.split_once('\t').unwrap();
        let key = u32::from_str_radix(key.trim_start_matches("0x"), 16).unwrap();
        let price = 10_000 + index as u32;
        assert!(expected.insert(key, price).is_none());
        assert!(!TABLE.iter().any(|t| t.key == name));
        ini.push_str(&format!("{name} = {price}\n"));
    }
    let read = parse(&ini);
    assert!(read.faults.is_empty());
    assert_eq!(read.vehicle_prices, expected);
    let legacy = parse("[vehicles]\nunsold_vehicle = 19\n");
    assert!(legacy.vehicle_prices.is_empty());
    assert_eq!(legacy.values[K::UNSOLD_VEHICLE as usize], 19.);
    let priced = parse(
        "BMX=0\nmammatus=$7,654\ncoquette4=12.5\nyakuruna=1_000_000_001\nairbus=1\nairbus=default\n",
    );
    assert_eq!(priced.faults.len(), 3);
    assert_eq!(
        priced.vehicle_prices,
        BTreeMap::from([
            (0x45b721d7, 0),
            (0xcb7d618d, 7654),
            (0xd7bea08e, MONEY as u32)
        ])
    );
}

#[test]
fn older_furniture_prices_keep_their_overrides_after_pandakea_expansion() {
    let old = parse("[furniture]\nfurniture_sofa = 2200\nfurniture_snake_plant = 0\n");
    assert!(old.faults.is_empty());
    for item in TABLE.iter().filter(|t| t.section == "furniture") {
        let expected = match item.id {
            K::FURNITURE_SOFA => 2200.0,
            K::FURNITURE_SNAKE_PLANT => 0.0,
            _ => item.default,
        };
        assert_eq!(old.values[item.id as usize], expected, "{}", item.key);
    }
}

#[test]
fn pet_prices_are_independent_and_older_settings_keep_the_defaults() {
    let pets = [K::CAT, K::DOG, K::MACAW, K::IGUANA];
    let old = parse("[staff]\nbutler = 1\n");
    assert_eq!(
        pets.map(|k| old.values[k as usize]),
        [1_500., 3_000., 15_000., 10_000.]
    );
    let custom = parse("[pets]\ncat = 0\ndog = 50\nmacaw = 7500\niguana = 12000\n");
    assert!(custom.faults.is_empty());
    assert_eq!(
        pets.map(|k| custom.values[k as usize]),
        [0., 50., 7_500., 12_000.]
    );
    // Editing an older file must leave every newly added price at its default.
    let mut overrides = String::from("[pets]\n");
    let all: Vec<_> = TABLE.iter().filter(|t| t.section == "pets").collect();
    for (i, pet) in all.iter().enumerate() {
        if !pets.contains(&pet.id) {
            assert_eq!(custom.values[pet.id as usize], pet.default);
        }
        overrides.push_str(&format!("{} = {i}\n", pet.key));
    }
    let edited = parse(&overrides);
    assert!(edited.faults.is_empty());
    for (i, pet) in all.iter().enumerate() {
        assert_eq!(edited.values[pet.id as usize], i as f64);
    }
}

#[test]
fn a_number_set_is_used_and_the_rest_stay() {
    let r = parse(
        "[homes]\nvice_seven_condo = 900000\n[bribes]\nlook_away_minutes = 7   # longer\nlook_away_price = $30,000\n",
    );
    assert!(r.faults.is_empty(), "{:?}", r.faults);
    assert_eq!(r.set, 3);
    assert_eq!(r.values[K::HOME_VICE_SEVEN_CONDO as usize], 900_000.0);
    assert_eq!(r.values[K::LOOK_MINUTES as usize], 7.0);
    assert_eq!(r.values[K::LOOK_PRICE as usize], 30_000.0);
    assert_eq!(r.values[K::HOME_PEGASSI_PENTHOUSE as usize], 2_500_000.0);
    // The key alone finds it, in any section or none; case does not matter.
    let r = parse("Vice_Seven_Condo=1\n");
    assert_eq!(r.values[K::HOME_VICE_SEVEN_CONDO as usize], 1.0);
    assert!(r.faults.is_empty());
    // Decimals where the key has them.
    let r = parse("sunrise_trailer_per_hour = 9.25\n");
    assert_eq!(r.values[K::OP_TRAILER_RATE as usize], 9.3);
}

#[test]
fn values_are_clamped_to_their_range() {
    let r = parse(
        "vice_seven_condo = -5\nsleep_hours = 99\nheat_stars = 0\nlook_away_price = 99999999999999999999999999\nclear_road_round_to = 0\n",
    );
    assert_eq!(r.faults.len(), 5, "{:?}", r.faults);
    assert_eq!(r.values[K::HOME_VICE_SEVEN_CONDO as usize], 0.0);
    assert_eq!(r.values[K::SLEEP_HOURS as usize], 23.0);
    assert_eq!(r.values[K::HEAT_STARS as usize], 1.0);
    assert_eq!(r.values[K::LOOK_PRICE as usize], MONEY as f64);
    assert_eq!(r.values[K::ROAD_ROUND as usize], 1.0);
    assert!(
        r.faults[0].starts_with("line 1: 'vice_seven_condo = -5' is below 0"),
        "{}",
        r.faults[0]
    );
    assert!(r.faults[1].contains("above 23"), "{}", r.faults[1]);
}

#[test]
fn bad_lines_keep_the_default_and_say_why() {
    let text = "[homes]\nvice_seven_condo = abc\nno_such_key = 5\njust words\n[broken\nsleep_hours = 7.5\nmeal_minutes =\nlook_away_price = inf\nlook_away_minutes = NaN\ncook = 1e3\nfridge_mid = 1.2.3\n";
    let r = parse(text);
    assert_eq!(r.values, defaults());
    assert_eq!(r.set, 0);
    assert_eq!(r.faults.len(), 10, "{:?}", r.faults);
    assert_eq!(
        r.faults[0],
        "line 2: 'vice_seven_condo = abc' is not a number; using 850000"
    );
    assert!(r.faults[1].contains("'no_such_key' is not a key"));
    assert!(r.faults[2].contains("is not a 'key = number' line"));
    assert!(r.faults[3].contains("is not a section"));
    assert!(r.faults[4].contains("is not a whole number; using 8"));
}

#[test]
fn duplicates_use_the_last_line() {
    let r = parse("look_away_price = 1000\nlook_away_price = 2000\n");
    assert_eq!(r.values[K::LOOK_PRICE as usize], 2000.0);
    assert_eq!(r.set, 1);
    assert_eq!(
        r.faults,
        vec!["line 2: 'look_away_price' was set on line 1 too; using line 2".to_owned()]
    );
}

#[test]
fn any_content_is_read_without_a_fault_of_ours() {
    // Empty, only a BOM, only blank lines, garbage bytes, a huge line.
    for text in [
        "",
        "\u{feff}",
        "\n\n\r\n",
        "\u{0}\u{1}\u{7f}=\u{2}",
        "=",
        "= 5",
        "[",
        "]",
        "#",
        ";x = 1",
    ] {
        let r = parse(text);
        assert_eq!(r.values, defaults(), "{text:?}");
    }
    let garbage: Vec<u8> = (0..20_000u32)
        .map(|i| (i.wrapping_mul(2_654_435_761) >> 13) as u8)
        .collect();
    let r = parse(&String::from_utf8_lossy(&garbage));
    assert_eq!(r.values.len(), TABLE.len());
    let big = format!("vice_seven_condo = {}", "9".repeat(300));
    let r = parse(&big);
    assert_eq!(r.values[K::HOME_VICE_SEVEN_CONDO as usize], MONEY as f64);
    assert!(r.faults[0].len() < 200);
    // Too long for a number at all (no finite value): the default.
    let long = format!("vice_seven_condo = {}", "9".repeat(5000));
    let r = parse(&long);
    assert_eq!(r.values[K::HOME_VICE_SEVEN_CONDO as usize], 850_000.0);
    assert!(r.faults[0].len() < 200);
}

#[test]
fn texts() {
    assert_eq!(count(1, "minute", "minutes").to_string(), "1 minute");
    assert_eq!(count(15, "minute", "minutes").to_string(), "15 minutes");
    assert_eq!(word(2).to_string(), "two");
    assert_eq!(word(30).to_string(), "30");
    assert_eq!(
        Config::new(catalog())
            .fill("Eat: {meal} pass. Shower: {shower} pass.")
            .to_string(),
        "Eat: 15 minutes pass. Shower: 20 minutes pass."
    );
    assert_eq!(short_money(25_000).to_string(), "$25k");
    assert_eq!(short_money(7_500).to_string(), "$7,500");
    assert_eq!(short_money(500).to_string(), "$500");
    assert_eq!(clock(45), [0, 45, 0]);
    assert_eq!(clock(150), [2, 30, 0]);
}
