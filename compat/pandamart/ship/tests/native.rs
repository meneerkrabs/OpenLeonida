use pandamart_ship::native::{Call::*, Effect, NativeAdapter, NativeTable, Unsupported};
use std::collections::BTreeSet;

const TSV: &str = include_str!("../../../../tools/romp/sdk-native-table/data/native_table.tsv");

#[test]
fn inspect_effects_by_v7_id_never_dispatch_a_table_entry() {
    use Effect::*;
    let mut table = NativeTable::parse(TSV).unwrap();
    let mut found = BTreeSet::new();
    let mut missing = BTreeSet::new();
    for effect in [
        ReadPlayer,
        ReadWaypoint,
        Sound([0.; 2]),
        Place {
            entity: 1,
            at: [0.; 4],
        },
        SpawnVehicle([0.; 4]),
        SpawnHull([0.; 4]),
        SpawnCrew([0.; 4]),
        Attach {
            child: 1,
            parent: 2,
        },
        Steer {
            speed: 12.,
            anchor: false,
        },
        Door {
            entity: 1,
            degrees: 90.,
        },
        Teleport([0.; 4]),
        Animate {
            actor: 1,
            scenario: 0,
        },
        Camera { plate: Some(1) },
        Fade(true),
        Cleanup,
        FrameClock,
        GroundNormal([0.; 3]),
    ] {
        assert!(!effect.requires().is_empty());
        for &call in effect.requires() {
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
        assert!(table.apply(effect).is_err());
    }
    assert_eq!(found.len(), 45);
    assert_eq!(
        missing,
        BTreeSet::from([
            GET_FRAME_TIME,
            GET_FRAME_COUNT,
            GET_GAME_TIMER,
            GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD
        ])
    );
    assert_eq!(table.lookup(0), Err(Unsupported::UnknownHash(0)));
    assert_eq!(
        table.lookup(GET_ENTITY_COORDS as u64).unwrap().verification,
        "console-bewezen"
    );
    assert_eq!(
        table.lookup(VI_CREATE_VEHICLE_ASYNC as u64).unwrap().label,
        "VEHICLE::_CREATE_VEHICLE_FROM_SETUP_ASYNC"
    );
    assert_eq!(
        table.apply(Teleport([0.; 4])),
        Err(Unsupported::TooWide(SET_ENTITY_COORDS, 9))
    );
    assert_eq!(
        table.apply(SpawnVehicle([0.; 4])),
        Err(Unsupported::TooWide(VI_CREATE_VEHICLE_ASYNC, 14))
    );
    assert_eq!(table.apply(ReadPlayer), Err(Unsupported::Disconnected));
    assert_eq!(
        table.apply(AsyncTaskPin),
        Err(Unsupported::NotNative("v7 TASK_PIN is a platform helper"))
    );
}

#[test]
fn corrupt_or_ambiguous_metadata_is_not_a_binding() {
    let header = TSV.lines().next().unwrap();
    let row = TSV.lines().nth(1).unwrap();
    for sample in [
        String::new(),
        format!("{header}\n{row}\n{row}"),
        format!("{header}\n0x1\tX\tbad\tY\tZ\tW"),
    ] {
        assert!(matches!(
            NativeTable::parse(&sample),
            Err(Unsupported::BadTable)
        ));
    }
}
