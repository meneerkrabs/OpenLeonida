mod common;
use common::{lines, way};
use pandamart_core::{Catalog, Config, TABLE};
use pandamart_homes::fixture::Fixtures;
use pandamart_homes::way::{CUBA_UPSTAIRS, STAR_POINT, VICE_SEVEN_CONDO, WAYS, is_home};
use pandamart_living::pets::*;
use pandamart_living::species::SPECIES;
use pandamart_living::spots::SPOTS;
use pandamart_wallet::{Funds, Wallet};

fn owned(_: u32) -> bool {
    true
}
fn none(_: u32) -> bool {
    false
}

const SIGHT: Sight<'static> = Sight {
    ready: true,
    generation: 1,
    owned: &owned,
    care_ready: true,
    free: false,
};

fn wallet(cash: u32) -> Wallet {
    Wallet::funded(1, Funds { cash, buckme: 0 }).unwrap()
}

#[test]
fn catalogue_homes_and_spots() {
    assert_eq!(COUNT, 53);
    for (id, s) in SPECIES.iter().enumerate() {
        assert_eq!(TABLE[s.price as usize].section, "pets", "{id}");
        let homes = WAYS.iter().filter(|w| eligible(w, id)).count();
        let small = matches!(s.group, "Cats" | "Dogs");
        assert_eq!(homes, if small { 15 } else { 4 }, "{id}");
        // Every eligible home has a place for it.
        for w in WAYS.iter().filter(|w| supports(w, id)) {
            let spot = SPOTS.iter().any(|p| p.home == w.key && p.slot == s.slot);
            assert!(spot, "{id} {}", w.name);
        }
    }
    for p in SPOTS {
        assert!(WAYS.iter().any(|w| w.key == p.home && is_home(w)));
        let same = SPOTS
            .iter()
            .filter(|q| q.home == p.home && q.slot == p.slot)
            .count();
        assert_eq!(same, 1);
    }
    assert_eq!(SPOTS.iter().filter(|p| p.slot == 0).count(), 5);
    for id in [11, 20, 29] {
        assert!(!available(id));
    }
}

#[test]
fn per_home_purchase_free_switch_and_one_animal_per_spot() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let (mut pets, mut w, mut fx) = (Pets::default(), wallet(10_000_000), Fixtures::default());
    let h = way(STAR_POINT);
    let buy = |pets: &mut Pets, w: &mut Wallet, fx: &mut Fixtures, id| {
        assert_eq!(pets.ask(action(h, id), &SIGHT), None);
        pets.tick(&cfg, &SIGHT, w, fx)
    };
    assert_eq!(pets.button(&cfg, h, 4, &SIGHT), Button::Price(3_000_000));
    let tiger = buy(&mut pets, &mut w, &mut fx, 4);
    assert_eq!(tiger, Some(Status::NowAt { id: 4, way: h }));
    assert_eq!(w.funds().cash, 7_000_000);
    buy(&mut pets, &mut w, &mut fx, 5);
    assert_eq!(pets.current(STAR_POINT), [None, None, None, None, Some(5)]);
    assert_eq!(pets.button(&cfg, h, 4, &SIGHT), Button::Switch);
    assert_eq!(pets.button(&cfg, h, 5, &SIGHT), Button::AtHome);
    let cash = w.funds().cash;
    buy(&mut pets, &mut w, &mut fx, 4);
    assert_eq!(w.funds().cash, cash, "switching is free");
    assert_eq!(pets.current(STAR_POINT)[4], Some(4));
    // Another home has nothing.
    assert_eq!(pets.current(CUBA_UPSTAIRS), [None; 5]);
    // Original pets and birds switch the homes core's fixture group on.
    assert!(!fx.has(STAR_POINT, "pet:macaw"));
    buy(&mut pets, &mut w, &mut fx, 37);
    buy(&mut pets, &mut w, &mut fx, 1);
    assert!(fx.has(STAR_POINT, "pet:macaw") && fx.has(STAR_POINT, "pet:cat"));
    buy(&mut pets, &mut w, &mut fx, 22);
    assert!(
        !fx.has(STAR_POINT, "pet:dog"),
        "a new species is not a fixture"
    );
}

#[test]
fn refusals_take_no_money() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let (mut pets, mut w, mut fx) = (Pets::default(), wallet(100), Fixtures::default());
    let low = way(CUBA_UPSTAIRS);
    let cat = action(low, 1);
    // Exotic at a budget home, unavailable species, not a button.
    assert_eq!(pets.ask(action(low, 4), &SIGHT), None);
    assert_eq!(pets.ask(action(way(STAR_POINT), 11), &SIGHT), None);
    assert_eq!(pets.ask(0x1234, &SIGHT), None);
    assert_eq!(pets.tick(&cfg, &SIGHT, &mut w, &mut fx), None);
    let unowned = Sight {
        owned: &none,
        ..SIGHT
    };
    assert_eq!(pets.ask(cat, &unowned), Some(Status::BuyFirst(low)));
    assert_eq!(pets.button(&cfg, low, 1, &unowned), Button::Hidden);
    assert_eq!(pets.ask(cat, &SIGHT), None);
    assert_eq!(pets.ask(cat, &SIGHT), Some(Status::Pending));
    assert_eq!(pets.button(&cfg, low, 1, &SIGHT), Button::Pending);
    let careless = Sight {
        care_ready: false,
        ..SIGHT
    };
    assert_eq!(
        pets.tick(&cfg, &careless, &mut w, &mut fx),
        Some(Status::CareUnavailable)
    );
    pets.ask(cat, &SIGHT);
    assert!(matches!(
        pets.tick(&cfg, &SIGHT, &mut w, &mut fx),
        Some(Status::NotBought {
            id: 1,
            why: pandamart_wallet::Error::Short(_)
        })
    ));
    // A load between the press and the tick drops the order.
    pets.ask(cat, &SIGHT);
    let loaded = Sight {
        generation: 2,
        ..SIGHT
    };
    assert_eq!(pets.tick(&cfg, &loaded, &mut w, &mut fx), None);
    assert_eq!(w.funds().cash, 100);
    assert!(pets.save_lines().is_empty());
    let free = Sight {
        free: true,
        ..SIGHT
    };
    assert_eq!(pets.button(&cfg, low, 1, &free), Button::Free);
    pets.ask(cat, &free);
    assert!(matches!(
        pets.tick(&cfg, &free, &mut w, &mut fx),
        Some(Status::NowAt { .. })
    ));
    assert_eq!(w.funds().cash, 100);
}

#[test]
fn every_price_is_charged_as_listed() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    for id in (0..COUNT).filter(|&id| available(id)) {
        let mut pets = Pets::default();
        let mut w = wallet(100_000_000);
        pets.ask(action(way(STAR_POINT), id), &SIGHT);
        pets.tick(&cfg, &SIGHT, &mut w, &mut Fixtures::default());
        let price = cfg.get(SPECIES[id].price) as u32;
        assert!(price > 0);
        assert_eq!(100_000_000 - w.funds().cash, price, "{id}");
    }
}

#[test]
fn save_lines_round_trip_and_old_saves() {
    let mut pets = Pets::default();
    let fx = Fixtures::default();
    let saved = format!("pets {STAR_POINT:08x} {:x} {:x}", 0x3f_u64, 0x2f_u64);
    pets.restore(&lines(&saved), &fx);
    assert_eq!(pets.save_lines(), std::slice::from_ref(&saved));
    // Two predators share one spot: the first wins.
    let all = format!("pets {STAR_POINT:08x} {:x} ffffffffffffffff", u64::MAX);
    pets.restore(&lines(&all), &fx);
    assert_eq!(pets.of(STAR_POINT).active.count_ones(), 5);
    // A budget home drops exotics; junk lines are ignored.
    let junk = format!("pets {CUBA_UPSTAIRS:08x} f f\npets zz 1 1\npets 1 1\nf 1 1");
    pets.restore(&lines(&junk), &fx);
    assert_eq!(
        pets.of(CUBA_UPSTAIRS),
        Animals {
            owned: 6,
            active: 6
        }
    );
    // No pets line: the original fixture groups say.
    let mut fx = Fixtures::default();
    fx.set(STAR_POINT, "pet:dog", true);
    fx.set(CUBA_UPSTAIRS, "pet:macaw", true);
    pets.restore(&[], &fx);
    assert_eq!(pets.current(STAR_POINT), [None, None, Some(2), None, None]);
    assert_eq!(pets.of(CUBA_UPSTAIRS), Animals::default());
}

#[test]
fn the_condo_keeps_paid_exotics_without_selling_new_ones() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let mut pets = Pets::default();
    pets.restore(
        &lines(&format!("pets {VICE_SEVEN_CONDO:08x} 30 20")),
        &Fixtures::default(),
    );
    let h = way(VICE_SEVEN_CONDO);
    assert_eq!(pets.button(&cfg, h, 4, &SIGHT), Button::Switch);
    assert_eq!(pets.button(&cfg, h, 5, &SIGHT), Button::AtHome);
    assert_eq!(pets.button(&cfg, h, 0, &SIGHT), Button::Hidden);
    assert_eq!(pets.button(&cfg, h, 2, &SIGHT), Button::Price(3_000));
}

#[test]
fn the_status_name_is_the_species_full_name() {
    // v7's status lines read `SPECIES[id].name` (shoppets.rs); its short names are log labels.
    assert_eq!(name(0), SPECIES[0].name);
    assert_eq!(name(0), "Blue-and-yellow macaw");
    assert_eq!(name(1), "Rescue cat");
    assert_eq!(name(3), "Green iguana");
    for (id, s) in SPECIES.iter().enumerate() {
        assert_eq!(name(id), s.name);
    }
}
