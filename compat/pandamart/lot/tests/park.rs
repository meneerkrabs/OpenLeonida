mod common;
use common::*;
use pandamart_core::{Catalog, Config};
use pandamart_lot::*;
use pandamart_wallet::{Funds, Prices, Wallet};

#[test]
fn bays_lie_on_the_lot_and_apart() {
    assert!((0..MOST_BAYS).all(|k| on_lot(xyz(k))));
    let d = |a: usize, b: usize| (xyz(a)[0] - xyz(b)[0]).hypot(xyz(a)[1] - xyz(b)[1]);
    assert!((d(0, 1) - 3.0).abs() < 0.01 && (d(0, 17) - 9.0).abs() < 0.01);
    assert!(!on_lot([0.0, 0.0, 2.0]));
}

#[test]
fn fifty_then_fifty_more_are_charged_and_nothing_else() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let mut lot = Lot::new(OWNER);
    let mut poor = Wallet::new(77);
    assert!(matches!(
        lot.buy(at(0), LOT_ROW, &cfg, &mut poor, Prices::Normal),
        Err(Error::Payment(_))
    ));
    assert_eq!((lot.bays(), lot.state_line().as_str()), (0, ""));
    let mut w = wallet();
    lot.buy(at(0), LOT_ROW, &cfg, &mut w, Prices::Normal)
        .unwrap();
    assert_eq!((lot.bays(), w.funds().cash), (50, 98_500_000));
    lot.buy(at(0), MORE_ROW, &cfg, &mut w, Prices::Normal)
        .unwrap();
    assert_eq!((lot.bays(), w.funds().cash), (100, 97_500_000));
    assert_eq!(
        lot.buy(at(0), MORE_ROW, &cfg, &mut w, Prices::Normal),
        Err(Error::Full)
    );
    assert_eq!(lot.state_line(), "l lot 100\n");
    let dir = std::env::temp_dir().join(format!("pandamart-lot-{}", std::process::id()));
    std::fs::create_dir_all(&dir).unwrap();
    w.save(&dir, 1).unwrap();
    let (back, _) = Wallet::load(&dir, 77, None).unwrap();
    std::fs::remove_dir_all(&dir).unwrap();
    assert_eq!((back.funds(), back.log().len()), (w.funds(), 2));
}

#[test]
fn a_park_is_verified_before_anyone_gets_out() {
    let mut lot = owned(5);
    let (mut out, rec) = (Vec::new(), look());
    lot.park(at(1), Some(seat(CAR, &rec)), &mut out).unwrap();
    assert_eq!(out, [Intent::Persist]);
    assert!(lot.cars_text().contains("lot-rt bay0"));
    assert!(!lot.slot_text().contains("lot-rt"));
    assert_eq!(
        lot.park(at(1), Some(seat(CAR, &rec)), &mut out),
        Err(Error::Busy)
    );
    out.clear();
    lot.tick(at(2), &sight(), &mut out).unwrap();
    assert!(out.is_empty(), "nothing before the read-back");
    lot.written(at(3), false, &mut out).unwrap();
    assert_eq!(out, [Intent::Notice(Notice::WriteFailed)]);
    assert!(!lot.cars_text().contains("lot-rt"));

    out.clear();
    lot.park(at(4), Some(seat(CAR, &rec)), &mut out).unwrap();
    lot.written(at(4), true, &mut out).unwrap();
    out.clear();
    lot.tick(at(5), &sight(), &mut out).unwrap();
    assert_eq!(out, [Intent::LeaveVehicle(CAR)]);
    out.clear();
    let inside = Sight {
        leaving: true,
        ..sight()
    };
    lot.tick(at(8004), &inside, &mut out).unwrap();
    assert!(out.is_empty());
    lot.tick(at(8005), &inside, &mut out).unwrap();
    assert!(matches!(out[..], [Intent::PutPlayer(_)]));
    out.clear();
    lot.tick(at(9504), &sight(), &mut out).unwrap();
    assert!(out.is_empty());
    lot.tick(at(9505), &sight(), &mut out).unwrap();
    assert_eq!(
        out,
        [
            Intent::ClearBay {
                bay: 0,
                keep: Some(CAR)
            },
            Intent::Settle {
                car: CAR,
                at: bay(0)
            },
            Intent::Invincible(CAR, true),
            Intent::Persist,
            Intent::Notice(Notice::Parked { bay: 0 }),
        ]
    );
    assert_eq!((lot.parked().len(), lot.made().count()), (1, 1));
}

#[test]
fn a_car_that_vanishes_during_the_park_leaves_no_record() {
    let mut lot = owned(5);
    let (mut out, rec) = (Vec::new(), look());
    lot.park(at(1), Some(seat(CAR, &rec)), &mut out).unwrap();
    lot.written(at(1), true, &mut out).unwrap();
    let gone = Sight {
        parking_at: None,
        ..sight()
    };
    for ms in [2, 3, 1503] {
        lot.tick(at(ms), &gone, &mut out).unwrap();
    }
    assert_eq!(lot.parked().len(), 0);
    assert!(!lot.cars_text().contains("lot-rt"));
}

#[test]
fn registered_foreign_and_unreadable_cars_are_refused_without_a_change() {
    let mut lot = owned(5);
    let rec = look();
    let before = lot.cars_text();
    let base = seat(CAR, &rec);
    let jet = Look {
        model: model_key("mammatus"),
        ..rec
    };
    let nan = Look {
        dirt: f32::NAN,
        ..rec
    };
    let guid = [0x8000_0000, 0, 1, 2];
    let cases = [
        (
            Some(Seat {
                tie: Some((OWNER.inventory, guid)),
                ..base
            }),
            Notice::Registered,
        ),
        (
            Some(Seat {
                tie: Some((0xc000_0099, guid)),
                ..base
            }),
            Notice::Registered,
        ),
        (Some(Seat { tie: None, ..base }), Notice::Unreadable),
        (Some(Seat { look: None, ..base }), Notice::Unreadable),
        (
            Some(Seat {
                look: Some(&nan),
                ..base
            }),
            Notice::Unreadable,
        ),
        (
            Some(Seat {
                kind: Kind::Boat,
                ..base
            }),
            Notice::BoatOrAircraft,
        ),
        (
            Some(Seat {
                look: Some(&jet),
                ..base
            }),
            Notice::BoatOrAircraft,
        ),
        (
            Some(Seat {
                at: [0.0, 0.0, 2.0],
                ..base
            }),
            Notice::OffLot,
        ),
        (None, Notice::NotInVehicle),
    ];
    let mut out = Vec::new();
    for (s, why) in cases {
        out.clear();
        lot.park(at(1), s, &mut out).unwrap();
        assert_eq!(out, [Intent::Notice(why)]);
    }
    for s in [
        Seat {
            driver: false,
            ..base
        },
        Seat { speed: 1.0, ..base },
    ] {
        out.clear();
        lot.park(at(1), Some(s), &mut out).unwrap();
        assert!(out.is_empty());
    }
    assert!(!lot.parking());
    assert_eq!(lot.cars_text(), before);
    assert!(Items::new(&[1; MAX_ITEMS + 1]).is_none());
}

#[test]
fn an_unsaved_game_an_unowned_lot_and_a_full_lot() {
    let rec = look();
    let mut out = Vec::new();
    let mut none = Lot::new(OWNER);
    assert_eq!(
        none.park(at(0), Some(seat(CAR, &rec)), &mut out),
        Err(Error::NotOwned)
    );
    let mut unsaved = owned(0);
    unsaved
        .park(at(1), Some(seat(CAR, &rec)), &mut out)
        .unwrap();
    assert_eq!(out, [Intent::Notice(Notice::SaveFirst)]);

    let mut lot = owned(5);
    let mut t = 1;
    for i in 0..50 {
        out.clear();
        t = park(&mut lot, t, [100 + i, 1], &rec, &mut out);
    }
    out.clear();
    lot.park(at(t), Some(seat(CAR, &rec)), &mut out).unwrap();
    assert_eq!(out, [Intent::Notice(Notice::LotFull)]);
    // The nearest free bay was taken each time, and none twice.
    let mut bays: Vec<_> = lot.parked().map(|p| p.0).collect();
    bays.sort();
    assert_eq!(bays, (0..50).collect::<Vec<_>>());
}

#[test]
fn getting_in_takes_it_out_as_a_street_car() {
    let mut lot = owned(5);
    let (mut out, rec) = (Vec::new(), look());
    let t = park(&mut lot, 1, CAR, &rec, &mut out);
    assert!(lot.mark(0, rec.model, b"LOT1"));
    assert!(!lot.mark(0, rec.model, b"OTHER"));
    assert_eq!(lot.marked(), Some(0));
    out.clear();
    let s = Sight {
        seated: Some(CAR),
        ..sight()
    };
    lot.tick(at(t + 1), &s, &mut out).unwrap();
    for want in [
        Intent::Freeze(CAR, false),
        Intent::Invincible(CAR, false),
        Intent::Release(CAR),
        Intent::Persist,
        Intent::Notice(Notice::TakenOut),
    ] {
        assert!(out.contains(&want), "{want:?}");
    }
    assert!(!out.iter().any(|i| matches!(i, Intent::Delete(_))));
    assert_eq!((lot.parked().len(), lot.marked()), (0, None));
    out.clear();
    lot.tick(at(t + 2), &s, &mut out).unwrap();
    assert_eq!(out, [Intent::SuppressParked], "no second handoff");
}

#[test]
fn only_an_empty_unowned_street_car_in_the_bay_is_cleared() {
    let b = Bystander {
        handle: [5, 5],
        at: xyz(3),
        mission: false,
        owned: false,
        driver: false,
    };
    assert!(b.removable(3, None));
    assert!(b.removable(3, Some((CAR, xyz(8)))));
    assert!(!b.removable(3, Some((b.handle, xyz(8)))));
    assert!(!b.removable(3, Some((CAR, xyz(3)))));
    assert!(!b.removable(9, None));
    for other in [
        Bystander { mission: true, ..b },
        Bystander { owned: true, ..b },
        Bystander { driver: true, ..b },
        Bystander {
            handle: [0; 2],
            ..b
        },
    ] {
        assert!(!other.removable(3, None));
    }
}

#[test]
fn another_owner_or_a_backwards_clock_is_stale() {
    let mut lot = owned(5);
    let mut out = Vec::new();
    lot.tick(at(10), &sight(), &mut out).unwrap();
    assert_eq!(lot.tick(at(9), &sight(), &mut out), Err(Error::Stale));
    let other = Frame {
        owner: Owner {
            generation: 2,
            ..OWNER
        },
        ms: 20,
    };
    assert_eq!(lot.park(other, None, &mut out), Err(Error::Stale));
    let mut w = Wallet::funded(
        1,
        Funds {
            cash: 9_000_000,
            buckme: 0,
        },
    )
    .unwrap();
    let catalog = Catalog::bundled();
    assert_eq!(
        lot.buy(
            at(20),
            LOT_ROW,
            &Config::new(&catalog),
            &mut w,
            Prices::Normal
        ),
        Err(Error::Stale)
    );
}

#[test]
fn a_repeated_press_never_buys_the_other_half() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let mut lot = Lot::new(OWNER);
    let mut w = wallet();
    let mut press = |lot: &mut Lot, row| lot.buy(at(0), row, &cfg, &mut w, Prices::Normal);
    assert_eq!(press(&mut lot, MORE_ROW), Err(Error::NotOwned));
    assert_eq!(press(&mut lot, AIRFIELD), Err(Error::Unsupported));
    press(&mut lot, LOT_ROW).unwrap();
    assert_eq!(press(&mut lot, LOT_ROW), Err(Error::Owned));
    assert_eq!((lot.bays(), w.funds().cash), (50, 98_500_000));
}

#[test]
fn lot_rows_carry_price_use_and_the_second_half() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let row = |key, state| Row {
        key,
        disabled: false,
        state,
    };
    let mut lot = Lot::new(OWNER);
    assert_eq!(
        lot.rows(true, &cfg, Prices::Normal),
        [
            row(LOT_ROW, RowState::Buy { price: 1_500_000 }),
            row(MORE_ROW, RowState::Hidden),
        ]
    );
    assert!(lot.rows(false, &cfg, Prices::Normal)[0].disabled);
    lot.saved(5);
    lot.buy(at(0), LOT_ROW, &cfg, &mut wallet(), Prices::Free)
        .unwrap();
    let t = park(&mut lot, 0, CAR, &look(), &mut Vec::new());
    assert_eq!(
        lot.rows(true, &cfg, Prices::Normal),
        [
            row(LOT_ROW, RowState::Owned { used: 1, bays: 50 }),
            row(MORE_ROW, RowState::MoreBays { price: 1_000_000 }),
        ]
    );
    assert_eq!(
        lot.rows(true, &cfg, Prices::Free)[1].state,
        RowState::MoreBays { price: 0 }
    );
    lot.buy(at(t), MORE_ROW, &cfg, &mut wallet(), Prices::Free)
        .unwrap();
    assert_eq!(
        lot.rows(true, &cfg, Prices::Normal)[1].state,
        RowState::Hidden
    );
}
