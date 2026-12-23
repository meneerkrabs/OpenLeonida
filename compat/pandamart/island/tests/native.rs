//! Every read and intent audits its v7 IDs against the native table and never dispatches.
//! The two IDs without a PS5 handler are the known gaps: the frame counter the carried
//! duffel's dedupe skips without, and the ground query the gym and the circuits wait on.
use pandamart_island::Intent;
use pandamart_island::native::{Call, NativeAdapter, NativeTable, Read, Unsupported};
use std::collections::BTreeSet;

const TSV: &str = include_str!("../../../../tools/romp/sdk-native-table/data/native_table.tsv");

#[test]
fn every_id_has_a_handler_except_the_two_known_gaps_and_nothing_is_dispatched() {
    let mut table = NativeTable::parse(TSV).unwrap();
    let mut found = BTreeSet::new();
    let mut missing = BTreeSet::new();
    for read in [
        Read::Player,
        Read::Peds,
        Read::Models,
        Read::Ground,
        Read::Frames,
        Read::Bones,
        Read::Waypoint,
        Read::Bank,
    ] {
        assert!(!read.requires().is_empty());
        for &call in read.requires() {
            match table.lookup(call as u64) {
                Ok(binding) => {
                    assert_ne!(binding.handler, 0, "{read:?} {call:?}");
                    found.insert(call);
                }
                Err(Unsupported::NoHandler(hash)) if hash == call as u64 => {
                    missing.insert(call);
                }
                other => panic!("{read:?} {call:?}: {other:?}"),
            }
        }
        if read.requires().iter().any(|c| missing.contains(c)) {
            let gap = read
                .requires()
                .iter()
                .find(|c| missing.contains(c))
                .unwrap();
            assert_eq!(table.read(read), Err(Unsupported::NoHandler(*gap as u64)));
        } else {
            assert_eq!(table.read(read), Err(Unsupported::Disconnected));
        }
    }
    let intent = |loot: bool| {
        vec![
            Intent::HideModel {
                at: [0.0; 3],
                radius: 1.0,
                model: 1,
            },
            Intent::UnhideModel {
                at: [0.0; 3],
                radius: 1.0,
                model: 1,
            },
            Intent::MissionEntity([1, 1]),
            Intent::BlockEvents([1, 1]),
            Intent::KeepTask([1, 1]),
            Intent::Invincible([1, 1]),
            Intent::Freeze([1, 1], true),
            Intent::Put([1, 1], [0.0; 3]),
            Intent::Heading([1, 1], 0.0),
            Intent::Walk([1, 1], [0.0; 3]),
            Intent::Face([1, 1], [0.0; 3], 1_000),
            Intent::BagCollision([1, 1], false),
            Intent::CarryBag {
                bag: [1, 1],
                at: [0.0; 3],
                pitch: 0.0,
            },
            Intent::DeletePed([1, 1]),
            Intent::DeleteProp([1, 1]),
            Intent::Relation([1, 1], 2),
            Intent::Waypoint([0.0; 3]),
            Intent::RefreshMarkers,
            Intent::Offer(None),
            Intent::Offer(Some((
                0.0,
                if loot {
                    pandamart_island::Line::Held
                } else {
                    pandamart_island::Line::Counting
                },
            ))),
            Intent::Status(pandamart_island::Status::Sold(1)),
        ]
    };
    for i in intent(false).into_iter().chain(intent(true)) {
        for &call in i.requires() {
            match table.lookup(call as u64) {
                Ok(binding) => {
                    assert_ne!(binding.handler, 0, "{i:?} {call:?}");
                    found.insert(call);
                }
                Err(Unsupported::NoHandler(hash)) if hash == call as u64 => {
                    missing.insert(call);
                }
                other => panic!("{i:?} {call:?}: {other:?}"),
            }
        }
        if i.requires().iter().any(|c| missing.contains(c)) {
            let gap = i.requires().iter().find(|c| missing.contains(c)).unwrap();
            assert_eq!(table.apply(i), Err(Unsupported::NoHandler(*gap as u64)));
        } else {
            assert_eq!(table.apply(i), Err(Unsupported::Disconnected));
        }
    }
    // The v7 keys this slice adds to the audit's map, by literal from the sources.
    for (call, name) in [
        (Call::CREATE_MODEL_HIDE, "CREATE_MODEL_HIDE"),
        (Call::REMOVE_MODEL_HIDE, "REMOVE_MODEL_HIDE"),
        (Call::TASK_GO_STRAIGHT_TO_COORD, "TASK_GO_STRAIGHT_TO_COORD"),
        (
            Call::TASK_TURN_PED_TO_FACE_COORD,
            "TASK_TURN_PED_TO_FACE_COORD",
        ),
        (
            Call::GET_ENTITY_BONE_INDEX_BY_NAME,
            "GET_ENTITY_BONE_INDEX_BY_NAME",
        ),
        (
            Call::GET_WORLD_POSITION_OF_ENTITY_BONE,
            "GET_WORLD_POSITION_OF_ENTITY_BONE",
        ),
        (
            Call::SET_PED_RELATIONSHIP_GROUP_HASH,
            "SET_PED_RELATIONSHIP_GROUP_HASH",
        ),
        (Call::IS_MODEL_A_PED, "IS_MODEL_A_PED"),
        (Call::SET_PED_DESIRED_HEADING, "SET_PED_DESIRED_HEADING"),
    ] {
        assert!(
            found.contains(&call),
            "{name} has a PS5 handler in the table"
        );
    }
    assert_eq!(
        missing,
        BTreeSet::from([
            Call::GET_FRAME_COUNT,
            Call::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD
        ])
    );
    // The native table's name for the walk is the ped's, and the bone index is by name.
    assert_eq!(
        Call::TASK_TURN_PED_TO_FACE_COORD as u64,
        0xF53C_7A8E_E225_6CF5
    );
    assert_eq!(
        Call::GET_ENTITY_BONE_INDEX_BY_NAME as u64,
        0x3893_EDB1_4535_7016
    );
    // The income request's key is a joaat, as v7's shopmoney names it.
    assert_eq!(
        pandamart_island::pay::INCOME_KEY,
        pandamart_island::joaat("larp_business_income")
    );
}
