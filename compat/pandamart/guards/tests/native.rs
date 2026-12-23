//! Every read and intent audits its v7 IDs against the native table and never dispatches.
use pandamart_guards::Intent;
use pandamart_guards::native::{NativeAdapter, NativeTable, Read, Unsupported};

const TSV: &str = include_str!("../../../../tools/romp/sdk-native-table/data/native_table.tsv");

#[test]
fn every_id_has_a_handler_and_nothing_is_dispatched() {
    let mut table = NativeTable::parse(TSV).unwrap();
    for read in [
        Read::Player,
        Read::Ped,
        Read::Vehicle,
        Read::Group,
        Read::Spot,
        Read::Model,
        Read::Duty,
    ] {
        for &call in read.requires().unwrap() {
            assert_ne!(table.lookup(call as u64).unwrap().handler, 0, "{call:?}");
        }
        assert_eq!(table.read(read), Err(Unsupported::Disconnected));
    }
    for read in [
        Read::PedPool,
        Read::EntityTable,
        Read::Objective,
        Read::TaskPin,
    ] {
        assert!(matches!(table.read(read), Err(Unsupported::NotNative(_))));
    }
    let (p, v) = ([1, 2], [3, 4]);
    for intent in [
        Intent::Offer(None),
        Intent::AskPed {
            request: 1,
            model: 1,
            at: [0.0; 3],
            heading: 0.0,
        },
        Intent::MissionEntity(p),
        Intent::DeletePed(p),
        Intent::NoLongerNeeded(p),
        Intent::Relationship(p, 1),
        Intent::BlockEvents(p, false),
        Intent::FleeAttributes(p),
        Intent::CombatAttribute(p, 7, true),
        Intent::CombatAbility(p, 1),
        Intent::Accuracy(p, 35),
        Intent::ConfigFlag(p, 7),
        Intent::IgnoreCrimes(p),
        Intent::BehaviorTag(p, 1),
        Intent::BuddyMode(p),
        Intent::Health(p, 200),
        Intent::Loadout(p, 1),
        Intent::CreateGroup { leader: p },
        Intent::SetUpGroup(v),
        Intent::Join(p, v),
        Intent::LeaveGroup(p),
        Intent::FollowOffset {
            ped: p,
            leader: p,
            offset: [0.0; 3],
            speed: 2.0,
            timeout_ms: 1,
            persist: true,
        },
        Intent::ClearTasks(p),
        Intent::StandStill(p),
        Intent::Scenario(p, 1),
        Intent::EnterVehicle {
            ped: p,
            vehicle: v,
            seat: 0,
        },
        Intent::IntoVehicle {
            ped: p,
            vehicle: v,
            seat: 0,
        },
        Intent::LeaveVehicle(p),
        Intent::MoveTo(p, [0.0; 3]),
        Intent::Combat { ped: p, target: p },
    ] {
        for &call in intent.requires() {
            assert_ne!(table.lookup(call as u64).unwrap().handler, 0, "{call:?}");
        }
        assert_eq!(table.apply(intent), Err(Unsupported::Disconnected));
    }
}
