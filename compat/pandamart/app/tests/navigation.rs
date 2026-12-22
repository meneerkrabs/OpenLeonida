// Adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use pandamart_app::{pad::*, *};
use pandamart_core::{Catalog, Config};
use pandamart_wallet::{Prices, Wallet};
#[derive(Default)]
struct Spy {
    asks: Vec<Request>,
    marks: Vec<[f32; 3]>,
    releases: Vec<Owner>,
}
impl WaypointAdapter for Spy {
    fn set(&mut self, xyz: [f32; 3]) -> bool {
        self.marks.push(xyz);
        true
    }
    fn active_xy(&self) -> Option<[f32; 2]> {
        self.marks.last().map(|p| [p[0], p[1]])
    }
}
impl Adapter for Spy {
    fn request(&mut self, r: Request) {
        self.asks.push(r);
    }
    fn release(&mut self, o: Owner) {
        self.releases.push(o);
    }
}
const OWNER: Owner = Owner {
    profile: 1,
    generation: 2,
    grid: 3,
    token: 4,
};
#[derive(Default)]
struct Rig {
    a: App,
    spy: Spy,
    ms: u64,
}
impl Rig {
    fn frame(&mut self, s: &Shop, dt: u64, held: u16, event: Event) -> Outcome {
        self.ms += dt;
        self.a.tick(
            s,
            Frame {
                ms: self.ms,
                held,
                event,
                owner: OWNER,
            },
            &mut self.spy,
        )
    }
    fn start(&mut self, s: &Shop) {
        self.frame(s, 1, OK, Event::Launch);
        self.frame(s, 1, 0, Event::Focused);
    }
    fn press(&mut self, s: &Shop, held: u16) -> Outcome {
        self.frame(s, 1, 0, Event::Focused);
        self.frame(s, 250, held, Event::Focused)
    }
    fn go(&mut self, s: &Shop, keys: &[u16]) {
        for &k in keys {
            self.press(s, k);
        }
    }
}
#[test]
fn launch_chatter_and_repeat_only_scroll_lists() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let w = Wallet::new(1);
    let s = Shop::new(&cfg, &w, Live::default());
    let mut r = Rig::default();
    r.frame(&s, 1, OK, Event::Highlight);
    assert_eq!(r.a.page(), Page::Closed);
    r.frame(&s, 1, OK, Event::Launch);
    r.frame(&s, 900, OK, Event::Focused);
    assert_eq!(r.a.page(), Page::Home);
    r.press(&s, LEFT);
    r.frame(&s, 900, LEFT, Event::Focused);
    assert_eq!(r.a.tab(), 7);
    r.go(&s, &[NEXT, OK]);
    assert_eq!(r.a.page(), Page::List(Group::Cars));
    assert_eq!(r.a.counter(&s), Some((1, 81)));
    r.frame(&s, 1, 0, Event::Focused);
    r.frame(&s, 200, OK, Event::Focused);
    assert_eq!(r.a.page(), Page::List(Group::Cars));
    r.press(&s, DOWN);
    r.frame(&s, 479, DOWN, Event::Focused);
    assert_eq!(r.a.cursor(), 2);
    r.frame(&s, 1, DOWN, Event::Focused);
    assert_eq!(r.a.cursor(), 3);
    r.frame(&s, 154, DOWN, Event::Focused);
    assert_eq!(r.a.cursor(), 3);
    r.frame(&s, 1, DOWN, Event::Focused);
    r.frame(&s, 900, DOWN, Event::Focused);
    r.frame(&s, 85, DOWN, Event::Focused);
    assert_eq!(r.a.cursor(), 6);
    r.go(&s, &[NEXT, RIGHT]);
    assert_eq!(r.a.cursor(), 22);
    r.go(&s, &[PREV, LEFT, LEFT, OK]);
    assert_eq!(r.a.cursor(), 0);
    assert!(r.a.by_price());
    assert_eq!(r.a.counter(&s), None);
    r.press(&s, UP);
    assert_eq!(r.a.cursor(), 81);
    r.go(&s, &[OK, BACK]);
    assert_eq!(r.a.cursor(), 81);
    r.go(&s, &[BACK, BACK]);
    assert_eq!(r.a.page(), Page::Closed);
    assert_eq!(r.spy.releases, [OWNER]);
    assert!(r.spy.asks.is_empty());
}
#[test]
fn home_to_customize_then_back_restores_focus_and_gps_never_buys() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let mut w = Wallet::new(1);
    w.buy(&cfg, "bayside_apartment", Prices::Free, 1).unwrap();
    let s = Shop::new(&cfg, &w, Live::default());
    let mut r = Rig::default();
    r.start(&s);
    r.go(&s, &[RIGHT, DOWN, OK, OK, DOWN, OK]);
    assert_eq!(r.a.page(), Page::Item(0x5041_14ff));
    assert_eq!(r.a.cursor(), 0);
    r.press(&s, OK);
    assert_eq!(r.spy.asks.len(), 1);
    assert_eq!(r.spy.asks[0].page, 0x5041_14ff);
    r.press(&s, BACK);
    assert_eq!(r.a.page(), Page::Item(0x242f_09fb));
    assert_eq!(r.a.cursor(), 1);
    r.press(&s, DOWN);
    assert_eq!(r.press(&s, OK), Outcome::Waypoint(true));
    assert_eq!(r.spy.marks, [[-466.60, 1231.90, 4.30_f32 - 0.5]]);
    assert_eq!(r.spy.asks.len(), 1);
    r.go(&s, &[BACK, BACK]);
    assert_eq!(r.a.tab(), 1);
    assert_eq!(r.a.cursor(), 1);
}
#[test]
fn no_input_after_call_rebuild_or_changed_owner() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let w = Wallet::new(1);
    let s = Shop::new(&cfg, &w, Live::default());
    for (event, owner, releases) in [
        (Event::Call, OWNER, 1),
        (Event::LostFocus, OWNER, 0),
        (Event::Rebuilt, OWNER, 0),
        (Event::Focused, Owner { token: 5, ..OWNER }, 0),
        (
            Event::Focused,
            Owner {
                generation: 3,
                ..OWNER
            },
            0,
        ),
    ] {
        let mut r = Rig::default();
        r.start(&s);
        r.go(&s, &[OK, OK]);
        r.frame(&s, 1, 0, Event::Focused);
        let f = Frame {
            event,
            ms: r.ms + 300,
            held: OK,
            owner,
        };
        assert_eq!(r.a.tick(&s, f, &mut r.spy), Outcome::Stale);
        assert_eq!(r.a.page(), Page::Closed);
        assert!(r.spy.asks.is_empty());
        assert_eq!(r.spy.releases.len(), releases);
        assert_eq!(
            r.a.tick(
                &s,
                Frame {
                    event: Event::Launch,
                    ..f
                },
                &mut r.spy
            ),
            Outcome::Stale
        );
    }
}
#[test]
fn acquisition_rechecks_quote_and_never_uses_held_confirm() {
    let cat = Catalog::bundled();
    let mut cfg = Config::new(&cat);
    let w = Wallet::new(1);
    let mut r = Rig::default();
    let s = Shop::new(&cfg, &w, Live::default());
    r.start(&s);
    r.go(&s, &[RIGHT, RIGHT, OK]);
    for _ in 0..15 {
        if r.a.selected() == Some(Focus::Listing(0x504d_434f)) {
            break;
        }
        r.press(&s, DOWN);
    }
    r.go(&s, &[OK, OK]);
    assert!(matches!(
        r.a.selected(),
        Some(Focus::Button(Row {
            label: "Confirm purchase",
            ..
        }))
    ));
    r.frame(&s, 1200, OK, Event::Focused);
    assert!(r.spy.asks.is_empty());
    r.frame(&s, 1, 0, Event::Focused);
    cfg.parse("pandamart_price=27", &mut |_| {});
    let s = Shop::new(&cfg, &w, Live::default());
    assert_eq!(r.frame(&s, 300, OK, Event::Focused), Outcome::Stale);
    assert!(r.spy.asks.is_empty());
    r.go(&s, &[OK, UP, OK]);
    assert!(r.spy.asks.is_empty());
    assert_eq!(r.press(&s, OK), Outcome::Requested);
    assert_eq!(r.spy.asks[0].row.price, Some(27));
}
#[test]
fn text_list_and_pandakea_are_separate_handoffs() {
    let c = Catalog::bundled();
    let cfg = Config::new(&c);
    let w = Wallet::new(1);
    let s = Shop::new(&cfg, &w, Live::default());
    let mut r = Rig::default();
    assert_eq!(r.frame(&s, 1, 0, Event::Pandakea), Outcome::Pandakea);
    assert_eq!(r.a.page(), Page::Closed);
    r.start(&s);
    r.go(&s, &[UP, UP, OK]);
    assert!(r.a.free());
    r.press(&s, DOWN);
    assert_eq!(r.press(&s, OK), Outcome::FullList);
    assert!(r.spy.releases.is_empty());
    assert!(r.spy.asks.is_empty());
}
#[test]
fn stock_request_needs_the_same_top_view_within_100_ms() {
    let mut p = VehicleClose::default();
    let stack = [(1, Screen::Home), (2, Screen::MyVehicles)];
    for (dt, kind, ok) in [
        (99, 2, true),
        (100, 2, true),
        (101, 2, false),
        (50, 3, false),
    ] {
        assert!(!p.observe(200, &stack, Some(0)));
        assert_eq!(
            p.observe(200 + dt, &[(kind, Screen::MyVehicles)], Some(0)),
            ok
        );
        assert!(!p.observe(301, &stack[1..], Some(0)));
    }
    assert!(!p.observe(400, &stack, Some(0)));
    assert!(!p.observe(401, &[], None));
    assert!(!p.observe(402, &stack[1..], Some(0)));
}
#[test]
fn owned_lot_opens_search_sort_and_marks_without_a_purchase() {
    let c = Catalog::bundled();
    let cfg = Config::new(&c);
    let mut w = Wallet::new(1);
    w.buy(&cfg, "parking_lot", Prices::Free, 1).unwrap();
    let cars = [
        Parked {
            bay: 0,
            model: 42,
            name: "Zorrusso",
            plate: "1112",
        },
        Parked {
            bay: 17,
            model: 21,
            name: "Banshee",
            plate: "AB-1",
        },
    ];
    let s = Shop::new(
        &cfg,
        &w,
        Live {
            cars: &cars,
            ..Live::default()
        },
    );
    let mut r = Rig::default();
    r.start(&s);
    r.go(&s, &[RIGHT, OK]);
    for _ in 0..23 {
        if r.a.selected() == Some(Focus::Listing(0x504c_00ff)) {
            break;
        }
        r.press(&s, DOWN);
    }
    r.go(&s, &[OK, OK]);
    assert_eq!(r.a.page(), Page::Lot);
    assert_eq!(r.a.cursor(), 2);
    r.go(&s, &[UP, OK, DOWN]);
    assert_eq!(r.press(&s, OK), Outcome::ToggleBay(cars[1].id()));
    r.go(&s, &[UP, UP, OK]);
    assert_eq!(r.a.query(), "1");
    r.press(&s, BACK);
    assert_eq!(r.a.query(), "");
    r.press(&s, BACK);
    assert_eq!(r.a.page(), Page::Item(0x504c_00ff));
    assert!(r.spy.asks.is_empty());
    r.press(&s, OK);
    r.frame(&s, 1, 0, Event::Focused);
    let blocked = Shop::new(
        &cfg,
        &w,
        Live {
            cars: &cars,
            disabled: &[0x504c_00ff],
            ..Live::default()
        },
    );
    assert_eq!(r.frame(&blocked, 300, OK, Event::Focused), Outcome::Stale);
    assert_eq!(r.a.page(), Page::Item(0x504c_00ff));
    // Aliased bays must never reach an adapter.
    let duplicate = [cars[0], cars[0]];
    let bad = Shop::new(
        &cfg,
        &w,
        Live {
            cars: &duplicate,
            ..Live::default()
        },
    );
    r.frame(&bad, 1, 0, Event::Focused);
    assert_eq!(r.a.label(&bad), Some("View parked vehicles"));
    assert_eq!(r.press(&bad, OK), Outcome::Stale);
}
#[test]
fn empty_tab_explains_the_gate_and_sort_has_no_fake_listing_number() {
    let c = Catalog::bundled();
    let cfg = Config::new(&c);
    let w = Wallet::new(1);
    let s = Shop::new(&cfg, &w, Live::default());
    let mut r = Rig::default();
    r.start(&s);
    r.go(&s, &[NEXT, NEXT, NEXT, OK]);
    assert_eq!(r.a.selected(), None);
    assert!(
        r.a.hint(&s)
            .unwrap()
            .starts_with("These are offered to business owners")
    );
    r.go(&s, &[PREV, PREV, PREV, UP]);
    assert_eq!(r.a.label(&s), Some("The full list"));
    r.press(&s, UP);
    assert_eq!(r.a.label(&s), Some("Price"));
    assert_eq!(r.a.value(), Some("Game's price"));
    r.go(&s, &[OK, DOWN, DOWN, OK, UP]);
    assert_eq!(r.a.label(&s), Some("Sort"));
    assert_eq!(r.a.value(), Some("A to Z"));
    assert_eq!(r.a.counter(&s), None);
    r.go(&s, &[OK, DOWN]);
    assert_eq!(
        r.a.label(&s),
        Some(s.list(Group::Cars, true).next().unwrap().name)
    );
    assert_eq!(r.a.counter(&s), Some((1, 81)));
    r.press(&s, OK);
    assert_eq!(r.a.label(&s), Some("Get it free"));
    assert_eq!(r.press(&s, OK), Outcome::Requested);
    assert!(r.spy.asks[0].free);
    assert_eq!(r.spy.asks[0].row.price, Some(0));
}
#[test]
fn a_disabled_purchase_cannot_turn_the_same_press_into_a_waypoint() {
    let c = Catalog::bundled();
    let cfg = Config::new(&c);
    let w = Wallet::new(1);
    let mut r = Rig::default();
    let s = Shop::new(&cfg, &w, Live::default());
    r.start(&s);
    r.go(&s, &[RIGHT, DOWN, OK, OK]);
    assert_eq!(r.a.page(), Page::Item(0x242f_09fb));
    r.frame(&s, 1, 0, Event::Focused);
    let paused = Shop::new(
        &cfg,
        &w,
        Live {
            disabled: &[0x242f_09fb],
            ..Live::default()
        },
    );
    assert_eq!(r.frame(&paused, 301, OK, Event::Focused), Outcome::Stale);
    assert_eq!(r.a.label(&paused), Some("Set waypoint"));
    assert!(r.spy.asks.is_empty() && r.spy.marks.is_empty());
    assert_eq!(r.press(&paused, OK), Outcome::Waypoint(true));
    assert_eq!(r.spy.marks.len(), 1);
}
