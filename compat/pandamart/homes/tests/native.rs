//! Every intent and read audits its v7 IDs against the native table and never dispatches.
//! A handler address proves neither layout nor behaviour.
use pandamart_homes::native::Call::{self, *};
use pandamart_homes::native::{NativeAdapter, NativeTable, Read, Unsupported};
use pandamart_homes::{Intent, Prop, Source, Status};
use std::collections::BTreeSet;

const TSV: &str = include_str!("../../../../tools/romp/sdk-native-table/data/native_table.tsv");

const ALL: [Call; 52] = [
    GET_ENTITY_COORDS,
    GET_ENTITY_HEADING,
    SET_ENTITY_COORDS,
    SET_ENTITY_COORDS_NO_OFFSET,
    SET_ENTITY_HEADING,
    SET_ENTITY_ROTATION,
    FREEZE_ENTITY_POSITION,
    SET_ENTITY_VISIBLE,
    DOES_ENTITY_EXIST,
    SET_ENTITY_AS_MISSION_ENTITY,
    GET_INTERIOR_AT_COORDS,
    GET_INTERIOR_FROM_ENTITY,
    PIN_INTERIOR_IN_MEMORY,
    UNPIN_INTERIOR,
    IS_INTERIOR_READY,
    REQUEST_COLLISION_AT_COORD,
    NEW_LOAD_SCENE_START_SPHERE,
    IS_LOAD_SCENE_LOADED,
    NEW_LOAD_SCENE_STOP,
    _REQUEST_DOOR_FLAGS,
    _SET_DOOR_OPEN_RATIO,
    CREATE_MODEL_HIDE,
    REMOVE_MODEL_HIDE,
    ACTIVATE_INTERIOR_ENTITY_SET,
    DEACTIVATE_INTERIOR_ENTITY_SET,
    VI_CREATE_OBJECT_ASYNC,
    PLACE_OBJECT_ON_GROUND_PROPERLY,
    DELETE_OBJECT,
    DELETE_PED,
    SET_PED_AS_NO_LONGER_NEEDED,
    SET_PED_RELATIONSHIP_GROUP_HASH,
    SET_BLOCKING_OF_NON_TEMPORARY_EVENTS,
    _GET_BLOCKING_OF_NON_TEMPORARY_EVENTS,
    CLEAR_PED_TASKS_IMMEDIATELY,
    CLEAR_PED_TASKS,
    SET_PED_KEEP_TASK,
    SET_PED_FLEE_ATTRIBUTES,
    SET_ENTITY_INVINCIBLE,
    TASK_START_SCENARIO_IN_PLACE_HASH,
    TASK_START_SCENARIO_AT_POSITION,
    SET_PED_SHOULD_PLAY_NORMAL_SCENARIO_EXIT,
    ADD_TO_CLOCK_TIME,
    SET_ENTITY_HEALTH,
    CLEAR_PED_BLOOD_DAMAGE,
    CLEAR_PED_ENV_DIRT,
    CLEAR_PED_WETNESS,
    _RESTORE_PED_STAMINA,
    SET_PED_SWEAT,
    IS_MODEL_IN_CDIMAGE,
    _INITIATE_SCREEN_FADE_OUT,
    _REVOKE_SCREEN_FADE_OUT,
    GET_GAME_TIMER,
];

fn intents() -> Vec<Intent> {
    let prop = Prop {
        model: 0,
        at: [0.0; 3],
        heading: 0.0,
        nosnap: false,
        tilt: 0.0,
    };
    let (e, p) = ([1, 2], [0.0; 3]);
    vec![
        Intent::PinInterior(1),
        Intent::UnpinInterior(1),
        Intent::Put(e, [0.0; 4]),
        Intent::Freeze(e, true),
        Intent::Collision(p),
        Intent::LoadScene(p, 50.0),
        Intent::StopScene,
        Intent::DoorFlags {
            door: 1,
            locked: false,
        },
        Intent::DoorRatio { door: 1, open: 1.0 },
        Intent::AskProp { id: 0, prop },
        Intent::PlaceProp { entity: e, prop },
        Intent::DeleteProp(e),
        Intent::HideModel {
            at: p,
            radius: 1.0,
            model: 0,
        },
        Intent::UnhideModel {
            at: p,
            radius: 1.0,
            model: 0,
        },
        Intent::Strip(e, p),
        Intent::Restore(e, p),
        Intent::EntitySet {
            interior: 1,
            set: 1,
            on: true,
        },
        Intent::EntitySet {
            interior: 1,
            set: 1,
            on: false,
        },
        Intent::AskStaff {
            post: 0,
            model: 0,
            at: p,
            heading: 0.0,
        },
        Intent::StaffHeading(e, 0.0),
        Intent::BlockEvents(e, true),
        Intent::KeepTask(e),
        Intent::FleeAttributes(e),
        Intent::Invincible(e),
        Intent::Scenario {
            entity: e,
            name: "dps_stand",
        },
        Intent::NormalExit(e),
        Intent::ClearTasks(e, true),
        Intent::MissionEntity(e),
        Intent::DeleteStaff(e),
        Intent::SetRelation(e, 1),
        Intent::DeleteAmbient(e),
        Intent::AddClock(1, 0),
        Intent::Heal(e),
        Intent::Meal(e),
        Intent::CleanUp(e),
        Intent::RestoreStamina(e),
        Intent::Sweat(e, 1.0),
        Intent::Train,
        Intent::Lie {
            entity: e,
            at: p,
            heading: 0.0,
            recline: true,
            sit: false,
        },
        Intent::FadeOut,
        Intent::FadeRevoke,
        Intent::BedCamera {
            places: [p; 4],
            look: p,
        },
        Intent::Chooser(true),
        Intent::Offer(Source::Door, None),
        Intent::Status(Status::HomeLoading),
    ]
}

#[test]
fn every_id_is_in_the_table_and_nothing_is_dispatched() {
    let mut table = NativeTable::parse(TSV).unwrap();
    let mut missing = BTreeSet::new();
    let mut unknown = BTreeSet::new();
    for call in ALL {
        match table.lookup(call as u64) {
            Ok(binding) => assert_ne!(binding.handler, 0),
            Err(Unsupported::NoHandler(hash)) if hash == call as u64 => {
                missing.insert(call);
            }
            Err(Unsupported::UnknownHash(hash)) if hash == call as u64 => {
                unknown.insert(call);
            }
            other => panic!("{call:?}: {other:?}"),
        }
    }
    // Only the clock has no handler (the host supplies the monotonic Frame.ms).
    assert_eq!(missing, BTreeSet::from([GET_GAME_TIMER]));
    assert_eq!(unknown, BTreeSet::new(), "IDs the table does not list");
    for intent in intents() {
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
        Read::Shell,
        Read::Scene,
        Read::Door,
        Read::Pool,
        Read::People,
        Read::Life,
    ] {
        assert!(!read.requires().is_empty());
        assert!(table.read(read).is_err(), "{read:?} must never read");
    }
    assert_eq!(table.lookup(0), Err(Unsupported::UnknownHash(0)));
}
