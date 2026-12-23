//! Cash reaches BuckMe only on a hold inside the vault (shopislandcollect.rs). The hold
//! collects the amount that was shown when Y went down, once: a second courier arriving
//! mid-hold leaves the difference in the vault. A stale HUD line, a load and arrival with Y
//! down all require a release before a fresh hold can start. The line is data; the host
//! renders it. The save sampler owns both snapshots in v7, so a save sees the same transfer
//! on both sides.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::island::IslandView;
use crate::{Line, Point, couriers::SAFE};

/// A stale line is one not refreshed for this long (ms).
pub const STALE_MS: u64 = 600;
/// The count after a press, and how long a payment may take before "Payment busy".
pub const COUNT_MS: u64 = 1_500;
pub const NOTICE_MS: u64 = 4_000;
/// "Waiting for the bank." after a sent request (shopmoney.rs `TIMEOUT_S`).
pub const BANK_MS: u64 = 32_000;

/// v7 `distance`: near the back of the vault, south of the cash drop, standing.
pub fn distance([x, y, z]: Point) -> Option<f32> {
    let [sx, sy, floor] = SAFE;
    let d = (x - sx).hypot(y - sy);
    // The rear wall is north of this point. The south approach leaves
    // room for the player to stand east of the porter.
    (y < sy - 0.10 && d < 1.85 && (z - floor - 1.0).abs() < 0.65).then_some(d)
}

/// v7 `available`: the safe stands for this save, the vault is unlocked, no business clock
/// runs (shopclock::standing), the phone is closed and the menu is away.
pub fn available(safe_ready: bool, complete: bool, clock_standing: bool, phone_open: bool) -> bool {
    safe_ready && complete && !clock_standing && !phone_open
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Phase {
    Idle,
    Offered(i64),
    Counting { amount: i64, until: u64 },
    Notice(Line, u64),
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Visit {
    pub generation: u64,
    last: u64,
    pub phase: Phase,
}

impl Default for Visit {
    fn default() -> Self {
        Self {
            generation: 0,
            last: 0,
            phase: Phase::Idle,
        }
    }
}

impl Visit {
    pub fn counting(&self) -> bool {
        matches!(self.phase, Phase::Counting { .. })
    }

    /// The line this tick, and the phase after it.
    pub fn line(&mut self, view: &IslandView, now: u64, down: bool, pressed: bool) -> Line {
        // A stale HUD line, a load and arrival with Y down all require a
        // release before a fresh hold can start.
        if self.generation != view.generation || now.saturating_sub(self.last) >= STALE_MS {
            self.phase = Phase::Idle;
        }
        self.generation = view.generation;
        self.last = now;
        match self.phase {
            Phase::Notice(line, until) if now < until => return line,
            Phase::Counting { until, .. } if now < until => return Line::Counting,
            Phase::Counting { .. } => {
                self.phase = Phase::Notice(Line::Busy, now.saturating_add(3_000));
                return Line::Busy;
            }
            // A second courier can arrive mid-hold. Keep the amount that
            // was shown when Y went down and leave the difference here.
            Phase::Offered(amount) if amount <= view.safe && (pressed || down) => {
                if pressed {
                    self.phase = Phase::Counting {
                        amount,
                        until: now.saturating_add(COUNT_MS),
                    };
                    return Line::Counting;
                }
                return Line::Collect(amount);
            }
            _ => self.phase = Phase::Idle,
        }
        if view.safe <= 0 {
            Line::Empty {
                on_way: view.pending.iter().any(|&n| n > 0),
            }
        } else if down {
            Line::Release
        } else {
            self.phase = Phase::Offered(view.safe);
            Line::Collect(view.safe)
        }
    }

    /// The amount to collect: only in the tick after the press, for this save, before the
    /// deadline. Taking it ends the count.
    pub fn take(&mut self, generation: u64, now: u64) -> Option<i64> {
        let Phase::Counting { amount, until } = self.phase else {
            return None;
        };
        self.phase = Phase::Idle;
        (generation == self.generation && now == self.last && now < until).then_some(amount)
    }

    /// "Waiting for the bank." after a sent request (shopislandcollect.rs `deposit`).
    pub fn wait_for_bank(&mut self, now: u64, generation: u64) {
        self.generation = generation;
        self.last = now;
        self.phase = Phase::Notice(Line::Waiting, now.saturating_add(BANK_MS));
    }

    /// Shows `line` for a while, if this visit is the current save's.
    pub fn notice(&mut self, line: Line, now: u64, generation: u64) -> bool {
        if self.generation != generation {
            return false;
        }
        self.last = now;
        self.phase = Phase::Notice(line, now.saturating_add(NOTICE_MS));
        true
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn balance(safe: i64) -> IslandView {
        IslandView {
            safe,
            pending: [0; pandamart_empire::COUNT],
            generation: 1,
            quote: 0,
        }
    }

    #[test]
    fn collection_requires_standing_inside_the_vault_near_the_back() {
        let [x, y, z] = SAFE;
        assert!(distance([x + 0.7, y - 1.05, z + 1.0]).is_some());
        for pos in [
            [x, y + 1.0, z + 1.0],
            [x, y - 1.0, z],
            [x, y - 2.0, z + 1.0],
        ] {
            assert!(distance(pos).is_none());
        }
        // South of the drop only, and not in its rear wall.
        assert!(distance([x, y - 0.05, z + 1.0]).is_none());
        assert!(distance([x + 1.7, y - 0.5, z + 1.0]).is_some());
        assert!(distance([x + 1.8, y - 0.5, z + 1.0]).is_none());
    }

    #[test]
    fn a_held_button_collects_only_the_displayed_amount_once() {
        let mut v = Visit::default();
        let first = balance(1200);
        // Arriving with Y down: a release first.
        assert_eq!(v.line(&first, 100, true, true), Line::Release);
        assert_eq!(v.line(&first, 200, false, false), Line::Collect(1200));
        let more = balance(1700);
        assert_eq!(v.line(&more, 300, true, false), Line::Collect(1200));
        assert_eq!(v.line(&more, 400, true, true), Line::Counting);
        assert_eq!(v.take(1, 400), Some(1200));
        assert_eq!(v.take(1, 400), None);
        // Y still held from the last count: a release is needed before a new hold.
        assert_eq!(v.line(&balance(500), 500, true, true), Line::Release);
        assert_eq!(v.take(1, 500), None);
    }

    #[test]
    fn cash_in_transit_and_holds_from_another_save_cannot_pay() {
        let mut v = Visit::default();
        let mut view = balance(0);
        view.pending[0] = 1000;
        assert_eq!(
            v.line(&view, 100, false, false),
            Line::Empty { on_way: true }
        );
        view.pending[0] = 0;
        assert_eq!(
            v.line(&view, 100, false, false),
            Line::Empty { on_way: false }
        );
        assert_eq!(v.line(&balance(1000), 200, true, true), Line::Release);
        assert_eq!(v.take(1, 200), None);
        v.line(&balance(1000), 300, false, false);
        v.line(&balance(1000), 400, true, true);
        assert_eq!(v.take(2, 400), None);
        assert_eq!(v.take(1, 400), None);
    }

    #[test]
    fn a_busy_account_cannot_carry_a_request_past_its_deadline() {
        let mut v = Visit::default();
        let view = balance(2000);
        v.line(&view, 100, false, false);
        v.line(&view, 200, true, true);
        for now in (300..1700).step_by(100) {
            assert_eq!(v.line(&view, now, false, false), Line::Counting);
        }
        v.line(&view, 1700, false, false);
        assert_eq!(v.take(1, 1700), None);
        assert_eq!(v.phase, Phase::Notice(Line::Busy, 4700));
        assert_eq!(v.line(&view, 1800, false, false), Line::Busy);
        assert_eq!(v.line(&view, 4700, false, false), Line::Collect(2000));

        // A stale offer cannot authorize a new hold after a pause.
        v.line(&view, 5000, false, false);
        v.line(&view, 6000, true, true);
        assert_eq!(v.take(1, 6000), None);
        assert_eq!(v.line(&view, 6000, true, true), Line::Release);
        // The notice of another save is dropped.
        assert!(!v.notice(Line::Waiting, 6000, 2));
    }
}
