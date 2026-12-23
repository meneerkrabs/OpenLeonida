#![allow(dead_code)]
use pandamart_core::{Catalog, Config};
use pandamart_lot::*;
use pandamart_wallet::{Funds, Prices, Wallet};

pub const OWNER: Owner = Owner {
    profile: 77,
    generation: 1,
    actor: [7, 9],
    inventory: 0xc000_0001,
};
pub const CAR: Entity = [0x10, 1];
pub const MAMMATUS: u32 = 0xcb7d_618d;
pub const SWIFT: u32 = 0x1573_4375;
pub fn at(ms: u64) -> Frame {
    Frame { owner: OWNER, ms }
}
pub fn wallet() -> Wallet {
    Wallet::funded(
        77,
        Funds {
            cash: 100_000_000,
            buckme: 0,
        },
    )
    .unwrap()
}
pub fn xyz(k: usize) -> [f32; 3] {
    let p = bay(k);
    [p[0], p[1], p[2]]
}
/// Paint, plate, parts and damage all set.
pub fn look() -> Look {
    Look {
        model: model_key("sultan"),
        items: Items::new(&[11, 22, 33]).unwrap(),
        paints: [1, -2, 3, -4],
        plate: *b"LOT1    ",
        mirror: *b"LOT1    ",
        mflag: 1,
        kit: 0x2e0,
        v350: 0x350,
        vf8: 0xf8f8,
        c16_80: 0x80,
        dirt: 0.55,
        mud: 0.35,
        idirt: 0.25,
        tint: -1,
        ptype: 3,
        extras: 0b101,
        roof: 2,
        fuel: 0.75,
        lights: 0b10_0001,
        body: 0.4,
        tyres: 0b1,
    }
}
/// A car as the title makes it: none of the record's look.
pub fn stock() -> Look {
    Look {
        model: look().model,
        items: Items::new(&[22, 99]).unwrap(),
        ..Look::default()
    }
}
pub fn owned(slot: u64) -> Lot {
    let catalog = Catalog::bundled();
    let mut lot = Lot::new(OWNER);
    lot.saved(slot);
    lot.buy(
        at(0),
        LOT_ROW,
        &Config::new(&catalog),
        &mut wallet(),
        Prices::Free,
    )
    .unwrap();
    lot
}
pub fn seat(car: Entity, look: &Look) -> Seat<'_> {
    Seat {
        car,
        at: xyz(0),
        driver: true,
        speed: 0.0,
        kind: Kind::Road,
        tie: Some((0, [0; 4])),
        look: Some(look),
    }
}
pub fn sight() -> Sight<'static> {
    Sight {
        ready: true,
        player: xyz(0),
        seated: None,
        leaving: false,
        parking_at: Some(xyz(0)),
        spawn_allowed: true,
        loaded: true,
        spawned: None,
        read: None,
    }
}
/// Hold Y, verified write, get out, into the bay. Returns the time afterwards.
pub fn park(lot: &mut Lot, t: u64, car: Entity, look: &Look, out: &mut Vec<Intent>) -> u64 {
    lot.park(at(t), Some(seat(car, look)), out).unwrap();
    assert_eq!(out.last(), Some(&Intent::Persist));
    lot.written(at(t), true, out).unwrap();
    let s = sight();
    for ms in [t + 1, t + 2, t + 1502] {
        lot.tick(at(ms), &s, out).unwrap();
    }
    assert!(!lot.parking());
    t + 1502
}
