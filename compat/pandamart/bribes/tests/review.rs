//! Findings of the review against shopbribes.rs.
mod common;
use common::*;
use pandamart_bribes::*;

fn city() -> Rig {
    let r = rich();
    {
        let mut w = r.world.borrow_mut();
        w.nodes = true;
        w.width = 100.0;
    }
    r
}

/// v7 `tick` records the deck's starting level before the look-away clears a returning one
/// (the road and the grace clear before it, the look-away after it).
#[test]
fn a_level_back_in_the_boarding_tick_of_a_look_away_counts_as_brought_aboard() {
    let mut r = rich();
    r.ask(Action::Look);
    r.sight.stars = 2;
    r.bribes.deck_hold(true);
    assert!(r.after(16).contains(&Intent::ClearWanted));
    r.after(300_000);
    r.sight.stars = 1;
    assert!(!r.after(16).contains(&Intent::ClearWanted));
}

/// v7 `retire` reads a place for every entity that exists. One the host cannot place counts
/// as in sight: handed back, neither deleted nor left on the street under our hold.
#[test]
fn an_existing_entity_without_a_readable_place_is_handed_back_at_the_end() {
    let mut r = city();
    r.ask(Action::Road);
    assert!(r.until_staffed(600) < 600);
    let post = r.bribes.blocks().posts()[0];
    for x in r.world.borrow_mut().ents.iter_mut() {
        if x.e == post.car || x.e == post.officer {
            x.at = None;
        }
    }
    r.sight.waypoint = None;
    let out = r.after(16).to_vec();
    assert!(out.contains(&Intent::ReleaseCar(post.car)), "{out:?}");
    assert!(out.contains(&Intent::ReleaseOfficer(post.officer)));
    assert!(!out.contains(&Intent::DeleteVehicle(post.car)));
    assert!(!out.contains(&Intent::DeletePed(post.officer)));
}

const LOST: Intent = Intent::Status(Notice::Unrestored { ceiling: 5 });

fn unrestored() -> Rig {
    let mut r = rich();
    r.ask(Action::Look);
    r.deaf = true;
    r.after(300_000);
    r
}

#[test]
fn a_load_gives_an_unread_restore_its_five_seconds_again() {
    let mut r = unrestored();
    r.bribes.load(OWNER);
    assert!(!r.after(16).contains(&LOST));
    assert!(!r.after(4_999).contains(&LOST));
    assert!(r.after(1).contains(&LOST));
}

#[test]
fn a_restore_lost_at_unload_is_reported_even_after_an_earlier_report() {
    let mut r = unrestored();
    assert!(r.after(5_000).contains(&LOST));
    // Read back, then a second hold that the unload ends.
    r.deaf = false;
    r.after(16);
    r.after(16);
    r.ask(Action::Look);
    r.deaf = true;
    let mut out = Vec::new();
    r.bribes.unload(&mut out);
    assert!(out.contains(&Intent::Release { ceiling: 5 }));
    assert!(r.after(5_001).contains(&LOST));
}

/// A ceiling outside 0 to 6 is unreadable, as for a purchase, not the game's newer value.
#[test]
fn an_impossible_ceiling_reading_does_not_end_the_restore() {
    let mut r = unrestored();
    for garbage in [-1, 7] {
        r.sight.max_wanted = Some(garbage);
        assert!(r.after(16).contains(&Intent::Release { ceiling: 5 }));
        assert!(!r.bribes.drained());
    }
    r.sight.max_wanted = Some(3);
    assert!(r.after(16).is_empty() && r.bribes.drained());
}

/// v7 zeroes the level the deck hold clears before it reads a press: nothing is sold for it.
#[test]
fn a_clear_pressed_as_the_deck_hold_clears_the_star_charges_nothing() {
    let mut r = rich();
    r.bribes.deck_hold(true);
    r.tick();
    r.sight.stars = 1;
    assert_eq!(r.refused(Action::Clear), Refusal::NotWanted);
    assert_eq!(r.spent(), 0);
}
