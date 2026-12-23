//! shopbag.rs: carried stock is the game's own items in the character's Stash Bag. One job at
//! a time; what moved is what the game's count says, never what was asked.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.

/// The most of one kind a character carries.
pub const CARRY_MOST: u32 = 99;
/// A request still pending after this long is reported as unconfirmed, and waited for.
pub const SLOW_MS: u64 = 10_000;

/// A request the host dispatched. Its meaning stays with the adapter.
pub type Request = u64;
/// A Stash Bag found off the character.
pub type Bag = [u32; 4];

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Poll {
    Pending,
    Done,
    Refused,
    /// The record is gone: only the count can say what happened.
    Gone,
}

/// The inventory of the current player. The provider pins the owner and dispatches each
/// request at most once; `None` means nothing was dispatched.
pub trait BagAdapter {
    fn carried(&mut self, item: u32) -> u32;
    fn has_bag(&mut self) -> bool;
    /// His own Stash Bag away from him (a car's trunk), optionally only one holding `item`.
    fn stray_bag(&mut self, holding: Option<u32>) -> Option<Bag>;
    fn give_bag(&mut self) -> Option<Request>;
    fn move_bag(&mut self, bag: Bag) -> Option<Request>;
    fn add(&mut self, item: u32, units: u32) -> Option<Request>;
    /// Removes up to `most` units from one stack.
    fn remove(&mut self, item: u32, most: u32) -> Option<Request>;
    fn poll(&mut self, request: Request) -> Poll;
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Kind {
    /// 0 units: the Stash Bag alone.
    Load {
        units: u32,
    },
    Sell {
        units: u32,
    },
    Fetch {
        bag: Bag,
    },
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Done {
    /// Units the count rose (load) or fell (sale) by.
    pub moved: u32,
    pub new_bag: bool,
    pub fetched: bool,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum Phase {
    Start,
    BagAsked,
    BagFetched,
    ItemsAsked,
}

#[derive(Clone, Copy, Debug)]
pub struct Job {
    item: u32,
    kind: Kind,
    phase: Phase,
    before: u32,
    /// Carried when the removal in flight was sent.
    sent: u32,
    request: Option<(Request, u64)>,
    refused: bool,
    new_bag: bool,
    fetched: bool,
}

impl Job {
    pub fn new(kind: Kind, item: u32, bag: &mut impl BagAdapter) -> Self {
        let kind = match kind {
            Kind::Load { units } => Kind::Load {
                units: units.min(CARRY_MOST),
            },
            other => other,
        };
        let before = bag.carried(item);
        Self {
            item,
            kind,
            phase: Phase::Start,
            before,
            sent: before,
            request: None,
            refused: false,
            new_bag: false,
            fetched: false,
        }
    }

    /// Whether the request in flight has been out too long.
    pub fn slow(&self, now: u64) -> bool {
        self.request
            .is_some_and(|(_, since)| now.saturating_sub(since) >= SLOW_MS)
    }

    /// Takes the next step: `Some` once the job has ended.
    pub fn step(&mut self, now: u64, bag: &mut impl BagAdapter) -> Option<Done> {
        if let Some((request, _)) = self.request {
            match bag.poll(request) {
                Poll::Pending => return None,
                Poll::Refused => self.refused = true,
                Poll::Done | Poll::Gone => {}
            }
            self.request = None;
        }
        if let Some(request) = self.next(bag) {
            self.request = Some((request, now));
            return None;
        }
        Some(Done {
            moved: bag.carried(self.item).abs_diff(self.before),
            new_bag: self.new_bag,
            fetched: self.fetched,
        })
    }

    fn next(&mut self, bag: &mut impl BagAdapter) -> Option<Request> {
        match self.kind {
            Kind::Load { units } => {
                let has = bag.has_bag();
                match self.phase {
                    // His own bag away from him: moved back, never a second one.
                    Phase::Start if !has => match bag.stray_bag(None) {
                        Some(stray) => {
                            self.phase = Phase::BagFetched;
                            self.fetched = true;
                            bag.move_bag(stray)
                        }
                        None => {
                            self.phase = Phase::BagAsked;
                            self.new_bag = true;
                            bag.give_bag()
                        }
                    },
                    Phase::ItemsAsked => None,
                    _ if !has => None,
                    phase => {
                        // What a fetched bag already held is his, not a load.
                        if phase == Phase::BagFetched {
                            self.before = bag.carried(self.item);
                        }
                        self.phase = Phase::ItemsAsked;
                        if units == 0 {
                            None
                        } else {
                            bag.add(self.item, units)
                        }
                    }
                }
            }
            Kind::Sell { units } => {
                let now = bag.carried(self.item);
                // A request that moved nothing is not repeated.
                let stuck = self.phase == Phase::ItemsAsked && now >= self.sent;
                let left = units.saturating_sub(self.before.saturating_sub(now));
                if self.refused || stuck || left == 0 || now == 0 {
                    return None;
                }
                self.phase = Phase::ItemsAsked;
                self.sent = now;
                bag.remove(self.item, left)
            }
            Kind::Fetch { bag: stray } => {
                if self.phase == Phase::BagFetched {
                    return None;
                }
                self.phase = Phase::BagFetched;
                bag.move_bag(stray)
            }
        }
    }
}
