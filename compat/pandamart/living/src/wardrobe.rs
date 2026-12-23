//! Clothing already owned by the active protagonist, through a paid home wardrobe
//! (shopwardrobe.rs, the rules of shoplook.rs). No save data: the fixture belongs to the
//! homes core's save, the clothing and its worn state to the game.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::{Entity, Guid, Intent, Point, garments::GARMENTS};
use pandamart_homes::fixture::Fixtures;
use pandamart_homes::way::BELVILLE;

pub const WEARABLE: u32 = 0xc228_6f01;
pub const CLOSET: u32 = 0x350b_cc77;
pub const JASON_BODY: u32 = 0x28b9_713f;
pub const LUCIA_BODY: u32 = 0xf318_83a7;
pub const MODEL: &str = "prop_am_wardrobe_01a";
/// The chooser closes after this without a choice.
pub const IDLE_MS: u64 = 30_000;
/// The equip and the visible change are each waited for this long.
pub const CONFIRM_MS: u64 = 2500;
pub const SETTLE_MS: u64 = 850;
pub const NOTICE_MS: u64 = 2500;

/// The body marker of the protagonist (VI_GET_PLAYER_CHARACTER_HASH).
pub fn body_for(character: u32) -> Option<u32> {
    match character {
        0x072b_3ff4 => Some(JASON_BODY),
        0xd058_819f => Some(LUCIA_BODY),
        _ => None,
    }
}

/// The ped is that protagonist's story archetype.
pub fn protagonist(model: u64, body: u32) -> bool {
    matches!(
        (model, body),
        (0xfbf1_dae4_1545_b75d | 0xb743_1d4f_0c0a_634f, JASON_BODY)
            | (0x6b13_b6b4_3f95_9856 | 0xa6b9_10d6_4a40_0959, LUCIA_BODY)
    )
}

/// The kind of an ordinary garment of that protagonist. Placeholders, story uniforms and
/// incompatible cuts are not listed.
pub fn clothing_kind(body: u32, id: u32) -> Option<&'static str> {
    GARMENTS
        .iter()
        .find(|(allowed, _, ids)| *allowed == body && ids.binary_search(&id).is_ok())
        .map(|(_, kind, _)| *kind)
}

/// The tops to take out of the outfit copy so that `item` shows. Unknown kits stay.
pub fn other_tops(body: u32, item: u32, ids: &[u32]) -> Vec<u32> {
    if clothing_kind(body, item) != Some("top") {
        return Vec::new();
    }
    ids.iter()
        .copied()
        .filter(|&id| id != item && clothing_kind(body, id) == Some("top"))
        .collect()
}

/// One inventory child of a closet.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Item {
    pub id: u32,
    pub guid: Guid,
    pub parent: Guid,
    pub count: u32,
    pub slot: u32,
    /// ITEMDATABASE_FILLOUT_ITEM_INFO's category.
    pub category: u32,
    /// The worn byte of this exact GUID, `None` when the item does not read back.
    pub worn: Option<bool>,
}

/// A closet ([`CLOSET`]) under one of the actor rows (item 0x4f31c2d3) of the inventory's
/// top item.
#[derive(Clone, Copy, Debug)]
pub struct Closet<'a> {
    pub guid: Guid,
    pub items: &'a [Item],
}

fn allowed(item: &Item, closet: Guid) -> bool {
    item.parent == closet
        && item.count > 0
        && item.guid[0] == 0x8000_0000
        && !matches!(item.id, 0 | JASON_BODY | LUCIA_BODY)
        && item.category == WEARABLE
}

/// The one closet holding exactly this body's marker; both protagonists' can be present.
pub fn closet_of<'a>(closets: &[Closet<'a>], body: u32) -> Option<Closet<'a>> {
    let mut found = None;
    for c in closets {
        let mut marks = c
            .items
            .iter()
            .filter(|i| i.parent == c.guid && matches!(i.id, JASON_BODY | LUCIA_BODY));
        if marks.next().map(|i| i.id) == Some(body) && marks.next().is_none() {
            if found.is_some() {
                return None;
            }
            found = Some(*c);
        }
    }
    found
}

/// The prompt's place in front of a wardrobe he stands before (the model origin is its
/// back edge).
pub fn front(home: u32, back: Point, heading: f32, pos: Point) -> Option<Point> {
    let (s, c) = heading.to_radians().sin_cos();
    let front = [back[0] + 0.60 * s, back[1] - 0.60 * c, back[2]];
    let along = (pos[0] - back[0]) * s - (pos[1] - back[1]) * c;
    (along > 0.30
        // The original Belville closet backs onto a kitchen partition.
        && (home != BELVILLE
            || pos[1] > 2988.35
            || (back[0] + 1438.02).hypot(back[1] - 2989.72) > 0.10)
        && (back[2] - 0.24..=back[2] + 2.16).contains(&pos[2])
        && (pos[0] - front[0]).hypot(pos[1] - front[1]) < 1.35)
        .then_some(front)
}

/// The host's readings for one tick.
#[derive(Clone, Copy)]
pub struct Sight<'a> {
    pub ped: Entity,
    pub pos: Point,
    /// The home he came into through its door.
    pub home: Option<u32>,
    /// He owns that home (from a ready save).
    pub owned: bool,
    pub fixtures: &'a Fixtures,
    pub on_foot: bool,
    /// The wardrobe model stands within 0.35 m of its listed place.
    pub prop_there: bool,
    /// One of the game's actions is offered on a targeted entity (not a remote one).
    pub targeted: bool,
    /// Another home result line shows.
    pub notice_up: bool,
    pub pressed: bool,
    /// The chooser's buttons this tick: Left, Right, A, B.
    pub chooser: [bool; 4],
    pub inventory: u32,
    pub character: u32,
    /// The ped's model; 0 when it cannot be read.
    pub model: u64,
    /// The save generation.
    pub generation: u64,
    pub closets: &'a [Closet<'a>],
    /// The equip native is resolved: v7's gate to open the chooser.
    pub equip_ready: bool,
    /// v7's `visual::prepare` finds the outfit helpers (raw title functions). Read when he
    /// chooses an item, not to open; without them the line is "Wardrobe unavailable.".
    pub helpers_ready: bool,
    /// IS_META_PED_USING_COMPONENT of the chosen item: it is visible on him.
    pub component: bool,
}

/// The prompt line, data for the host to render on the Home source.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Line {
    /// "Hold Y   Use wardrobe"
    Use,
    /// "{index}/{count}  {name}{ (worn)}   Left/Right  Browse   A  Wear   B  Back". The host
    /// names `item`; without a name it shows "{kind} {number}".
    Choice {
        index: usize,
        count: usize,
        item: u32,
        kind: &'static str,
        number: usize,
        worn: bool,
    },
    Changing,
    Equipped,
    Unconfirmed,
    WardrobeUnavailable,
    ClothingUnavailable,
    NoClothing,
}

/// What the wardrobe did with the Home prompt this tick.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Prompt {
    /// Not at a wardrobe: the other home lines show.
    Yield,
    /// Show this and drop the other home lines. `None` withdraws.
    Hold(Option<Line>),
}

#[derive(Clone, Copy)]
struct Garment {
    item: Item,
    kind: &'static str,
    number: usize,
}

#[derive(Clone, Copy, PartialEq)]
enum Visual {
    None,
    /// A dress was asked; waiting for the host's answer.
    Asked {
        at: u64,
        refresh: bool,
    },
    Sent(u64),
    Failed,
}

struct Menu {
    home: u32,
    ped: Entity,
    generation: u64,
    inventory: u32,
    body: u32,
    items: Vec<Garment>,
    selected: usize,
    since: u64,
    requested: Option<u64>,
    visual: Visual,
    refreshed: bool,
}

#[derive(Default)]
pub struct Wardrobe {
    menu: Option<Menu>,
    notice: Option<(Line, u64)>,
}

impl Wardrobe {
    pub fn is_open(&self) -> bool {
        self.menu.is_some()
    }

    /// A load, or leaving the wardrobe.
    pub fn reset(&mut self, out: &mut Vec<Intent>) {
        if self.menu.take().is_some() {
            out.push(Intent::Chooser(false));
        }
    }

    /// The host's answer to `Intent::Dress`.
    pub fn queued(&mut self, ok: bool, now: u64) {
        let Some(m) = &mut self.menu else { return };
        let Visual::Asked { refresh, .. } = m.visual else {
            return;
        };
        m.refreshed |= refresh && ok;
        m.visual = if ok {
            Visual::Sent(now)
        } else {
            Visual::Failed
        };
    }

    fn end(&mut self, line: Line, now: u64, out: &mut Vec<Intent>) -> Prompt {
        self.reset(out);
        self.notice = Some((line, now + NOTICE_MS));
        Prompt::Hold(Some(line))
    }

    fn here(sight: &Sight) -> Option<u32> {
        let home = sight.home?;
        let (back, heading) = sight.fixtures.wardrobe_at(home)?;
        front(home, back, heading, sight.pos)?;
        (sight.owned && sight.fixtures.has(home, "wardrobe") && sight.on_foot && sight.prop_there)
            .then_some(home)
    }

    pub fn tick(&mut self, now: u64, sight: &Sight, out: &mut Vec<Intent>) -> Prompt {
        let notice = self.notice.filter(|n| now < n.1).map(|n| n.0);
        let Some(home) = Self::here(sight) else {
            self.reset(out);
            return notice.map_or(Prompt::Yield, |l| Prompt::Hold(Some(l)));
        };
        let body = body_for(sight.character);
        if self.menu.is_none() {
            if let Some(l) = notice {
                return Prompt::Hold(Some(l));
            }
            if sight.targeted || sight.notice_up {
                return Prompt::Yield;
            }
            if !sight.pressed {
                return Prompt::Hold(Some(Line::Use));
            }
            return self.open(now, home, body, sight, out);
        }
        let m = self.menu.as_mut().expect("open menu");
        let [left, right, a, b] = sight.chooser;
        if (m.requested.is_none() && (b || now > m.since + IDLE_MS))
            || m.home != home
            || m.ped != sight.ped
            || m.generation != sight.generation
            || m.inventory != sight.inventory
            || Some(m.body) != body
        {
            self.reset(out);
            return Prompt::Hold(None);
        }
        if let Some(started) = m.requested {
            return self.confirm(now, started, sight, out);
        }
        if a {
            return self.wear(now, sight, out);
        }
        if left || right {
            let len = m.items.len();
            m.selected = (m.selected + if left { len - 1 } else { 1 }) % len;
            m.since = now;
        }
        self.choice(sight)
    }

    fn open(
        &mut self,
        now: u64,
        home: u32,
        body: Option<u32>,
        sight: &Sight,
        out: &mut Vec<Intent>,
    ) -> Prompt {
        let Some(body) = body.filter(|_| sight.equip_ready) else {
            return self.end(Line::WardrobeUnavailable, now, out);
        };
        let Some(closet) = closet_of(sight.closets, body) else {
            return self.end(Line::WardrobeUnavailable, now, out);
        };
        let mut items: Vec<Garment> = Vec::new();
        for item in closet.items.iter().filter(|i| allowed(i, closet.guid)) {
            if let Some(kind) = clothing_kind(body, item.id) {
                items.push(Garment {
                    item: *item,
                    kind,
                    number: items.len() + 1,
                });
            }
        }
        if items.is_empty() {
            return self.end(Line::NoClothing, now, out);
        }
        items.sort_by_key(|g| (g.kind != "top", g.kind));
        let selected = items
            .iter()
            .position(|g| g.item.worn == Some(false))
            .unwrap_or(0);
        self.menu = Some(Menu {
            home,
            ped: sight.ped,
            generation: sight.generation,
            inventory: sight.inventory,
            body,
            items,
            selected,
            since: now,
            requested: None,
            visual: Visual::None,
            refreshed: false,
        });
        out.push(Intent::Chooser(true));
        self.choice(sight)
    }

    fn choice(&self, sight: &Sight) -> Prompt {
        let m = self.menu.as_ref().expect("open menu");
        let g = m.items[m.selected];
        Prompt::Hold(Some(Line::Choice {
            index: m.selected + 1,
            count: m.items.len(),
            item: g.item.id,
            kind: g.kind,
            number: g.number,
            worn: worn(sight, m.body, &g.item) == Some(true),
        }))
    }

    /// A on a choice: everything checked again; no item is given, removed or unequipped.
    fn wear(&mut self, now: u64, sight: &Sight, out: &mut Vec<Intent>) -> Prompt {
        let m = self.menu.as_mut().expect("open menu");
        let chosen = m.items[m.selected];
        let Some(closet) = closet_of(sight.closets, m.body) else {
            return self.end(Line::WardrobeUnavailable, now, out);
        };
        if !sight.helpers_ready {
            return self.end(Line::WardrobeUnavailable, now, out);
        }
        let item = chosen.item;
        let live = closet.items.iter().find(|i| {
            i.guid == item.guid && i.id == item.id && i.slot == item.slot && allowed(i, closet.guid)
        });
        let Some(live) = live.filter(|_| clothing_kind(m.body, item.id) == Some(chosen.kind))
        else {
            return self.end(Line::ClothingUnavailable, now, out);
        };
        if !protagonist(sight.model, m.body) {
            return self.end(Line::WardrobeUnavailable, now, out);
        }
        match live.worn {
            // A previous request may have changed the GUID alone: retry the visual.
            Some(true) => {}
            None => return self.end(Line::ClothingUnavailable, now, out),
            Some(false) => out.push(Intent::Equip {
                inventory: m.inventory,
                guid: item.guid,
            }),
        }
        m.requested = Some(now);
        // v7 keeps the choice's line until the next tick.
        self.choice(sight)
    }

    /// After a request: the worn byte, then the streamed item, then a top's layers.
    fn confirm(&mut self, now: u64, started: u64, sight: &Sight, out: &mut Vec<Intent>) -> Prompt {
        let changing = Prompt::Hold(Some(Line::Changing));
        let m = self.menu.as_mut().expect("open menu");
        let chosen = m.items[m.selected];
        let worn = worn(sight, m.body, &chosen.item) == Some(true);
        let dress = |m: &mut Menu, refresh, out: &mut Vec<Intent>| {
            m.visual = Visual::Asked { at: now, refresh };
            out.push(Intent::Dress {
                ped: m.ped,
                body: m.body,
                item: chosen.item.id,
                refresh,
            });
        };
        match m.visual {
            Visual::None => {
                if worn && protagonist(sight.model, m.body) {
                    dress(m, false, out);
                    changing
                } else if !worn && now.saturating_sub(started) < CONFIRM_MS {
                    changing
                } else {
                    self.end(Line::Unconfirmed, now, out)
                }
            }
            Visual::Asked { at, .. } if now.saturating_sub(at) < CONFIRM_MS => changing,
            Visual::Asked { .. } | Visual::Failed => self.end(Line::Unconfirmed, now, out),
            Visual::Sent(sent) => {
                let ms = now.saturating_sub(sent);
                if ms < SETTLE_MS && worn {
                    return changing;
                }
                let matched = worn && sight.component;
                if !matched && worn && ms < CONFIRM_MS {
                    return changing;
                }
                if matched && !m.refreshed && chosen.kind == "top" {
                    if !protagonist(sight.model, m.body) {
                        return self.end(Line::Unconfirmed, now, out);
                    }
                    dress(m, true, out);
                    return changing;
                }
                let line = if matched {
                    Line::Equipped
                } else {
                    Line::Unconfirmed
                };
                self.end(line, now, out)
            }
        }
    }
}

/// The worn byte of that exact item now.
fn worn(sight: &Sight, body: u32, item: &Item) -> Option<bool> {
    closet_of(sight.closets, body)?
        .items
        .iter()
        .find(|i| {
            i.guid == item.guid && i.id == item.id && i.parent == item.parent && i.slot == item.slot
        })?
        .worn
}
