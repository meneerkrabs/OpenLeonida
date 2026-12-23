mod common;
use common::*;
use pandamart_core::{Catalog, Config};
use pandamart_lot::*;
use pandamart_wallet::Prices;

/// A host that does exactly what the intents say.
#[derive(Default)]
struct World {
    cars: Vec<(Entity, Look)>,
    spawned: Option<Spawned>,
    next: u64,
    now: u64,
    writes: usize,
}

impl World {
    fn run(&mut self, lot: &mut Lot, player: [f32; 3], seated: Option<Entity>, ticks: usize) {
        let mut out = Vec::new();
        for _ in 0..ticks {
            self.now += 500;
            let read = lot
                .making()
                .and_then(|(_, h)| self.cars.iter().find(|c| Some(c.0) == h))
                .map(|c| c.1);
            let s = Sight {
                player,
                seated,
                spawned: self.spawned.take(),
                read: read.as_ref(),
                ..sight()
            };
            out.clear();
            lot.tick(at(self.now), &s, &mut out).unwrap();
            for &intent in &out {
                self.apply(intent);
            }
        }
    }
    fn car(&mut self, h: Entity) -> &mut Look {
        &mut self.cars.iter_mut().find(|c| c.0 == h).unwrap().1
    }
    fn apply(&mut self, intent: Intent) {
        match intent {
            Intent::Spawn { job, model, .. } => {
                self.next += 1;
                let h = [1000 + self.next, 1];
                // Paint, kit and the like follow from the items in the title; the fake
                // grants them at once and leaves what the core has to put back blank.
                let made = Look {
                    model,
                    items: stock().items,
                    plate: [0; 8],
                    mirror: [0; 8],
                    vf8: 0,
                    dirt: 0.0,
                    mud: 0.0,
                    idirt: 0.0,
                    fuel: 0.0,
                    lights: 0,
                    body: 0.0,
                    tyres: 0,
                    ..look()
                };
                self.cars.push((h, made));
                self.spawned = Some(Spawned { job, car: Some(h) });
            }
            Intent::Delete(h) => self.cars.retain(|c| c.0 != h),
            Intent::AddItem(h, x) => {
                let l = self.car(h);
                let mut v = l.items.to_vec();
                v.push(x);
                l.items = Items::new(&v).unwrap();
            }
            Intent::RemoveItem(h, x) => {
                let l = self.car(h);
                let v: Vec<_> = l.items.iter().copied().filter(|&i| i != x).collect();
                l.items = Items::new(&v).unwrap();
            }
            Intent::Plate(h, p) => {
                let l = self.car(h);
                (l.plate, l.mirror) = (p, p);
            }
            Intent::Mud(h, v) => self.car(h).mud = v,
            Intent::InteriorDirt(h, v) => self.car(h).idirt = v,
            Intent::Dirt(h, v) => self.car(h).dirt = v,
            Intent::Fuel(h, v) => self.car(h).fuel = v,
            Intent::Seed(h, v) => self.car(h).vf8 = v,
            Intent::Light { car, group, on } => {
                let k = LIGHT_GROUPS.iter().position(|&g| g == group).unwrap();
                let l = self.car(car);
                l.lights = l.lights & !(1 << k) | u32::from(on) << k;
            }
            Intent::Persist => self.writes += 1,
            _ => {}
        }
    }
}

fn filled(n: u64) -> Lot {
    let mut lot = owned(5);
    let (mut t, rec, mut out) = (1, look(), Vec::new());
    for i in 0..n {
        out.clear();
        t = park(&mut lot, t, [100 + i, 1], &rec, &mut out);
    }
    lot
}

/// Park, save, load, stream in, compare, stream out and in, take out, reload.
#[test]
fn full_cycle_keeps_the_look_and_the_count() {
    let parked = filled(3);
    let (state, text) = (parked.state_line(), parked.cars_text());
    assert!(parked.verify(&text));
    let mut lot = Lot::restore(OWNER, 5, &state, Some(&text)).unwrap();
    assert_eq!((lot.parked().len(), lot.made().count()), (3, 0));
    let mut w = World::default();
    w.run(&mut lot, xyz(0), None, 40);
    assert_eq!((lot.made().count(), w.cars.len()), (3, 3));
    let want = look();
    for (_, car) in &w.cars {
        assert_eq!(&*car.items, [22, 11, 33]);
        assert_eq!(car.plate, want.plate);
        assert_eq!((car.dirt, car.mud, car.idirt), (0.55, 0.35, 0.25));
        assert_eq!((car.fuel, car.lights, car.vf8), (0.75, 0b10_0001, 0xf8f8));
        // Damage is recorded and never put back.
        assert_eq!((car.body, car.tyres), (0.0, 0));
    }
    // The record still holds what the title cannot be asked to put back.
    assert_eq!(lot.parked().next().unwrap().1, &want);

    w.run(&mut lot, [500.0, 500.0, 2.0], None, 1);
    assert_eq!((lot.made().count(), w.cars.len()), (0, 0));
    w.run(&mut lot, xyz(0), None, 40);
    assert_eq!((lot.made().count(), w.cars.len()), (3, 3));
    let (bay, h) = lot.made().next().unwrap();
    w.run(&mut lot, xyz(bay), Some(h), 1);
    assert_eq!((lot.parked().len(), w.cars.len(), w.writes), (2, 3, 1));
    let again = Lot::restore(OWNER, 5, &lot.state_line(), Some(&lot.cars_text())).unwrap();
    assert_eq!(again.parked().len(), 2);
    assert!(again.parked().all(|(b, l)| b != bay && *l == want));
}

#[test]
fn the_record_round_trips_paint_plate_parts_and_damage() {
    let lot = filled(1);
    let back = Lot::restore(OWNER, 5, &lot.state_line(), Some(&lot.cars_text())).unwrap();
    let (bay, got) = back.parked().next().unwrap();
    assert_eq!((bay, got), (0, &look()));
    assert!(look().differences(got).is_empty());
    let d = look().differences(&stock());
    for field in [
        LookField::Items,
        LookField::Paints,
        LookField::Plate,
        LookField::Fuel,
    ] {
        assert!(d.has(field), "{field:?}");
    }
    assert_eq!(back.cars_text(), lot.cars_text());
    assert_eq!(fuel_fraction(60.0, 45.0), 0.75);
    assert_eq!(fuel_fraction(0.0, 45.0), 0.0);
}

#[test]
fn at_most_twenty_of_a_hundred_are_made_nearest_first_one_at_a_time() {
    let catalog = Catalog::bundled();
    let text = filled(50).cars_text();
    let mut lot = Lot::restore(OWNER, 5, "l lot 50\n", Some(&text)).unwrap();
    lot.buy(
        at(100_000),
        MORE_ROW,
        &Config::new(&catalog),
        &mut wallet(),
        Prices::Free,
    )
    .unwrap();
    let mut w = World {
        now: 100_000,
        ..World::default()
    };
    w.run(&mut lot, xyz(0), None, 400);
    assert_eq!((lot.made().count(), w.cars.len()), (AT_ONCE, AT_ONCE));
    let d = |k: usize| (xyz(k)[0] - xyz(0)[0]).hypot(xyz(k)[1] - xyz(0)[1]);
    let farthest = lot.made().map(|(b, _)| d(b)).fold(0.0, f32::max);
    let made: Vec<_> = lot.made().map(|c| c.0).collect();
    assert!(
        lot.parked()
            .filter(|(b, _)| !made.contains(b))
            .all(|(b, _)| d(b) >= farthest)
    );
    // Walking the lot never keeps more than the 24 nearest.
    for k in [16, 33, 49, 0] {
        w.run(&mut lot, xyz(k), None, 300);
        assert!(lot.made().count() <= KEEP_RANK);
        assert_eq!(w.cars.len(), lot.made().count());
    }
    assert_eq!(lot.parked().len(), 50);
}

#[test]
fn a_late_car_is_removed_once_and_a_repeated_result_is_ignored() {
    let text = filled(1);
    let mut lot = Lot::restore(OWNER, 5, &text.state_line(), Some(&text.cars_text())).unwrap();
    let mut out = Vec::new();
    lot.tick(at(0), &sight(), &mut out).unwrap();
    lot.tick(at(1), &sight(), &mut out).unwrap();
    let Some(Intent::Spawn { job, .. }) = out.iter().find(|i| matches!(i, Intent::Spawn { .. }))
    else {
        panic!("{out:?}");
    };
    let job = *job;
    lot.tick(at(30_002), &sight(), &mut out).unwrap();
    assert!(lot.making().is_none());
    let late = Sight {
        spawned: Some(Spawned {
            job,
            car: Some([9, 9]),
        }),
        ..sight()
    };
    out.clear();
    lot.tick(at(30_003), &late, &mut out).unwrap();
    assert_eq!(
        out.iter().filter(|i| **i == Intent::Delete([9, 9])).count(),
        1
    );
    out.clear();
    lot.tick(at(30_004), &late, &mut out).unwrap();
    assert!(!out.contains(&Intent::Delete([9, 9])));
}

#[test]
fn a_car_that_cannot_be_read_does_not_hold_the_maker() {
    let parked = filled(2);
    let mut lot = Lot::restore(OWNER, 5, &parked.state_line(), Some(&parked.cars_text())).unwrap();
    let mut out = Vec::new();
    lot.tick(at(0), &sight(), &mut out).unwrap();
    lot.tick(at(1), &sight(), &mut out).unwrap();
    let made = Sight {
        spawned: Some(Spawned {
            job: 1,
            car: Some(CAR),
        }),
        ..sight()
    };
    lot.tick(at(2), &made, &mut out).unwrap();
    lot.tick(at(31_000), &sight(), &mut out).unwrap();
    assert!(lot.making().is_none());
    lot.tick(at(31_001), &sight(), &mut out).unwrap();
    assert_eq!(lot.making().map(|m| m.0), Some(1));
}

#[test]
fn a_car_that_arrives_during_a_park_is_kept_in_its_bay() {
    let parked = filled(1);
    let mut lot = Lot::restore(OWNER, 5, &parked.state_line(), Some(&parked.cars_text())).unwrap();
    let (mut out, rec) = (Vec::new(), look());
    lot.tick(at(0), &sight(), &mut out).unwrap();
    lot.tick(at(1), &sight(), &mut out).unwrap();
    lot.park(at(2), Some(seat(CAR, &rec)), &mut out).unwrap();
    let done = Sight {
        spawned: Some(Spawned {
            job: 1,
            car: Some([9, 9]),
        }),
        ..sight()
    };
    lot.tick(at(3), &done, &mut out).unwrap();
    assert_eq!(lot.made().collect::<Vec<_>>(), [(0, [9, 9])]);
}

#[test]
fn a_failure_reported_during_a_park_does_not_hold_the_maker() {
    let mut lot = owned(5);
    let mut out = Vec::new();
    let t = park(&mut lot, 0, CAR, &look(), &mut out);
    let mut parked = Lot::restore(OWNER, 5, &lot.state_line(), Some(&lot.cars_text())).unwrap();
    out.clear();
    for ms in [t, t + 1] {
        parked.tick(at(ms), &sight(), &mut out).unwrap();
    }
    let job = out
        .iter()
        .find_map(|i| match i {
            Intent::Spawn { job, .. } => Some(*job),
            _ => None,
        })
        .unwrap();
    parked
        .park(at(t + 2), Some(seat([0x20, 1], &look())), &mut out)
        .unwrap();
    out.clear();
    let failed = Sight {
        spawned: Some(Spawned { job, car: None }),
        ..sight()
    };
    parked.tick(at(t + 3), &failed, &mut out).unwrap();
    assert_eq!(parked.making(), None);
    assert_eq!(out, [Intent::ReleaseModel(look().model)]);
}
