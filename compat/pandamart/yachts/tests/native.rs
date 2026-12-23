//! Every intent and read audits its v7 IDs against the native table and never dispatches.
//! A handler address proves neither layout nor behaviour.
use pandamart_yachts::native::Call::*;
use pandamart_yachts::native::{NativeAdapter, NativeTable, Unsupported};
use pandamart_yachts::{Intent, MoveHull, Notice, Read};
use std::collections::BTreeSet;

const TSV: &str = include_str!("../../../../tools/romp/sdk-native-table/data/native_table.tsv");

#[test]
fn every_intent_and_read_audits_its_v7_ids_and_never_dispatches_a_table_entry() {
    let mut table = NativeTable::parse(TSV).unwrap();
    let intents = [
        Intent::RequestCollision([0.0; 3]),
        Intent::MissionEntity([1, 2]),
        Intent::DeleteCrew {
            role: 0,
            entity: [1, 2],
        },
        Intent::AttachCrew {
            role: 0,
            entity: [1, 2],
            hull: [3, 4],
            offset: [0.0; 3],
            turn: 0.0,
        },
        Intent::MakeCrew {
            role: 0,
            at: [0.0; 3],
            heading: 0.0,
        },
        Intent::AskProp {
            pack: 0,
            model: 0,
            at: [0.0; 3],
            heading: 0.0,
        },
        Intent::ReleaseProp {
            model: 0,
            at: [0.0; 3],
        },
        Intent::AttachProp {
            pack: 0,
            entity: [1, 2],
            hull: [3, 4],
            offset: [0.0; 3],
            turn: 0.0,
        },
        Intent::Offer(None),
        Intent::Drink,
        Intent::Notice(Notice::NoWater),
    ];
    let mut found = BTreeSet::new();
    let mut missing = BTreeSet::new();
    fn audit(
        table: &NativeTable<'_>,
        calls: &[pandamart_yachts::native::Call],
        found: &mut BTreeSet<pandamart_yachts::native::Call>,
        missing: &mut BTreeSet<pandamart_yachts::native::Call>,
    ) {
        for &call in calls {
            match table.lookup(call as u64) {
                Ok(binding) => {
                    assert_ne!(binding.handler, 0);
                    found.insert(call);
                }
                Err(Unsupported::NoHandler(hash)) if hash == call as u64 => {
                    missing.insert(call);
                }
                other => panic!("{call:?}: {other:?}"),
            }
        }
    }
    for intent in intents {
        assert!(
            !intent.requires().is_empty()
                || matches!(
                    intent,
                    Intent::ReleaseProp { .. }
                        | Intent::Offer(_)
                        | Intent::Drink
                        | Intent::Notice(_)
                )
        );
        audit(&table, intent.requires(), &mut found, &mut missing);
        assert_eq!(table.apply(intent), Err(Unsupported::Disconnected));
    }
    let reads = [
        Read::Player,
        Read::Hull,
        Read::Driver,
        Read::Delivery,
        Read::Water,
    ];
    for read in reads {
        assert!(!read.requires().is_empty());
        audit(&table, read.requires(), &mut found, &mut missing);
        if read == Read::Delivery {
            // The read names the missing clock itself; the host supplies Frame.ms instead.
            assert_eq!(
                table.read(read),
                Err(Unsupported::NoHandler(GET_GAME_TIMER as u64))
            );
        } else {
            assert_eq!(table.read(read), Err(Unsupported::Disconnected));
        }
    }
    let move_hull = MoveHull {
        hull: [1, 2],
        at: [0.0; 3],
        yaw: 0.0,
    };
    assert_eq!(move_hull.requires().len(), 4);
    audit(&table, move_hull.requires(), &mut found, &mut missing);
    // Only the clock is missing: the host supplies the monotonic Frame.ms instead.
    assert_eq!(missing, BTreeSet::from([GET_GAME_TIMER]));
    assert_eq!(found.len(), 26);
    assert_eq!(table.lookup(0), Err(Unsupported::UnknownHash(0)));
    // The v7 attach site passes 14 cells and the ped maker 13: both fit the 16-cell transport.
    assert_eq!(
        table.lookup(ATTACH_ENTITY_TO_ENTITY as u64).unwrap().label,
        "ENTITY::ATTACH_ENTITY_TO_ENTITY"
    );
    assert_eq!(
        table
            .lookup(VI_CREATE_PED_FROM_MODEL_ASYNC as u64)
            .unwrap()
            .label,
        "PED::_CREATE_PED_OUTFIT",
        "a risky alias: the name proves no behaviour"
    );
    assert_eq!(
        table.lookup(VI_CREATE_OBJECT_ASYNC as u64).unwrap().label,
        "OBJECT::CREATE_OBJECT_NO_OFFSET"
    );
}
