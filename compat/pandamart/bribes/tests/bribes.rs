mod common;
use common::*;
use pandamart_bribes::*;
use pandamart_wallet::{
    Error, Funds, MuutatieAdapter, Prices, Session, Snapshot, Wallet, WriteError,
};

const HOLD: Intent = Intent::Hold {
    quiet_traffic: false,
};
const QUIET: Intent = Intent::Hold {
    quiet_traffic: true,
};
const RELEASE: Intent = Intent::Release { ceiling: 5 };

#[test]
fn prices_and_times_match_v7() {
    let cfg = config("");
    assert_eq!(
        [0, 1, 2, 3, 4, 5, 6, 9].map(|n| clear_price(n, &cfg)),
        [0, 5_000, 10_000, 20_000, 40_000, 80_000, 160_000, 160_000]
    );
    assert_eq!(
        [0.0, 100.0, 640.0, 1234.0, 6000.0].map(|m| road_price(m, &cfg)),
        [5_000, 6_000, 11_500, 17_500, 60_000]
    );
    assert_eq!(
        [0.0, 1000.0, 100_000.0].map(|m| road_seconds(m, &cfg)),
        [60, 160, 600]
    );
}

#[test]
fn clear_gives_grace_then_restores_the_ceiling() {
    let mut r = rich();
    r.sight.stars = 2;
    let out = r.ask(Action::Clear);
    assert!(out.contains(&Intent::ClearWanted) && out.contains(&HOLD));
    assert_eq!(r.spent(), 10_000);
    // A level coming back during the grace is cleared again, and costs nothing.
    r.sight.stars = 3;
    assert!(r.after(10_000).contains(&Intent::ClearWanted));
    assert_eq!(r.refused(Action::Clear), Refusal::NotWanted);
    assert_eq!(r.after(19_998), [HOLD]);
    assert_eq!(r.after(1), [RELEASE]);
    assert!(!r.bribes.holding() && !r.bribes.drained());
    assert!(r.after(1).is_empty() && r.bribes.drained());
    assert_eq!(r.spent(), 10_000);
}

#[test]
fn look_away_lasts_five_real_minutes() {
    let mut r = rich();
    let out = r.ask(Action::Look);
    assert!(out.contains(&Intent::Status(Notice::LookingAway {
        paid: 25_000,
        minutes: 5
    })));
    assert_eq!(r.sight.max_wanted, Some(0));
    assert_eq!(r.refused(Action::Look), Refusal::LookActive);
    assert_eq!(r.refused(Action::Road), Refusal::LookActive);
    let row = r.bribes.row(Action::Look, &r.sight, &r.cfg);
    assert_eq!(row.left_ms, Some(299_998));
    assert_eq!(r.after(299_997), [HOLD]);
    assert_eq!(r.after(1), [Intent::Status(Notice::Watching), RELEASE]);
    assert_eq!(r.sight.max_wanted, Some(5));
    assert_eq!(r.spent(), 25_000);
}

#[test]
fn refusals_charge_nothing() {
    let mut r = rich();
    assert_eq!(r.refused(Action::Clear), Refusal::NotWanted);
    r.sight.stars = 1;
    assert_eq!(r.refused(Action::Look), Refusal::Wanted);
    assert_eq!(r.refused(Action::Road), Refusal::Wanted);
    r.sight.mission = true;
    for a in [Action::Clear, Action::Look, Action::Road] {
        assert_eq!(r.refused(a), Refusal::Mission);
        assert_eq!(
            r.bribes.row(a, &r.sight, &r.cfg).blocked,
            Some(Refusal::Mission)
        );
    }
    (r.sight.mission, r.sight.stars) = (false, 0);
    r.sight.waypoint = None;
    assert_eq!(r.refused(Action::Road), Refusal::NoMarker);
    r.sight.waypoint = Some([f32::NAN, 0.0, 0.0]);
    assert_eq!(r.refused(Action::Road), Refusal::NoMarker);
    r.sight.waypoint = Some([0.0, 99.0, 0.0]);
    assert_eq!(r.refused(Action::Road), Refusal::TooClose);
    r.sight.waypoint = Some(MARKER);
    r.sight.pos = [f32::NAN; 3];
    assert_eq!(r.refused(Action::Road), Refusal::TooClose);
    r.sight.pos = [0.0; 3];
    for unreadable in [None, Some(-1), Some(7)] {
        r.sight.max_wanted = unreadable;
        assert_eq!(r.refused(Action::Look), Refusal::NoCeiling);
    }
    r.sight.max_wanted = Some(5);
    r.sight.ready = false;
    assert_eq!(r.refused(Action::Look), Refusal::NotReady);
    assert!(r.bribes.drained());

    let mut poor = rig(funded(10));
    assert_eq!(
        poor.refused(Action::Look),
        Refusal::Payment(Error::Short(24_990))
    );
    assert!(!poor.bribes.holding());
}

#[test]
fn free_mode_charges_nothing() {
    let mut r = rig(funded(0));
    r.prices = Prices::Free;
    assert!(r.ask(Action::Look).contains(&HOLD));
    assert_eq!(r.wallet.funds().cash, 0);
}

/// Money whose write is never confirmed.
struct Lost;
impl MuutatieAdapter for Lost {
    fn read(&mut self) -> Result<Snapshot, Error> {
        Ok(Snapshot {
            session: Session {
                profile: 77,
                generation: 0,
            },
            funds: Funds {
                cash: RICH,
                buckme: 0,
            },
        })
    }
    fn compare_write(&mut self, _: Snapshot, _: Funds) -> Result<Snapshot, WriteError> {
        Err(WriteError::Uncertain)
    }
}

#[test]
fn an_unconfirmed_payment_grants_nothing_and_is_not_retried() {
    let session = Session {
        profile: 77,
        generation: 0,
    };
    let mut r = rig(Wallet::connect(session, Lost).unwrap());
    for _ in 0..2 {
        let out = r.ask(Action::Look);
        assert!(matches!(
            out,
            [Intent::Status(Notice::Refused {
                why: Refusal::Payment(_),
                ..
            })]
        ));
    }
    assert!(r.bribes.drained() && r.wallet.frozen());
}

#[test]
fn a_look_bought_in_the_grace_keeps_the_first_ceiling() {
    let mut r = rich();
    r.sight.stars = 1;
    r.ask(Action::Clear);
    assert_eq!(r.sight.max_wanted, Some(0));
    r.ask(Action::Look);
    assert_eq!(
        r.after(60_000),
        [HOLD],
        "the grace ends inside the look-away"
    );
    assert!(r.after(240_000).contains(&RELEASE));
}

#[test]
fn a_road_ending_inside_the_grace_still_restores_the_ceiling() {
    let mut r = rich();
    r.sight.stars = 1;
    r.ask(Action::Clear);
    assert!(r.ask(Action::Road).contains(&QUIET));
    r.sight.pos = [0.0, 970.0, 0.0];
    assert_eq!(
        r.after(1_000),
        [Intent::Status(Notice::RoadOpen(Opened::Arrived)), HOLD]
    );
    assert_eq!(r.after(60_000), [RELEASE]);
    assert_eq!(r.sight.max_wanted, Some(5));
}

#[test]
fn the_road_ends_on_arrival_marker_removal_or_deadline() {
    for (why, pos, marker, wait) in [
        (Opened::Arrived, [0.0, 961.0, 0.0], Some(MARKER), 1_000),
        (Opened::MarkerGone, [0.0; 3], None, 1_000),
        (Opened::Time, [0.0; 3], Some(MARKER), 159_999),
    ] {
        let mut r = rich();
        let out = r.ask(Action::Road);
        assert!(out.contains(&Intent::Status(Notice::RoadClear {
            paid: 15_000,
            seconds: 160
        })));
        assert_eq!(r.refused(Action::Road), Refusal::RoadActive);
        assert_eq!(r.refused(Action::Look), Refusal::RoadActive);
        // A moved marker does not move the paid destination.
        r.sight.waypoint = Some([500.0, 500.0, 0.0]);
        assert_eq!(r.after(1), [QUIET]);
        (r.sight.pos, r.sight.waypoint) = (pos, marker);
        let out = r.after(wait - 3).to_vec();
        if why == Opened::Time {
            assert!(out.contains(&QUIET));
            assert!(r.after(1).contains(&RELEASE));
        } else {
            assert_eq!(out, [Intent::Status(Notice::RoadOpen(why)), RELEASE]);
        }
        assert_eq!(r.sight.max_wanted, Some(5));
        assert_eq!(r.spent(), 15_000);
    }
}

#[test]
fn a_late_restore_is_asked_again_until_it_reads_back() {
    let mut r = rich();
    r.ask(Action::Look);
    r.deaf = true;
    assert!(r.after(300_000).contains(&RELEASE));
    assert_eq!(r.after(100), [RELEASE]);
    assert_eq!(
        r.after(5_000),
        [RELEASE, Intent::Status(Notice::Unrestored { ceiling: 5 })]
    );
    assert_eq!(r.after(5_000), [RELEASE], "reported once");
    // A purchase now keeps 5, not the 0 still read.
    r.deaf = false;
    r.ask(Action::Look);
    assert!(r.after(300_000).contains(&RELEASE));
    assert!(r.after(1).is_empty() && r.bribes.drained());
}

#[test]
fn a_newer_ceiling_from_the_game_is_left_alone() {
    let mut r = rich();
    r.ask(Action::Look);
    r.deaf = true;
    r.after(300_000);
    r.sight.max_wanted = Some(3);
    assert!(r.after(1).is_empty() && r.bribes.drained());
}

#[test]
fn a_load_ends_everything_and_restores_the_ceiling() {
    let mut r = rich();
    r.sight.stars = 1;
    r.ask(Action::Clear);
    r.ask(Action::Road);
    let next = Owner {
        generation: 2,
        actor: [8, 8],
        ..OWNER
    };
    r.bribes.load(next);
    // A sight from before the load does nothing.
    assert!(r.ask(Action::Look).is_empty());
    r.sight.frame = Frame { owner: next, ms: 0 };
    r.sight.ready = false;
    assert!(r.tick().is_empty());
    r.sight.ready = true;
    assert_eq!(
        r.tick(),
        [Intent::Status(Notice::RoadOpen(Opened::Ended)), RELEASE]
    );
    assert!(!r.bribes.holding());
}

#[test]
fn an_older_frame_is_ignored_and_unload_releases() {
    let mut r = rich();
    r.ask(Action::Look);
    r.sight.frame.ms = 0;
    r.sight.asked = Some(Action::Look);
    assert!(r.tick().is_empty());
    let mut out = Vec::new();
    r.bribes.unload(&mut out);
    assert_eq!(out, [RELEASE]);
    assert!(!r.bribes.holding());
    let mut idle = rich();
    idle.bribes.unload(&mut out);
    assert!(out.is_empty() && idle.bribes.drained());
}

fn removed(out: &[Intent]) -> Vec<u64> {
    out.iter()
        .filter_map(|i| match *i {
            Intent::RemoveTraffic { car, .. } => Some(car[0]),
            _ => None,
        })
        .collect()
}

#[test]
fn the_sweep_takes_only_driven_bystanders_in_the_lane_ahead() {
    let mut r = rich();
    let ahead = [0.0, 40.0, 0.0];
    let mut cars = vec![
        car(1, ahead),
        car(2, [20.0, 40.0, 0.0]), // beside the lane
        car(3, [0.0, -30.0, 0.0]), // behind
        car(4, [0.0, 80.0, 0.0]),  // past 70 m
        car(5, [0.0, 40.0, 9.0]),  // another level
        car(6, ahead),             // his own
        car(7, ahead),             // a mission car
        car(8, ahead),             // parked
        car(9, ahead),             // a player passenger
        car(10, ahead),            // a mission passenger
        car(11, ahead),            // he sits in it
    ];
    cars[6].mission = true;
    cars[7].seats[0] = None;
    let passenger = |ped, player, mission| {
        Some(Occupant {
            ped,
            player,
            mission,
        })
    };
    cars[8].seats[2] = passenger([50, 1], true, false);
    cars[9].seats[3] = passenger([51, 1], false, true);
    cars[10].seats[1] = passenger(OWNER.actor, false, false);
    r.road.0 = cars;
    r.sight.vehicle = Some([6, 1]);
    r.sight.heading = Some(0.0);
    assert_eq!(removed(r.ask(Action::Road)), [1]);
    assert_eq!(removed(r.after(499)), [] as [u64; 0]);
    assert_eq!(removed(r.after(1)), [1]);
    // Driving east since the last sweep turns the lane with him.
    r.road.0 = vec![car(12, [50.0, 0.0, 0.0]), car(13, ahead)];
    r.sight.pos = [10.0, 0.0, 0.0];
    assert_eq!(removed(r.after(500)), [12]);
}

#[test]
fn another_profiles_wallet_buys_nothing_but_the_restore_still_happens() {
    let mut r = rich();
    r.ask(Action::Look);
    r.wallet = Wallet::funded(
        78,
        Funds {
            cash: RICH,
            buckme: 0,
        },
    )
    .unwrap();
    assert_eq!(r.refused(Action::Clear), Refusal::NotReady);
    assert!(r.after(300_000).contains(&RELEASE));
}

#[test]
fn the_deck_hold_clears_a_star_that_began_aboard_but_not_one_he_brought() {
    let mut r = rich();
    // Not aboard: a level is his own business.
    r.sight.stars = 1;
    assert!(!r.after(16).contains(&Intent::ClearWanted));
    // A level he brought aboard is left alone, however it grows.
    r.bribes.deck_hold(true);
    assert!(!r.after(16).contains(&Intent::ClearWanted));
    r.sight.stars = 2;
    assert!(!r.after(16).contains(&Intent::ClearWanted));
    r.bribes.deck_hold(false);
    assert!(!r.after(16).contains(&Intent::ClearWanted));
    // He came aboard clean: a star that began on the decks is cleared, once.
    r.sight.stars = 0;
    r.bribes.deck_hold(true);
    assert!(r.after(16).is_empty());
    r.sight.stars = 1;
    assert_eq!(r.after(16), [Intent::ClearWanted]);
    assert_eq!(r.sight.stars, 0);
    assert!(r.after(16).is_empty());
    r.sight.stars = 3;
    assert_eq!(r.after(16), [Intent::ClearWanted]);
    // Off the decks: a level is his own again.
    r.bribes.deck_hold(false);
    assert!(r.after(16).is_empty());
    r.sight.stars = 1;
    assert!(!r.after(16).contains(&Intent::ClearWanted));
    // With a look-away on, the same star is cleared once, not twice.
    r.bribes.deck_hold(true);
    r.sight.stars = 0;
    r.ask(Action::Look);
    r.sight.stars = 1;
    let out = r.after(16).to_vec();
    assert_eq!(out, [Intent::ClearWanted, HOLD]);
}

#[test]
fn the_airport_warning_is_declined_for_a_clean_owner_on_restricted_ground() {
    let mut r = rich();
    let runway = [-2554.73, -270., 4.68];
    let warning = Air {
        owner: true,
        score: 0,
        incident: -1,
        restricted: Some(true),
        dispatch: Some(WARNING),
    };
    // Off the airside, or without a reading: nothing.
    r.sight.air = warning;
    assert!(r.after(16).is_empty());
    assert_eq!(r.bribes.airport().last(), None);
    r.sight.pos = runway;
    assert_eq!(r.after(16), [Intent::DeclineWarning]);
    assert_eq!(r.bribes.airport().last(), Some((WARNING, true)));
    // Every tick while it shows.
    assert_eq!(r.after(16), [Intent::DeclineWarning]);
    // Public ground, another dispatch, a star of his own, a score, an incident, a mission,
    // another owner, or an unreadable game: never cleared.
    for air in [
        Air {
            restricted: Some(false),
            ..warning
        },
        Air {
            dispatch: Some(0x1234_5678),
            ..warning
        },
        Air {
            owner: false,
            ..warning
        },
        Air {
            restricted: None,
            ..warning
        },
        Air {
            dispatch: None,
            ..warning
        },
    ] {
        r.sight.air = air;
        assert!(r.after(16).is_empty(), "{air:?}");
    }
    for (stars, air) in [
        (1, warning),
        (
            0,
            Air {
                score: 1,
                ..warning
            },
        ),
        (
            0,
            Air {
                incident: 0,
                ..warning
            },
        ),
    ] {
        r.sight.stars = stars;
        r.sight.air = air;
        assert!(r.after(16).is_empty());
    }
    r.sight.stars = 0;
    r.sight.air = warning;
    r.sight.mission = true;
    assert!(r.after(16).is_empty());
    r.sight.mission = false;
    // The reading is dropped when he is not eligible, and kept while he is.
    assert_eq!(r.bribes.airport().last(), None);
    r.sight.air = Air {
        restricted: Some(false),
        ..warning
    };
    assert!(r.after(16).is_empty());
    assert_eq!(r.bribes.airport().last(), Some((WARNING, false)));
    // Not before the save is ready.
    r.sight.air = warning;
    r.sight.ready = false;
    assert!(r.tick().is_empty());
    r.sight.ready = true;
    assert_eq!(r.after(16), [Intent::DeclineWarning]);
    // A load forgets it.
    r.bribes.load(OWNER);
    assert_eq!(r.bribes.airport().last(), None);
}

#[test]
fn the_deck_hold_counts_a_held_level_as_clean_and_a_load_forgets_it() {
    let mut r = rich();
    r.sight.stars = 1;
    r.ask(Action::Clear);
    // A level returning in the clear's grace as he steps aboard is not one he brought.
    r.bribes.deck_hold(true);
    r.sight.stars = 1;
    assert_eq!(r.after(16), [Intent::ClearWanted, HOLD]);
    r.after(30_000);
    r.after(1);
    r.sight.stars = 1;
    assert_eq!(r.after(16), [Intent::ClearWanted]);
    r.bribes.load(OWNER);
    r.sight.stars = 1;
    assert!(
        r.after(16).is_empty(),
        "the host says again whether he is aboard"
    );
}
