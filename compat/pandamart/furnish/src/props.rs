//! The editor's own props (shoprooms.rs's maker, the part the editor uses): one new creation
//! a tick inside the script entity table guard, live ones edited in place so a preview never
//! respawns, unwanted ones deleted.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.

use crate::{Entity, Intent, Prop};
use pandamart_homes::room::{GIVE_UP_MS, REFUSED_MS, RESERVE_FOR_GAME, TRIES};

/// One prop the scene wants: `(site, group id, part)` names it across moves.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Part {
    pub site: u32,
    pub key: (u32, u8),
    pub prop: Prop,
    pub preview: bool,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum State {
    Asked,
    Making,
    Made,
    Failed,
}

#[derive(Clone, Copy, Debug)]
pub struct Made {
    pub id: u32,
    pub site: u32,
    pub key: (u32, u8),
    pub prop: Prop,
    pub state: State,
    pub entity: Entity,
    pub preview: bool,
    /// No longer wanted while still being made: deleted when it lands.
    pub dropped: bool,
    since: u64,
    tries: u32,
}

/// The host's creation reports and readings.
#[derive(Clone, Copy)]
pub struct Pool<'a> {
    /// DOES_ENTITY_EXIST; the model is given for the host's log, as v7 logs a prop that
    /// came back with another model and keeps it.
    pub exists: &'a dyn Fn(Entity, u64) -> bool,
    /// Finished creations `(id, entity)`; `[0; 2]` for one that gave no entity.
    pub made: &'a [(u32, Entity)],
    pub faulted: &'a [u32],
    pub refused: &'a [u32],
    /// The script entity table (in use, capacity), when it could be read.
    pub table: Option<(i32, u32)>,
}

#[derive(Default)]
pub struct Props {
    list: Vec<Made>,
    next: u32,
}

impl Props {
    pub fn list(&self) -> &[Made] {
        &self.list
    }

    /// Creations the host reports, whether or not the prop is still wanted.
    pub(crate) fn poll(&mut self, now: u64, pool: &Pool, out: &mut Vec<Intent>) {
        self.list.retain_mut(|p| {
            if p.state != State::Making {
                return true;
            }
            if let Some(&(_, entity)) = pool.made.iter().find(|m| m.0 == p.id) {
                if entity == [0; 2] || !(pool.exists)(entity, p.prop.model) {
                    p.state = State::Failed;
                } else if p.dropped {
                    out.push(Intent::DeleteProp(entity));
                    return false;
                } else {
                    p.entity = entity;
                    p.state = State::Made;
                    out.push(Intent::MoveProp(entity, p.prop.at));
                    turn(entity, p.prop, out);
                    // shoprooms.rs `props`: every prop that may snap is grounded where it
                    // lands, a preview included; only then is a preview's collision taken off.
                    if !p.prop.nosnap {
                        out.push(Intent::GroundProp(entity));
                    }
                    if p.preview {
                        out.push(Intent::PropCollision(entity, false));
                    }
                    out.push(Intent::FreezeProp(entity));
                }
            } else if pool.refused.contains(&p.id) && now < p.since + REFUSED_MS && p.tries < TRIES
            {
                p.state = State::Asked;
            } else if pool.refused.contains(&p.id)
                || pool.faulted.contains(&p.id)
                || now > p.since + GIVE_UP_MS
            {
                p.state = State::Failed;
            }
            !(p.dropped && p.state != State::Making)
        });
    }

    /// Brings the props to what the scene wants. `parts` is consumed. `restarted` names a
    /// group whose preview began this tick: a failed part of it is asked again.
    pub(crate) fn sync(
        &mut self,
        now: u64,
        pool: &Pool,
        parts: &mut Vec<Part>,
        restarted: Option<u32>,
        out: &mut Vec<Intent>,
    ) {
        self.list.retain_mut(|p| {
            if p.dropped {
                return true;
            }
            let found = parts
                .iter()
                .position(|w| w.site == p.site && w.key == p.key && w.prop.model == p.prop.model);
            let Some(i) = found else {
                // A failed part blocks retries only while it stays requested.
                return match p.state {
                    State::Made => {
                        out.push(Intent::DeleteProp(p.entity));
                        false
                    }
                    State::Making => {
                        p.dropped = true;
                        true
                    }
                    State::Asked | State::Failed => false,
                };
            };
            if p.state == State::Failed && restarted == Some(p.key.0) {
                return false;
            }
            let want = parts.swap_remove(i);
            if p.state == State::Made && (p.prop != want.prop || p.preview != want.preview) {
                if !(pool.exists)(p.entity, p.prop.model) {
                    parts.push(want); // gone: asked again
                    return false;
                }
                put(p, want, out);
            }
            p.prop = want.prop;
            p.preview = want.preview;
            true
        });
        for w in parts.drain(..) {
            self.next = self.next.wrapping_add(1);
            self.list.push(Made {
                id: self.next,
                site: w.site,
                key: w.key,
                prop: w.prop,
                state: State::Asked,
                entity: [0; 2],
                preview: w.preview,
                dropped: false,
                since: now,
                tries: 0,
            });
        }
        if let Some((used, capacity)) = pool.table
            && capacity > 0
            && used + 1 > capacity as i32 - RESERVE_FOR_GAME
        {
            return;
        }
        if let Some(p) = self.list.iter_mut().find(|p| p.state == State::Asked) {
            p.state = State::Making;
            p.since = now;
            p.tries += 1;
            out.push(Intent::AskProp {
                id: p.id,
                prop: p.prop,
            });
        }
    }
}

fn turn(entity: Entity, prop: Prop, out: &mut Vec<Intent>) {
    out.push(Intent::TurnProp {
        entity,
        tilt: prop.tilt,
        heading: prop.heading,
    });
}

/// shopfurniture.rs `put`: a dragged preview moves or turns only what changed.
fn put(p: &Made, next: Part, out: &mut Vec<Intent>) {
    let e = p.entity;
    let preview = next.preview;
    let next = next.prop;
    if preview && !p.preview {
        out.push(Intent::PropCollision(e, false));
    }
    let dragging = preview && p.preview;
    if !dragging || p.prop.at != next.at {
        out.push(Intent::MoveProp(e, next.at));
    }
    if !dragging || p.prop.heading != next.heading || p.prop.tilt != next.tilt {
        turn(e, next, out);
    }
    if !preview {
        if p.preview {
            out.push(Intent::PropCollision(e, true));
        }
        if !next.nosnap {
            out.push(Intent::GroundProp(e));
        }
    }
    if !dragging {
        out.push(Intent::FreezeProp(e));
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// shoprooms.rs `props`: a prop that may snap is grounded where it lands, a preview
    /// included; only then is a preview's collision taken off; then it is frozen.
    #[test]
    fn a_landing_prop_is_grounded_before_a_preview_loses_its_collision() {
        let prop = Prop {
            model: 7,
            at: [1.0, 2.0, 3.0],
            heading: 90.0,
            nosnap: false,
            tilt: 0.0,
        };
        let e = [9, 9];
        for (preview, nosnap) in [(false, false), (true, false), (true, true)] {
            let mut props = Props::default();
            let mut parts = vec![Part {
                site: 1,
                key: (1, 0),
                prop: Prop { nosnap, ..prop },
                preview,
            }];
            let empty = Pool {
                exists: &|_, _| true,
                made: &[],
                faulted: &[],
                refused: &[],
                table: None,
            };
            let mut out = Vec::new();
            props.sync(0, &empty, &mut parts, None, &mut out);
            let [Intent::AskProp { id, prop: asked }] = out[..] else {
                panic!("{out:?}")
            };
            assert_eq!(asked.nosnap, nosnap);
            let made = [(id, e)];
            let pool = Pool {
                made: &made,
                ..empty
            };
            let mut out = Vec::new();
            props.poll(100, &pool, &mut out);
            let mut expected = vec![
                Intent::MoveProp(e, prop.at),
                Intent::TurnProp {
                    entity: e,
                    tilt: 0.0,
                    heading: 90.0,
                },
            ];
            if !nosnap {
                expected.push(Intent::GroundProp(e));
            }
            if preview {
                expected.push(Intent::PropCollision(e, false));
            }
            expected.push(Intent::FreezeProp(e));
            assert_eq!(out, expected, "preview {preview} nosnap {nosnap}");
        }
    }
}
