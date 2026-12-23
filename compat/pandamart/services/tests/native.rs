//! Every read and intent audits its v7 IDs against the native table and never dispatches.
use pandamart_services::native::{Call, NativeAdapter, NativeTable, Read, Unsupported};
use pandamart_services::{Intent, Make};

const TSV: &str = include_str!("../../../../tools/romp/sdk-native-table/data/native_table.tsv");

#[test]
fn every_id_has_a_handler_and_nothing_is_dispatched() {
    let mut table = NativeTable::parse(TSV).unwrap();
    let e = [1, 2];
    let p = [0.0; 3];
    let intents = [
        Intent::Request("m"),
        Intent::Release("m"),
        Intent::Spawn {
            ticket: 1,
            make: Make::Vehicle,
            model: "m",
            at: [0.0; 4],
        },
        Intent::Spawn {
            ticket: 1,
            make: Make::Ped,
            model: "m",
            at: [0.0; 4],
        },
        Intent::Mission(e),
        Intent::OnGround(e),
        Intent::Freeze(e, true),
        Intent::Engine(e, true),
        Intent::Seat {
            ped: e,
            car: e,
            seat: 0,
        },
        Intent::BlockEvents(e, true),
        Intent::Ally(e),
        Intent::Reinforce(e, true),
        Intent::Protect(e, true),
        Intent::Drive {
            driver: e,
            car: e,
            to: p,
            speed: 1.0,
            style: 0,
        },
        Intent::Halt { driver: e, car: e },
        Intent::Handbrake(e, true),
        Intent::Unstick(e),
        Intent::ForwardSpeed(e, 1.0),
        Intent::Place {
            entity: e,
            pos: p,
            pitch: 0.0,
            heading: 0.0,
        },
        Intent::LeaveVehicle(e),
        Intent::NoLongerNeeded(e),
        Intent::Delete(e),
        Intent::RequestCollision(p),
        Intent::Focus(p),
        Intent::ClearFocus,
        Intent::SetHealth(e, 1),
        Intent::EquipMedic(e),
        Intent::CheckWeapon(e),
        Intent::Cover {
            medic: e,
            index: 0,
            targets: [e; 8],
            count: 1,
        },
        Intent::RemoveMedic(e),
        Intent::HomeHandoff {
            home: 1,
            door: [0.0; 4],
        },
        Intent::Status(""),
    ];
    for intent in intents {
        for &call in intent.requires() {
            assert_ne!(table.lookup(call as u64).unwrap().handler, 0, "{call:?}");
        }
        assert_eq!(table.apply(intent), Err(Unsupported::Disconnected));
    }
    // Scene includes the ground query, which the PS5 table has no handler for: no
    // helicopter landing, home handoff or lane recovery can be enabled there.
    assert_eq!(
        table
            .lookup(Call::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD as u64)
            .err(),
        Some(Unsupported::NoHandler(0x9CE6_1954_D5D6_3565))
    );
    assert_eq!(
        table.read(Read::Ground),
        Err(Unsupported::NoHandler(0x9CE6_1954_D5D6_3565))
    );
    for read in [
        Read::Player,
        Read::Waypoint,
        Read::Road,
        Read::Scene,
        Read::Entity,
        Read::Model,
        Read::Attackers,
        Read::Weapons,
        Read::Closet,
    ] {
        for &call in read.requires() {
            assert_ne!(table.lookup(call as u64).unwrap().handler, 0, "{call:?}");
        }
        assert_eq!(table.read(read), Err(Unsupported::Disconnected));
    }
}
