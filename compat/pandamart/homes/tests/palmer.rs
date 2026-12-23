//! Ambient guards and guests at owned homes (shoppalmer.rs, the homes part): who is removed,
//! who is made friendly, and that every change is handed back.
mod common;
use common::*;
use pandamart_homes::palmer::*;
use pandamart_homes::way::*;
use pandamart_homes::{Entity, Intent, Point};
use std::collections::HashMap;

const ME: Entity = [1, 1];
const GUARD: Entity = [8, 1];

#[derive(Default)]
struct Street {
    dock: Dock,
    deeds: Deeds,
    now: u64,
    pos: Point,
    owned: Vec<u32>,
    generation: u64,
    free: bool,
    people: Vec<Person>,
    groups: HashMap<Entity, u32>,
    blocked: Vec<Entity>,
    fighting: Vec<Entity>,
    scripted: Vec<Entity>,
    shell: u32,
    /// The running script and its thread; who owns a mission entity.
    script: u32,
    thread: u32,
    owners: HashMap<Entity, u32>,
}

fn group_after(base: u32, e: Entity, out: &[Intent]) -> u32 {
    out.iter().fold(base, |g, i| match i {
        Intent::SetRelation(p, to) if *p == e => *to,
        _ => g,
    })
}

fn blocked_after(base: bool, e: Entity, out: &[Intent]) -> bool {
    out.iter().fold(base, |b, i| match i {
        Intent::BlockEvents(p, on) if *p == e => *on,
        _ => b,
    })
}

/// The host's readings for one tick, the closures kept alive in the block: the dock is
/// borrowed apart from the fields the closures read.
macro_rules! with_sight {
    ($s:expr, $sight:ident => $body:expr) => {{
        let count = |k: u32| $s.owned.contains(&k);
        let ambient = |e: Entity, _: u64| !$s.scripted.contains(&e);
        let fighting = |e: Entity| $s.fighting.contains(&e);
        let group = |e: Entity, out: &[Intent]| {
            group_after($s.groups.get(&e).copied().unwrap_or(0), e, out)
        };
        let blocked = |e: Entity, out: &[Intent]| blocked_after($s.blocked.contains(&e), e, out);
        let shell_of = $s.shell;
        let shell = |_: Entity| shell_of;
        let shell_at = |_: Point| shell_of;
        let owner_of = |e: Entity, _: u64| $s.owners.get(&e).copied();
        let $sight = Sight {
            me: ME,
            pos: $s.pos,
            generation: $s.generation,
            ready: true,
            free: $s.free,
            count: &count,
            people: &$s.people,
            ambient: &ambient,
            fighting: &fighting,
            group: &group,
            shell: &shell,
            shell_at: &shell_at,
            events_blocked: &blocked,
            script: $s.script,
            thread: $s.thread,
            owner_of: &owner_of,
        };
        $body
    }};
}

impl Street {
    /// The script tick's look for the compound's own guards (after the maker tick).
    fn compound(&mut self, out: &mut Vec<Intent>) {
        let now = self.now;
        with_sight!(self, sight => self.dock.compound_tick(now, &sight, &self.deeds, out));
        self.apply(out);
    }

    fn apply(&mut self, out: &[Intent]) {
        for i in out {
            match *i {
                Intent::SetRelation(e, g) => {
                    self.groups.insert(e, g);
                }
                Intent::BlockEvents(e, true) => self.blocked.push(e),
                Intent::BlockEvents(e, false) => self.blocked.retain(|x| *x != e),
                Intent::DeleteAmbient(e) => self.people.retain(|p| p.ped != e),
                _ => {}
            }
        }
    }

    fn step(&mut self) -> Vec<Intent> {
        self.now += 250;
        let mut out = Vec::new();
        let now = self.now;
        with_sight!(self, sight => self.dock.tick(now, &sight, &self.deeds, &mut out));
        self.apply(&out);
        out
    }
}

fn door(key: u32) -> Point {
    let p = WAYS[way_of(key).unwrap()].door();
    [p[0], p[1], p[2]]
}

/// An owner at the Watson gate with one Polilla guard two metres off.
fn watson() -> Street {
    let at = door(WATSON);
    let (model, group) = GUARDS[PALMER];
    let mut s = Street {
        pos: at,
        owned: vec![WATSON],
        free: true,
        generation: 1,
        ..Street::default()
    };
    s.people = vec![Person {
        ped: GUARD,
        model,
        at: [at[0] + 2.0, at[1], at[2]],
    }];
    s.groups.insert(GUARD, group);
    s
}

#[test]
fn an_owned_sites_guard_on_the_grounds_is_removed() {
    let mut s = watson();
    let out = s.step();
    assert!(has(&out, Intent::DeleteAmbient(GUARD)), "{out:?}");
}

#[test]
fn nothing_happens_to_strangers_or_at_a_site_that_is_not_his() {
    let mut s = watson();
    s.owned.clear();
    assert!(s.step().is_empty());
    // A civilian across the public street is left alone; one on the deed itself is an ambient
    // guest and is cleared, as v7 does.
    let mut s = across_the_street();
    s.people[0].model = 5;
    s.fighting.clear();
    assert!(s.step().is_empty(), "a passing civilian");
    let mut s = watson();
    s.people[0].model = 5;
    assert!(has(&s.step(), Intent::DeleteAmbient(GUARD)));
    let mut s = watson();
    s.free = false;
    assert!(s.step().is_empty(), "a cutscene or objective");
    let mut s = watson();
    s.scripted.push(GUARD);
    assert!(s.step().is_empty(), "a scripted ped is never touched");
}

/// A guard across the public street: in the approach zone, off the deed.
fn across_the_street() -> Street {
    let mut s = watson();
    let at = door(WATSON);
    let far = (3..40)
        .map(|d| d as f32)
        .flat_map(|d| [[d, 0.0], [-d, 0.0], [0.0, d], [0.0, -d]])
        .map(|[x, y]| [at[0] + x, at[1] + y, at[2]])
        .find(|&p| {
            guard_area(p).is_some_and(|a| a.site == Site::Way(WATSON))
                && !grounds(guard_area(p).unwrap(), p)
        })
        .expect("a place in the zone but off the grounds");
    s.people[0].at = far;
    // A regular faction member is only a threat while attacking.
    s.people[0].model = POLILLA_MEMBERS[0];
    s.fighting.push(GUARD);
    s.scripted.clear();
    s
}

#[test]
fn an_attacking_member_off_the_deed_is_made_friendly_or_removed_and_restored_on_leaving() {
    let mut s = across_the_street();
    let out = s.step();
    if has(&out, Intent::DeleteAmbient(GUARD)) {
        return;
    }
    assert!(has(&out, Intent::SetRelation(GUARD, ALLY)), "{out:?}");
    assert!(has(&out, Intent::BlockEvents(GUARD, true)));
    assert!(
        has(&out, Intent::ClearTasks(GUARD, true)),
        "the attack is cancelled"
    );
    // The same tick's facts do not repeat the writes.
    s.fighting.clear();
    let again = s.step();
    assert!(
        !again
            .iter()
            .any(|i| matches!(i, Intent::SetRelation(..) | Intent::BlockEvents(..))),
        "{again:?}"
    );
    // Leaving gives both back.
    s.pos = [s.pos[0] + 500.0, s.pos[1], s.pos[2]];
    let out = s.step();
    assert!(has(&out, Intent::SetRelation(GUARD, POLILLA)));
    assert!(has(&out, Intent::BlockEvents(GUARD, false)));
}

#[test]
fn a_new_world_forgets_handles_without_writing_to_them() {
    let mut s = across_the_street();
    s.step();
    s.generation += 1;
    s.pos = [s.pos[0] + 500.0, s.pos[1], s.pos[2]];
    assert!(s.step().is_empty());
}

#[test]
fn guard_rules_match_v7() {
    let home = Site::Way(TRAILER);
    let (model, group) = GUARDS[0];
    assert!(!home.accepts(model, group, false));
    assert!(home.accepts(model, group, true));
    assert!(home.accepts(SECURITY[0], GUARD_GROUP, false));
    assert!(
        !home.accepts(BOUNCER.0, BOUNCER.1, true),
        "bouncers belong to the businesses slice"
    );
    assert!(Site::Way(WATSON).accepts(GUARDS[PALMER].0, POLILLA, false));
    assert!(!Site::Way(WATSON).accepts(POLILLA_MEMBERS[1], POLILLA, false));
    assert!(compound_guard(COMPOUND, 3, 3, SAFEHOUSE_GUARD, POLILLA));
    assert!(!compound_guard(COMPOUND, 3, 4, SAFEHOUSE_GUARD, POLILLA));
    assert!(locate([f32::NAN, 0.0, 0.0]).is_none());
}

#[test]
fn the_watson_compounds_own_guards_are_cleared_by_the_script_tick() {
    // The guard belongs to the compound's free-roam script: a mission entity, so the maker
    // tick's vacate never takes it.
    let mut s = watson();
    s.scripted.push(GUARD);
    s.owners.insert(GUARD, 7);
    let other = [9, 1];
    s.people.push(Person {
        ped: other,
        model: GUARDS[PALMER].0,
        at: s.people[0].at,
    });
    s.scripted.push(other);
    s.owners.insert(other, 8);
    // The running script is not the compound's: nothing.
    let out = s.step();
    assert!(!has(&out, Intent::DeleteAmbient(GUARD)));
    let mut again = Vec::new();
    s.compound(&mut again);
    assert!(again.is_empty());
    // It is, on the thread that owns the guard: the guard goes, the other script's stays.
    s.script = COMPOUND;
    s.thread = 7;
    s.compound(&mut again);
    assert_eq!(again, vec![Intent::DeleteAmbient(GUARD)]);
    assert!(s.people.iter().any(|p| p.ped == other));
    // At most every 100 ms: the next tick so soon does nothing.
    s.owners.insert(other, 7);
    s.now += 50;
    let mut soon = Vec::new();
    s.compound(&mut soon);
    assert!(soon.is_empty());
    // Away from Watson: not his to clear any more.
    s.now += 100;
    s.pos = [s.pos[0] + 500.0, s.pos[1], s.pos[2]];
    s.compound(&mut soon);
    assert!(soon.is_empty());
    assert!(s.people.iter().any(|p| p.ped == other));
}
