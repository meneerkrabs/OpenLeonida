//! Every read and intent audits its v7 IDs against the native table and never dispatches.
use pandamart_bribes::Intent;
use pandamart_bribes::native::{NativeAdapter, NativeTable, Read, Unsupported};

const TSV: &str = include_str!("../../../../tools/romp/sdk-native-table/data/native_table.tsv");

#[test]
fn every_id_has_a_handler_and_nothing_is_dispatched() {
    let mut table = NativeTable::parse(TSV).unwrap();
    for read in [Read::Player, Read::Wanted, Read::Waypoint, Read::Vehicle] {
        for &call in read.requires() {
            assert_ne!(table.lookup(call as u64).unwrap().handler, 0, "{call:?}");
        }
        assert_eq!(table.read(read), Err(Unsupported::Disconnected));
    }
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
    ] {
        for &call in intent.requires() {
            assert_ne!(table.lookup(call as u64).unwrap().handler, 0, "{call:?}");
        }
        assert_eq!(table.apply(intent), Err(Unsupported::Disconnected));
    }
}
