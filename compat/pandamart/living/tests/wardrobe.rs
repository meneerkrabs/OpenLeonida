use pandamart_homes::fixture::Fixtures;
use pandamart_homes::way::VICE_SEVEN_CONDO;
use pandamart_living::garments::GARMENTS;
use pandamart_living::wardrobe::*;
use pandamart_living::{Intent, Point};

const JASON: u32 = 0x072b_3ff4;
const LUCIA: u32 = 0xd058_819f;
const JASON_PED: u64 = 0xfbf1_dae4_1545_b75d;
const TOP: u32 = 0x6042_df35;
const CLOSET_GUID: [u32; 4] = [0x8000_0000, 0, 0, 1];
const TOP_GUID: [u32; 4] = [0x8000_0000, 0, 1, 3];

fn item(id: u32, n: u32, worn: bool) -> Item {
    Item {
        id,
        guid: [0x8000_0000, 0, 1, n],
        parent: CLOSET_GUID,
        count: 1,
        slot: n,
        category: WEARABLE,
        worn: Some(worn),
    }
}

fn other_kind() -> u32 {
    GARMENTS
        .iter()
        .find(|g| g.0 == JASON_BODY && g.1 != "top")
        .unwrap()
        .2[0]
}

struct Room {
    fixtures: Fixtures,
    items: Vec<Item>,
    at: Point,
    now: u64,
    wardrobe: Wardrobe,
    owned: bool,
    character: u32,
    component: bool,
    /// The outfit helpers are available (v7's raw title functions).
    helpers: bool,
    targeted: bool,
}

impl Room {
    fn new() -> Self {
        let mut fixtures = Fixtures::default();
        fixtures.set(VICE_SEVEN_CONDO, "wardrobe", true);
        let (back, heading) = fixtures.wardrobe_at(VICE_SEVEN_CONDO).unwrap();
        let (s, c) = heading.to_radians().sin_cos();
        Self {
            fixtures,
            items: vec![
                item(JASON_BODY, 1, true),
                item(other_kind(), 2, false),
                item(TOP, 3, false),
                // A story uniform is never offered.
                item(0x08bd_7232, 4, false),
            ],
            at: [back[0] + s, back[1] - c, back[2] + 1.0],
            now: 1000,
            wardrobe: Wardrobe::default(),
            owned: true,
            character: JASON,
            component: false,
            helpers: true,
            targeted: false,
        }
    }

    fn tick(&mut self, pressed: bool, chooser: [bool; 4]) -> (Prompt, Vec<Intent>) {
        self.now += 120;
        let closets = [Closet {
            guid: CLOSET_GUID,
            items: &self.items,
        }];
        let sight = Sight {
            ped: [7, 9],
            pos: self.at,
            home: Some(VICE_SEVEN_CONDO),
            owned: self.owned,
            fixtures: &self.fixtures,
            on_foot: true,
            prop_there: true,
            targeted: self.targeted,
            notice_up: false,
            pressed,
            chooser,
            inventory: 0xc000_0001,
            character: self.character,
            model: JASON_PED,
            generation: 1,
            closets: &closets,
            equip_ready: true,
            helpers_ready: self.helpers,
            component: self.component,
        };
        let mut out = Vec::new();
        let prompt = self.wardrobe.tick(self.now, &sight, &mut out);
        (prompt, out)
    }

    fn idle(&mut self) -> (Prompt, Vec<Intent>) {
        self.tick(false, [false; 4])
    }
    fn open(&mut self) -> Prompt {
        self.tick(true, [false; 4]).0
    }
    fn wear(&mut self) -> Vec<Intent> {
        self.tick(false, [false, false, true, false]).1
    }
    fn line(&mut self) -> Line {
        match self.idle().0 {
            Prompt::Hold(Some(l)) => l,
            other => panic!("{other:?}"),
        }
    }
}

fn dress(refresh: bool) -> Intent {
    Intent::Dress {
        ped: [7, 9],
        body: JASON_BODY,
        item: TOP,
        refresh,
    }
}

#[test]
fn owned_clothing_is_worn_then_shown_then_layered() {
    let mut r = Room::new();
    assert_eq!(r.line(), Line::Use);
    let choice = Line::Choice {
        index: 1,
        count: 2,
        item: TOP,
        kind: "top",
        number: 2,
        worn: false,
    };
    assert_eq!(r.open(), Prompt::Hold(Some(choice)));
    let equip = Intent::Equip {
        inventory: 0xc000_0001,
        guid: TOP_GUID,
    };
    assert_eq!(r.wear(), [equip]);
    assert_eq!(r.line(), Line::Changing);
    r.items[2].worn = Some(true);
    assert_eq!(r.idle().1, [dress(false)]);
    r.wardrobe.queued(true, r.now);
    r.component = true;
    // Visible, but not before 850 ms.
    assert!(r.idle().1.is_empty());
    r.now += SETTLE_MS;
    assert_eq!(r.idle().1, [dress(true)]);
    r.wardrobe.queued(true, r.now);
    r.now += SETTLE_MS;
    let (p, out) = r.idle();
    assert_eq!(p, Prompt::Hold(Some(Line::Equipped)));
    assert_eq!(out, [Intent::Chooser(false)]);
    assert_eq!(r.line(), Line::Equipped);
    r.now += NOTICE_MS;
    assert_eq!(r.line(), Line::Use);
}

#[test]
fn worn_is_not_visible() {
    let mut r = Room::new();
    r.open();
    r.wear();
    r.items[2].worn = Some(true);
    r.idle();
    r.wardrobe.queued(true, r.now);
    // The inventory says worn, the ped does not show it.
    r.now += SETTLE_MS;
    assert_eq!(r.line(), Line::Changing);
    r.now += CONFIRM_MS;
    assert_eq!(r.line(), Line::Unconfirmed);
    // Already worn: the visual is retried without a second inventory write.
    r.now += NOTICE_MS;
    // The chooser starts on the first item not worn; go back to the top.
    r.open();
    r.tick(false, [true, false, false, false]);
    assert!(r.wear().is_empty());
    assert_eq!(r.idle().1, [dress(false)]);
    r.wardrobe.queued(false, r.now);
    assert_eq!(r.line(), Line::Unconfirmed);
}

#[test]
fn an_unconfirmed_equip_or_unanswered_dress_times_out() {
    let mut r = Room::new();
    r.open();
    r.wear();
    r.now += CONFIRM_MS;
    assert_eq!(r.line(), Line::Unconfirmed);
    r.now += NOTICE_MS;
    r.open();
    r.wear();
    r.items[2].worn = Some(true);
    assert_eq!(r.idle().1, [dress(false)]);
    r.now += CONFIRM_MS;
    assert_eq!(r.line(), Line::Unconfirmed);
    assert!(!r.wardrobe.is_open());
}

#[test]
fn a_character_switch_closes_and_offers_only_her_own() {
    let mut r = Room::new();
    r.open();
    r.character = LUCIA;
    let (p, out) = r.idle();
    assert_eq!(p, Prompt::Hold(None));
    assert_eq!(out, [Intent::Chooser(false)]);
    // His closet has no marker of hers.
    assert_eq!(r.open(), Prompt::Hold(Some(Line::WardrobeUnavailable)));
    r.now += NOTICE_MS;
    r.items = vec![item(LUCIA_BODY, 1, true), item(TOP, 2, false)];
    assert_eq!(r.open(), Prompt::Hold(Some(Line::NoClothing)));
    r.now += NOTICE_MS;
    r.items.push(item(0x45e3_81a0, 3, false));
    assert!(matches!(
        r.open(),
        Prompt::Hold(Some(Line::Choice {
            item: 0x45e3_81a0,
            count: 1,
            ..
        }))
    ));
    // Both bodies in one closet is ambiguous.
    r.wardrobe = Wardrobe::default();
    r.items.push(item(JASON_BODY, 4, true));
    assert_eq!(r.open(), Prompt::Hold(Some(Line::WardrobeUnavailable)));
}

#[test]
fn browse_back_idle_and_refusals() {
    let mut r = Room::new();
    r.open();
    let right = [false, true, false, false];
    let (p, _) = r.tick(false, right);
    assert!(matches!(
        p,
        Prompt::Hold(Some(Line::Choice { index: 2, .. }))
    ));
    let (p, _) = r.tick(false, right);
    assert!(matches!(
        p,
        Prompt::Hold(Some(Line::Choice { index: 1, .. }))
    ));
    let (_, out) = r.tick(false, [false, false, false, true]);
    assert_eq!(out, [Intent::Chooser(false)]);
    r.open();
    r.now += IDLE_MS;
    assert_eq!(r.idle().1, [Intent::Chooser(false)]);
    // The item left the closet before A.
    r.open();
    r.items.remove(2);
    assert_eq!(r.wear(), [Intent::Chooser(false)]);
    assert_eq!(r.line(), Line::ClothingUnavailable);
    r.now += NOTICE_MS;
    r.targeted = true;
    assert_eq!(r.idle().0, Prompt::Yield);
    r.targeted = false;
    r.owned = false;
    assert_eq!(r.idle().0, Prompt::Yield);
    r.owned = true;
    r.fixtures.set(VICE_SEVEN_CONDO, "wardrobe", false);
    assert_eq!(r.idle().0, Prompt::Yield);
}

#[test]
fn garments_and_the_front_of_the_wardrobe() {
    let mut seen = std::collections::HashSet::new();
    for &(body, kind, ids) in GARMENTS {
        assert!(ids.windows(2).all(|w| w[0] < w[1]));
        for &id in ids {
            assert!(seen.insert(id));
            assert_eq!(clothing_kind(body, id), Some(kind));
        }
    }
    for id in [0, JASON_BODY, LUCIA_BODY, 0x08bd_7232, 0xfffe_ffff] {
        assert_eq!(clothing_kind(JASON_BODY, id), None);
    }
    let outfit = [0, 0xeb51_a0a5, TOP];
    assert_eq!(other_tops(JASON_BODY, TOP, &outfit), [0xeb51_a0a5]);
    assert!(other_tops(LUCIA_BODY, TOP, &outfit).is_empty());
    assert!(protagonist(JASON_PED, JASON_BODY));
    assert!(!protagonist(JASON_PED, LUCIA_BODY));
    let r = Room::new();
    let (back, heading) = r.fixtures.wardrobe_at(VICE_SEVEN_CONDO).unwrap();
    let (s, c) = heading.to_radians().sin_cos();
    let behind = [back[0] - s, back[1] + c, back[2] + 1.0];
    assert!(front(VICE_SEVEN_CONDO, back, heading, r.at).is_some());
    assert!(front(VICE_SEVEN_CONDO, back, heading, behind).is_none());
}

#[test]
fn the_outfit_helpers_are_read_when_he_chooses_not_to_open() {
    // v7 opens the chooser on the equip native alone (shopwardrobe.rs `EQUIP != 0`) and reads
    // `visual::prepare` on A: without the helpers the chooser opens and the choice refuses.
    let mut r = Room::new();
    r.helpers = false;
    let choice = Line::Choice {
        index: 1,
        count: 2,
        item: TOP,
        kind: "top",
        number: 2,
        worn: false,
    };
    assert_eq!(r.open(), Prompt::Hold(Some(choice)));
    let (p, out) = r.tick(false, [false, false, true, false]);
    assert_eq!(p, Prompt::Hold(Some(Line::WardrobeUnavailable)));
    assert_eq!(out, [Intent::Chooser(false)], "the chooser closes");
    // With the helpers back the chooser opens again, once the line is gone.
    r.helpers = true;
    r.now += NOTICE_MS;
    assert_eq!(r.open(), Prompt::Hold(Some(choice)));
}
