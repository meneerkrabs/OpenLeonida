//! Every read and intent audits its v7 IDs against the native table and never dispatches.
use pandamart_bribes::Intent;
use pandamart_bribes::native::{NativeAdapter, NativeTable, Read, Unsupported};

const TSV: &str = include_str!("../../../../tools/romp/sdk-native-table/data/native_table.tsv");

#[test]
fn every_id_has_a_handler_and_nothing_is_dispatched() {
    let mut table = NativeTable::parse(TSV).unwrap();
    for read in [
        Read::Player,
        Read::Wanted,
        Read::Waypoint,
        Read::Vehicle,
        Read::Camera,
        Read::Fleet,
        Read::Nodes,
        Read::Maker,
        Read::Airport,
    ] {
        for &call in read.requires() {
            assert_ne!(table.lookup(call as u64).unwrap().handler, 0, "{call:?}");
        }
        assert_eq!(table.read(read), Err(Unsupported::Disconnected));
    }
    let e = [1, 2];
    for intent in [
        Intent::ClearWanted,
        Intent::Hold {
            quiet_traffic: false,
        },
        Intent::Hold {
            quiet_traffic: true,
        },
        Intent::Release { ceiling: 5 },
        Intent::RemoveTraffic {
            car: [1, 2],
            driver: [3, 4],
        },
        Intent::DeclineWarning,
        Intent::MissionEntity(e),
        Intent::Freeze(e, true),
        Intent::Coords(e, [0.0; 3]),
        Intent::Rotation(e, 0.0),
        Intent::Heading(e, 0.0),
        Intent::Settle(e),
        Intent::ClearTasks(e),
        Intent::Scenario(e),
        Intent::BlockEvents(e, true),
        Intent::KeepTask(e, true),
        Intent::Relation(e),
        Intent::Loadout(e),
        Intent::Look {
            car: e,
            state: None,
        },
        Intent::Look {
            car: e,
            state: Some(1),
        },
        Intent::Doors(e, 2),
        Intent::ReleaseCar(e),
        Intent::ReleaseOfficer(e),
        Intent::DeleteVehicle(e),
        Intent::DeletePed(e),
        Intent::Status(pandamart_bribes::Notice::Watching),
    ] {
        for &call in intent.requires() {
            assert_ne!(
                table.lookup(call as u64).unwrap().handler,
                0,
                "{call:?} for {intent:?}"
            );
        }
        assert_eq!(table.apply(intent), Err(Unsupported::Disconnected));
    }
}
