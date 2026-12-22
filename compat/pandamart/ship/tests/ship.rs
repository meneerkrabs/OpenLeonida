use pandamart_core::{Catalog, Config};
use pandamart_ship::{Error, Item, Passenger, Ship, Status};

#[test]
fn exact_prices_and_owner_gates() {
    let catalog = Catalog::bundled();
    let mut config = Config::new(&catalog);
    let mut ship = Ship::new(17_350_000);
    assert_eq!(ship.status(), Status::Unowned);
    assert_eq!(ship.board(), Err(Error::NotOwned));
    assert_eq!(ship.buy(Item::Gym, &config), Err(Error::NotOwned));
    for (item, dollars) in [
        (Item::Ship, 15_000_000),
        (Item::Terrace, 1_500_000),
        (Item::Crew, 750_000),
        (Item::Gym, 100_000),
    ] {
        assert_eq!(item.price(&config), dollars);
        assert!(!ship.has(item));
        assert_eq!(ship.buy(item, &config), Ok(dollars));
        assert!(ship.has(item));
        assert_eq!(ship.buy(item, &config), Err(Error::AlreadyOwned));
    }
    assert_eq!(ship.balance(), 0);
    assert_eq!(ship.status(), Status::Waiting);
    assert_eq!(ship.pose().xy, [1500., -2600.]);
    assert_eq!(ship.pose().heading, 0.);
    assert_eq!(ship.passenger(), Passenger::Away);
    assert_eq!(Item::Terrace.group(), Some("ship:suite"));
    assert_eq!(Item::Gym.group(), Some("ship:gym"));
    assert_eq!(Item::Crew.group(), Some("ship:crew"));

    config.parse("[cruise_ship]\ncruise_ship=5\ncruise_owners_terrace=0\ncruise_crew=$1,000\ncruise_sun_deck_gym=1", &mut |_| {});
    let mut discounted = Ship::new(6);
    assert_eq!(discounted.buy(Item::Ship, &config), Ok(5));
    assert_eq!(discounted.buy(Item::Terrace, &config), Ok(0));
    assert_eq!(Item::Crew.price(&config), 1000);
    assert_eq!(
        discounted.buy(Item::Crew, &config),
        Err(Error::InsufficientFunds)
    );
    assert!(!discounted.has(Item::Crew));
    assert_eq!(discounted.buy(Item::Gym, &config), Ok(1));
    assert_eq!(discounted.balance(), 0);
}
#[test]
fn crew_does_not_buy_a_terrace_and_gym_does_not_need_one() {
    use pandamart_ship::Amenity::*;
    let catalog = Catalog::bundled();
    let config = Config::new(&catalog);
    let mut ship = Ship::new(17_350_000);
    assert!(!ship.offers(Captain));
    ship.buy(Item::Ship, &config).unwrap();
    assert!(ship.offers(Captain));
    assert!(!ship.offers(Bartender));
    ship.set_gym_ready(false);
    assert_eq!(ship.buy(Item::Gym, &config), Err(Error::Unavailable));
    ship.set_gym_ready(true);
    ship.buy(Item::Gym, &config).unwrap();
    assert!(ship.offers(WorkOut));
    assert!(!ship.offers(TerraceSuite));
    ship.buy(Item::Crew, &config).unwrap();
    for post in [Bartender, Steward, Receptionist] {
        assert!(ship.offers(post));
    }
    assert!(!ship.offers(Housekeeper));
    ship.buy(Item::Terrace, &config).unwrap();
    assert!(ship.offers(TerraceSuite) && ship.offers(Housekeeper));
    ship.set_gym_ready(false);
    assert!(ship.has(Item::Gym) && !ship.offers(WorkOut));
    assert_eq!(ship.balance(), 0);
}
