mod common;
use common::*;
use pandamart_core::{Catalog, Config};
use pandamart_vehicles::*;
use pandamart_wallet::Wallet;

#[test]
fn a_bound_snapshot_restores_exact_copies_not_a_cash_match_or_live_handle() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let mut g = fleet();
    let a = buy(&mut g, &cfg, 0, 1);
    let b = buy(&mut g, &cfg, 1, 2);
    let page = g.valet(at(2), b, true, None).unwrap();
    assert!(g.encode().is_err());
    let model = quote(&cfg, "bmx", &title).unwrap().model;
    g.request(at(3), page.ticket, b).unwrap();
    g.delivered(
        at(4),
        page.ticket,
        b.personal(),
        Live {
            inventory: OWNER.inventory,
            handle: [2, 4],
            model,
            tie: b.guid,
        },
    )
    .unwrap();
    let text = g.encode().unwrap();
    let dir = std::env::temp_dir().join(format!("pm4a-profile-{}", std::process::id()));
    std::fs::create_dir(&dir).unwrap();
    g.wallet().save(&dir, 0).unwrap();
    let wallet = || Wallet::load(&dir, OWNER.profile, None).unwrap().0;
    let owner = Owner {
        generation: 2,
        ..OWNER
    };
    let mut restored = Garage::restore(owner, wallet(), &[site()], &text).unwrap();
    assert_eq!(restored.cars().collect::<Vec<_>>(), [a, b.personal()]);
    assert_eq!(restored.wallet().count("bmx"), 2);
    assert_eq!(restored.park(at(5), b), Err(Error::Stale));
    restored.park(Frame { owner, ms: 0 }, b).unwrap();
    let changed = [Site {
        property: 88,
        ..site()
    }];
    assert!(Garage::restore(owner, wallet(), &changed, &text).is_err());
    assert!(Garage::restore(owner, wallet(), &[site()], &text[1..]).is_err());
    assert!(Garage::restore(owner, wallet(), &[site()], &text.replace("bmx", "jet")).is_err());
    assert!(Garage::restore(owner, Wallet::new(77), &[site()], &text).is_err());
    let mut other = Wallet::new(78);
    for _ in 0..2 {
        other.buy_vehicle(&cfg, "bmx", 250).unwrap();
    }
    assert!(
        Garage::restore(
            Owner {
                profile: 78,
                ..owner
            },
            other,
            &[site()],
            &text
        )
        .is_err()
    );
    let mut wrong = Wallet::new(77);
    wrong.buy_vehicle(&cfg, "bmx", 249).unwrap();
    wrong.buy_vehicle(&cfg, "bmx", 251).unwrap();
    assert!(Garage::restore(owner, wrong, &[site()], &text).is_err());
    std::fs::remove_dir_all(&dir).unwrap();
}
