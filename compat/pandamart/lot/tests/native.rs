//! Every intent and read audits its v7 IDs against the native table and never dispatches.
//! A handler address proves neither layout nor behaviour.
use pandamart_lot::native::{NativeAdapter, NativeTable, Read, Unsupported};
use pandamart_lot::*;
use std::collections::BTreeSet;

const TSV: &str = include_str!("../../../../tools/romp/sdk-native-table/data/native_table.tsv");

#[test]
fn every_intent_and_read_audits_its_v7_ids_and_never_dispatches() {
    let mut table = NativeTable::parse(TSV).unwrap();
    let car = [1, 2];
    let intents = [
        Intent::Notice(Notice::TakenOut),
        Intent::Persist,
        Intent::LeaveVehicle(car),
        Intent::PutPlayer([0.0; 3]),
        Intent::ClearBay { bay: 0, keep: None },
        Intent::Settle { car, at: bay(0) },
        Intent::Invincible(car, true),
        Intent::Freeze(car, true),
        Intent::Release(car),
        Intent::Delete(car),
        Intent::SuppressParked,
        Intent::RequestModel(1),
        Intent::ReleaseModel(1),
        Intent::Spawn {
            job: 1,
            model: 1,
            at: bay(0),
        },
        Intent::AddItem(car, 1),
        Intent::RemoveItem(car, 1),
        Intent::Plate(car, [0; 8]),
        Intent::Mud(car, 0.0),
        Intent::InteriorDirt(car, 0.0),
        Intent::Dirt(car, 0.0),
        Intent::Fuel(car, 0.0),
        Intent::Light {
            car,
            group: 1,
            on: true,
        },
        Intent::Seed(car, 1),
        Intent::PlaceAircraft(car),
        Intent::CheckTracker(car),
        Intent::MarkCollection {
            aircraft: car,
            model: 1,
        },
        Intent::ClearWarning,
    ];
    let reads = [
        Read::Player,
        Read::Seat,
        Read::Look,
        Read::Bystanders,
        Read::Field,
        Read::Apron,
        Read::Police,
    ];
    let mut calls = BTreeSet::new();
    let mut private = 0;
    for intent in intents {
        match intent.requires() {
            Ok(ids) => calls.extend(ids),
            Err(why) => {
                private += 1;
                assert_eq!(table.apply(intent), Err(Unsupported::NotNative(why)));
            }
        }
    }
    // The plate setter and the seed write have no native.
    assert_eq!(private, 2);
    calls.extend(reads.iter().flat_map(|r| r.requires()));
    let mut missing = Vec::new();
    for &&call in &calls {
        match table.lookup(call as u64) {
            Ok(b) => assert_ne!(b.handler, 0),
            Err(Unsupported::NoHandler(_)) => missing.push(call),
            other => panic!("{call:?}: {other:?}"),
        }
    }
    println!("{} ids, no handler: {missing:?}", calls.len());
    for intent in intents.into_iter().filter(|i| i.requires().is_ok()) {
        let got = table.apply(intent);
        assert!(
            matches!(
                got,
                Err(Unsupported::Disconnected | Unsupported::NoHandler(_))
            ),
            "{intent:?}: {got:?}"
        );
    }
    for read in reads {
        let got = table.read(read);
        assert!(
            matches!(
                got,
                Err(Unsupported::Disconnected | Unsupported::NoHandler(_))
            ),
            "{read:?}: {got:?}"
        );
    }
}
