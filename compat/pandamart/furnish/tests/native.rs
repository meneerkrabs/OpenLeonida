//! Every intent and read audits its v7 IDs against the native table and never dispatches.
//! A handler address proves neither layout nor behaviour.
use pandamart_furnish::native::Call::{self, *};
use pandamart_furnish::native::{NativeAdapter, NativeTable, Read, Unsupported};
use pandamart_furnish::{Intent, Prop};

const TSV: &str = include_str!("../../../../tools/romp/sdk-native-table/data/native_table.tsv");

const ALL: [Call; 19] = [
    SET_ENTITY_COLLISION,
    DRAW_LIGHT_WITH_RANGE,
    DOES_ENTITY_EXIST,
    GET_ENTITY_MODEL,
    SET_ENTITY_COORDS_NO_OFFSET,
    SET_ENTITY_ROTATION,
    FREEZE_ENTITY_POSITION,
    PLACE_OBJECT_ON_GROUND_PROPERLY,
    CREATE_MODEL_HIDE,
    REMOVE_MODEL_HIDE,
    START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE,
    GET_SHAPE_TEST_RESULT,
    GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD,
    GET_FRAME_COUNT,
    GET_GAMEPLAY_CAM_ROT,
    VI_CREATE_OBJECT_ASYNC,
    DELETE_OBJECT,
    IS_MODEL_IN_CDIMAGE,
    GET_ENTITY_COORDS,
];

#[test]
fn every_id_is_in_the_table_and_nothing_is_dispatched() {
    let mut table = NativeTable::parse(TSV).unwrap();
    let mut missing = Vec::new();
    for call in ALL {
        match table.lookup(call as u64) {
            Ok(binding) => assert_ne!(binding.handler, 0),
            Err(Unsupported::NoHandler(hash)) if hash == call as u64 => missing.push(call),
            other => panic!("{call:?}: {other:?}"),
        }
    }
    // The gym lawn's ground height and the frame counter have no handler.
    assert_eq!(
        missing,
        [GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD, GET_FRAME_COUNT]
    );
    let prop = Prop {
        model: 0,
        at: [0.0; 3],
        heading: 0.0,
        nosnap: false,
        tilt: 0.0,
    };
    let (e, at) = ([1, 2], [0.0; 3]);
    for intent in [
        Intent::Capture(true),
        Intent::AskProp { id: 1, prop },
        Intent::DeleteProp(e),
        Intent::PropCollision(e, false),
        Intent::MoveProp(e, at),
        Intent::TurnProp {
            entity: e,
            tilt: 0.0,
            heading: 0.0,
        },
        Intent::GroundProp(e),
        Intent::FreezeProp(e),
        Intent::HideModel {
            at,
            radius: 0.5,
            model: 0,
        },
        Intent::UnhideModel {
            at,
            radius: 0.5,
            model: 0,
        },
        Intent::Light { at, color: [0; 3] },
        Intent::LightOff,
    ] {
        for call in intent.requires() {
            assert!(ALL.contains(call));
        }
        assert!(
            table.apply(intent).is_err(),
            "{intent:?} must never dispatch"
        );
    }
    for read in [
        Read::Player,
        Read::Camera,
        Read::Pool,
        Read::Probe,
        Read::Ground,
    ] {
        assert!(!read.requires().is_empty());
        assert!(table.read(read).is_err(), "{read:?} must never read");
    }
    assert_eq!(table.lookup(0), Err(Unsupported::UnknownHash(0)));
}
