mod common;
use common::*;
use pandamart_furnish::scene::{ORIGINALS, purchase_id};
use pandamart_furnish::{BELVILLE, Input, Intent, Notice, ProductRequest, Request, View, plan};
use pandamart_homes::way::{VICE_SEVEN_CONDO, WAYS};
use pandamart_wallet::Kind;

/// The snake plant: one part, and a small footprint.
const PLANT: u16 = 11;
const PRICE_OF: fn(u16) -> u32 = |k| plan::price(&cfg(), k);

fn bought_plant() -> (World, u32) {
    let mut w = World::new(10_000);
    w.open();
    w.preview(PLANT);
    let id = w.moving().0;
    assert_eq!(w.moving().4, None, "clear spot");
    w.press(accept());
    assert!(w.furniture.layout().owned(HOME, id));
    w.run(3);
    (w, id)
}

#[test]
fn preview_is_free_and_solid_only_after_buying_at_the_previewed_pose() {
    let mut w = World::new(10_000);
    w.open();
    w.preview(PLANT);
    let (id, at, heading, price, error) = w.moving();
    assert_eq!(id, purchase_id(PLANT, 0));
    assert_eq!((price, error), (Some(PRICE_OF(PLANT)), None));
    assert_eq!(w.cash(), 10_000, "a preview costs nothing");
    let preview = w.piece(id);
    assert_eq!(preview.len(), 1);
    assert!(!preview[0].collision, "a preview is not solid");

    w.press(accept());
    assert_eq!(w.cash(), 10_000 - PRICE_OF(PLANT));
    assert!(matches!(
        w.wallet.log().next_back().unwrap().kind,
        Kind::Charge(k) if k.name() == "furniture_snake_plant"
    ));
    assert_eq!(
        w.furniture.notice(w.now),
        Some(Notice::Bought(PRICE_OF(PLANT)))
    );
    let saved = w.furniture.layout().get(HOME, id).unwrap();
    assert_eq!(
        (saved.at, saved.heading, saved.stored),
        (at, heading, false)
    );
    w.run(3);
    let placed = w.piece(id);
    assert_eq!(placed.len(), 1);
    assert_eq!(
        placed[0].entity, preview[0].entity,
        "the same prop, no respawn"
    );
    assert!(placed[0].collision);
    assert_eq!(placed[0].prop.at, preview[0].prop.at);
    assert_eq!(placed[0].prop.heading, preview[0].prop.heading);
}

#[test]
fn turning_and_moving_the_preview_is_what_gets_saved() {
    let mut w = World::new(10_000);
    w.open();
    w.preview(PLANT);
    let start = w.moving().1;
    w.press(Input {
        select: -1,
        movement: [1.0, 0.0],
        ..Input::default()
    });
    w.run(2);
    let (id, at, heading, _, error) = w.moving();
    assert_eq!(heading, 15.0);
    assert!(at[0] > start[0], "{at:?} {start:?}");
    assert_eq!(error, None);
    w.press(accept());
    let saved = w.furniture.layout().get(HOME, id).unwrap();
    assert_eq!((saved.at, saved.heading), (at, heading));
}

#[test]
fn cancel_removes_a_new_preview_and_charges_nothing() {
    let mut w = World::new(10_000);
    w.open();
    let before = w.world.len();
    w.preview(PLANT);
    let id = w.moving().0;
    w.press(back());
    w.run(2);
    assert_eq!(w.cash(), 10_000);
    assert!(w.piece(id).is_empty());
    assert_eq!(w.world.len(), before);
    assert!(w.furniture.save_lines().is_empty());
}

#[test]
fn cancel_puts_a_moved_original_back() {
    let mut w = World::at(VICE_SEVEN_CONDO, 10_000);
    w.run(100);
    w.open();
    let View::Item { id, .. } = w.view() else {
        panic!("{:?}", w.view())
    };
    let before = w.piece(id);
    assert!(!before.is_empty());
    w.press(accept());
    w.settle();
    w.press(Input {
        select: -1,
        movement: [0.0, 1.0],
        ..Input::default()
    });
    w.run(2);
    assert_ne!(w.piece(id)[0].prop.heading, before[0].prop.heading);
    assert!(!w.piece(id)[0].collision);
    w.press(back());
    w.run(2);
    let after = w.piece(id);
    assert_eq!(after.len(), before.len());
    for (a, b) in after.iter().zip(&before) {
        assert_eq!(a.entity, b.entity);
        assert_eq!((a.prop.at, a.prop.heading), (b.prop.at, b.prop.heading));
        assert!(a.collision);
    }
    assert!(w.furniture.save_lines().is_empty());
}

#[test]
fn store_retrieve_free_and_reset_keep_the_purchase() {
    let (mut w, id) = bought_plant();
    let cash = w.cash();
    w.press(store());
    assert!(w.furniture.layout().get(HOME, id).unwrap().stored);
    w.run(2);
    assert!(w.piece(id).is_empty());
    assert!(matches!(w.view(), View::Item { stored: true, .. }));
    // Retrieve from the catalog: the stored copy, no price, no charge.
    w.preview(PLANT);
    let (again, _, _, price, error) = w.moving();
    assert_eq!((again, price, error), (id, None, None));
    w.press(accept());
    assert_eq!(w.cash(), cash);
    assert!(!w.furniture.layout().get(HOME, id).unwrap().stored);
    assert_eq!(w.furniture.notice(w.now), Some(Notice::Placed));
    // Reset the item: it returns to storage and stays owned.
    w.press(reset());
    assert_eq!(w.view(), View::Reset { all: false });
    w.press(accept());
    w.run(2);
    assert!(w.piece(id).is_empty());
    assert!(w.furniture.layout().owned(HOME, id));
    assert_eq!(w.furniture.layout().get(HOME, id), None);
    assert_eq!(w.cash(), cash);
}

#[test]
fn reset_the_whole_home_can_be_cancelled_or_confirmed() {
    let (mut w, id) = bought_plant();
    w.press(reset());
    w.press(Input {
        select: 1,
        ..Input::default()
    });
    assert_eq!(w.view(), View::Reset { all: true });
    w.press(back());
    assert!(w.furniture.layout().get(HOME, id).is_some());
    w.press(reset());
    w.press(Input {
        select: 1,
        ..Input::default()
    });
    w.press(accept());
    assert_eq!(w.furniture.layout().get(HOME, id), None);
    assert!(w.furniture.layout().owned(HOME, id));
}

#[test]
fn x_previews_a_second_copy_at_full_price() {
    let (mut w, first) = bought_plant();
    let cash = w.cash();
    w.press(Input {
        catalog: true,
        ..Input::default()
    });
    w.press(store());
    w.settle();
    let (second, _, _, price, error) = w.moving();
    assert_eq!(second, purchase_id(PLANT, 1));
    assert_ne!(second, first);
    assert_eq!(price, Some(PRICE_OF(PLANT)));
    assert_eq!(error, None, "picked a free spot");
    w.press(accept());
    assert_eq!(w.cash(), cash - PRICE_OF(PLANT));
}

#[test]
fn every_catalog_price_key_can_be_charged() {
    let config = cfg();
    let mut wallet = World::new(u32::MAX / 2).wallet;
    for item in plan::CATALOG {
        let name = pandamart_core::TABLE[item.key as usize].key;
        wallet
            .charge(&config, name)
            .unwrap_or_else(|e| panic!("{name}: {e:?}"));
    }
}

#[test]
fn short_of_money_keeps_the_preview_and_grants_nothing() {
    let mut w = World::new(1);
    w.open();
    w.preview(PLANT);
    let id = w.moving().0;
    w.press(accept());
    assert!(matches!(w.view(), View::Moving { .. }));
    assert!(matches!(w.furniture.notice(w.now), Some(Notice::Unpaid(_))));
    assert_eq!(w.cash(), 1);
    assert!(!w.furniture.layout().owned(HOME, id));
}

#[test]
fn something_in_the_way_blocks_the_charge() {
    let mut w = World::new(10_000);
    w.open();
    w.preview(PLANT);
    w.blocked = true;
    w.press(accept());
    let (id, .., error) = w.moving();
    assert_eq!(error, Some("Something is in the way."));
    assert_eq!(w.cash(), 10_000);
    assert!(!w.furniture.layout().owned(HOME, id));
}

#[test]
fn standing_on_the_spot_is_refused() {
    let mut w = World::new(10_000);
    w.open();
    w.preview(PLANT);
    let at = w.moving().1;
    w.player = [at[0], at[1], w.floor + 1.0];
    w.press(accept());
    assert_eq!(w.moving().4, Some("Move away from your feet."));
    assert_eq!(w.cash(), 10_000);
}

#[test]
fn an_entrance_stays_clear() {
    let mut w = World::new(10_000);
    w.open();
    w.preview(PLANT);
    let door = WAYS[pandamart_homes::way::way_of(HOME).unwrap()].inside();
    // Drag the preview onto the place a visitor is put at.
    w.player = [door[0] + 3.0, door[1], door[2]];
    for _ in 0..200 {
        let at = w.moving().1;
        let d = [door[0] - at[0], door[1] - at[1]];
        let n = d[0].hypot(d[1]).max(1e-3);
        if n < 0.3 {
            break;
        }
        let k = (n / 0.3).min(1.0).sqrt();
        w.press(Input {
            movement: [d[0] / n * k, d[1] / n * k],
            ..Input::default()
        });
    }
    assert_eq!(w.moving().4, Some("Keep the entrance clear."));
}

#[test]
fn a_model_that_fails_or_never_lands_cannot_be_bought_and_can_be_retried() {
    let mut w = World::new(10_000);
    w.open();
    w.fail_models = true;
    w.press(Input {
        catalog: true,
        ..Input::default()
    });
    w.press(accept());
    w.run(150);
    assert!(matches!(w.view(), View::Catalog { .. }));
    assert_eq!(w.cash(), 10_000);
    w.fail_models = false;
    w.press(accept());
    w.settle();
}

#[test]
fn a_full_entity_table_times_the_preview_out() {
    let mut w = World::new(10_000);
    w.table = Some((300, 400));
    w.open();
    w.press(Input {
        catalog: true,
        ..Input::default()
    });
    w.press(accept());
    w.run(125);
    assert_eq!(
        w.furniture.notice(w.now),
        Some(Notice::Line("Furniture took too long to load. Try again."))
    );
    assert!(!w.out.iter().any(|i| matches!(i, Intent::AskProp { .. })));
    assert_eq!(w.cash(), 10_000);
}

#[test]
fn the_editor_needs_the_owned_home_a_loaded_save_and_no_workout() {
    let request = Some(Request {
        home: HOME,
        product: None,
    });
    for case in 0..5 {
        let mut w = World::new(100);
        match case {
            0 => w.owned = false,
            1 => w.inside = None,
            2 => w.ready = false,
            3 => w.gym_busy = true,
            _ => w.room = None,
        }
        w.step_with(Input::default(), request, 100);
        assert!(!w.furniture.active(), "case {case}");
        assert!(w.out.contains(&Intent::Capture(false)));
    }
}

#[test]
fn a_new_save_a_long_stall_or_leaving_closes_the_editor() {
    for case in 0..3 {
        let mut w = World::new(10_000);
        w.open();
        w.preview(PLANT);
        match case {
            0 => w.generation += 1,
            1 => w.inside = None,
            _ => w.now += 2000,
        }
        w.press(accept());
        assert!(!w.furniture.active(), "case {case}");
        assert!(w.out.contains(&Intent::Capture(false)));
        // v7 zeroes LIGHT_UNTIL with the close: the highlight goes out at once.
        assert!(w.out.contains(&Intent::LightOff), "case {case}");
        assert_eq!(w.cash(), 10_000);
    }
    // The B exit from the item view closes the same way.
    let mut w = World::new(10_000);
    w.open();
    assert!(w.furniture.active());
    w.press(back());
    assert!(!w.furniture.active(), "{:?}", w.out);
    assert!(w.out.contains(&Intent::Capture(false)));
    assert!(w.out.contains(&Intent::LightOff), "{:?}", w.out);
}

#[test]
fn a_stale_pandakea_selection_is_refused_and_a_current_one_previews() {
    let mut w = World::new(10_000);
    w.step();
    let (home, generation, revision, _) = w.furniture.stamp();
    assert_eq!(home, Some(HOME));
    let product = |revision| {
        Some(Request {
            home: HOME,
            product: Some(ProductRequest {
                kind: PLANT,
                extra: false,
                generation,
                revision,
            }),
        })
    };
    w.step_with(Input::default(), product(revision + 1), 100);
    assert!(!w.furniture.active());
    // The launch press must not buy.
    w.step_with(accept(), product(revision), 100);
    assert_eq!(w.moving().0, purchase_id(PLANT, 0));
    w.settle();
    assert_eq!(w.cash(), 10_000);
    let (free, rows) = w.furniture.listing(&cfg());
    assert_eq!(rows.len(), plan::CATALOG.len());
    assert!(free > 0);
    assert_eq!(rows[PLANT as usize].price, PRICE_OF(PLANT));
}

#[test]
fn save_lines_bring_back_pieces_and_their_places() {
    let (mut w, id) = bought_plant();
    let lines = w.furniture.save_lines();
    let placed = w.piece(id)[0].prop;
    let mut fresh = World::new(0);
    fresh.furniture.restore(&lines, &mut fresh.out);
    fresh.run(150);
    assert_eq!(fresh.furniture.save_lines(), lines);
    assert_eq!(fresh.piece(id)[0].prop.at, placed.at);
    assert!(fresh.piece(id)[0].collision);
    // An empty save takes it away again.
    w.furniture.restore(&[], &mut w.out);
    w.run(2);
    assert!(w.piece(id).is_empty());
}

#[test]
fn belville_originals_hide_on_store_and_show_on_restore_exit_and_new_save() {
    let mut w = World::new(0);
    w.home = BELVILLE;
    w.inside = Some(BELVILLE);
    w.room = None;
    let rug = &ORIGINALS[0];
    w.player = [rug.at[0], rug.at[1], rug.at[2] + 1.0];
    w.room = Some(room_of(BELVILLE));
    w.open();
    w.press(store());
    w.run(1);
    let hides = |w: &World| {
        w.log
            .iter()
            .filter_map(|i| match i {
                Intent::HideModel { .. } => Some(true),
                Intent::UnhideModel { .. } => Some(false),
                _ => None,
            })
            .collect::<Vec<_>>()
    };
    assert_eq!(hides(&w), [true]);
    w.generation += 1;
    w.run(1);
    assert_eq!(hides(&w), [true, false, true]);
    w.inside = None;
    w.run(2);
    assert_eq!(hides(&w), [true, false, true, false]);
    assert_eq!(w.cash(), 0);
}

#[test]
fn a_refused_request_leaves_an_open_session_standing_and_the_pad_is_retaken() {
    // v7 (shopfurniture.rs): on a stale or refused request it releases the pad and returns;
    // the Session stays, and the next tick's `input::set_active(true)` takes the pad again.
    let mut w = World::new(10_000);
    w.open();
    w.preview(PLANT);
    let id = w.moving().0;
    let (_, generation, revision, _) = w.furniture.stamp();
    let stale = Some(Request {
        home: HOME,
        product: Some(ProductRequest {
            kind: PLANT,
            extra: false,
            generation,
            revision: revision + 1,
        }),
    });
    w.step_with(Input::default(), stale, 100);
    assert!(w.furniture.active(), "the session stands");
    assert!(w.out.contains(&Intent::Capture(false)));
    assert!(!w.out.contains(&Intent::Capture(true)));
    // The next tick takes the pad again and the preview is still his to confirm.
    w.step();
    assert!(w.out.contains(&Intent::Capture(true)), "{:?}", w.out);
    assert!(!w.out.contains(&Intent::Capture(false)), "{:?}", w.out);
    assert_eq!(w.moving().0, id);
    w.settle();
    w.press(accept());
    assert!(w.furniture.layout().owned(HOME, id));
    // A request refused while closed opens nothing and retakes nothing.
    w.press(back());
    w.step_with(Input::default(), stale, 100);
    assert!(!w.furniture.active());
    assert!(w.out.contains(&Intent::Capture(false)));
    w.step();
    assert!(!w.out.contains(&Intent::Capture(true)), "{:?}", w.out);
}

#[test]
fn the_highlight_goes_out_on_the_tick_a_preview_fails() {
    // v7 returns before `highlight` and zeroes LIGHT_UNTIL when a preview fails or times out.
    let mut w = World::new(10_000);
    w.table = Some((300, 400));
    w.open();
    w.press(Input {
        catalog: true,
        ..Input::default()
    });
    w.press(accept());
    let mut previous = w.out.clone();
    let mut dark = None;
    for _ in 0..200 {
        w.step();
        let current = w.out.clone();
        if w.furniture.notice(w.now).is_some() {
            dark = Some(current);
            break;
        }
        previous = current;
    }
    assert!(previous.iter().any(|i| matches!(i, Intent::Light { .. })));
    assert!(!previous.contains(&Intent::LightOff));
    assert_eq!(
        dark.expect("the preview times out"),
        [Intent::LightOff],
        "no light on the tick of the failure"
    );
    assert!(w.furniture.active(), "the session stands");
    w.run(1);
    assert!(!w.out.contains(&Intent::LightOff));
}
