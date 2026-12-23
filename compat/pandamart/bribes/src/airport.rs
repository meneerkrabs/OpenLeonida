//! shopairport.rs as the bribes tick sees it: the warning's readings, what was seen last and
//! whether to decline. The ground bounds and the decline rule are the lot core's (slice 4b).
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::Point;
use pandamart_lot::Police;
pub use pandamart_lot::{WARNING, airside};

/// One tick's readings the airport warning needs (v7 `Pass::update`'s parameters).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Air {
    /// He owns the airfield deed (hangar::owned).
    pub owner: bool,
    /// GET_WANTED_SCORE.
    pub score: i32,
    /// _GET_WANTED_INCIDENT_FOR_PED; -1 when there is none.
    pub incident: i32,
    /// _IS_TRESPASSING_IN_ANY_AREA of him; `None` when unreadable.
    pub restricted: Option<bool>,
    /// _GET_CRIME_DISPATCH_TYPE_FOR_PLAYER; `None` when unreadable.
    pub dispatch: Option<u32>,
}

impl Default for Air {
    fn default() -> Self {
        Self {
            owner: false,
            score: 0,
            incident: -1,
            restricted: None,
            dispatch: None,
        }
    }
}

/// The pass over the airport each tick (v7 `airport::Pass`): what it saw last, so a change
/// is reported once.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Airport {
    last: Option<(u32, bool)>,
}

impl Airport {
    /// The dispatch kind and whether he stood on restricted ground, as last read while
    /// eligible; `None` while he is not.
    pub fn last(&self) -> Option<(u32, bool)> {
        self.last
    }

    /// A load or a new session: nothing is kept.
    pub fn reset(&mut self) {
        self.last = None;
    }

    /// `pos`, `stars` and `mission` as the sight read them. Whether the warning is declined
    /// this tick (the host then applies `Intent::DeclineWarning`). The rule itself is the lot
    /// core's `Police::decline`.
    pub fn update(&mut self, pos: Point, stars: i32, mission: bool, air: &Air) -> bool {
        let clean = stars == 0 && air.score == 0 && air.incident == -1;
        if !air.owner || mission || !clean || !airside(pos) {
            self.last = None;
            return false;
        }
        let (Some(restricted), Some(dispatch)) = (air.restricted, air.dispatch) else {
            return false;
        };
        self.last = Some((dispatch, restricted));
        let police = Police {
            at: pos,
            stars,
            score: air.score,
            incident: air.incident,
            mission,
            restricted,
            dispatch,
        };
        police.decline(air.owner).is_some()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_warning_is_declined_only_on_restricted_ground_with_the_exact_dispatch() {
        let runway = [-2554.73, -270., 4.68];
        let mut pass = Airport::default();
        let air = Air {
            owner: true,
            restricted: Some(true),
            dispatch: Some(WARNING),
            ..Air::default()
        };
        assert!(pass.update(runway, 0, false, &air));
        assert_eq!(pass.last(), Some((WARNING, true)));
        // Not a warning: a star's own dispatch is left alone.
        assert!(!pass.update(
            runway,
            0,
            false,
            &Air {
                dispatch: Some(0x1234_5678),
                ..air
            }
        ));
        assert_eq!(pass.last(), Some((0x1234_5678, true)));
        // On public ground, or unreadable: nothing.
        assert!(!pass.update(
            runway,
            0,
            false,
            &Air {
                restricted: Some(false),
                ..air
            }
        ));
        assert!(!pass.update(
            runway,
            0,
            false,
            &Air {
                dispatch: None,
                ..air
            }
        ));
        // Ineligible: the last reading is dropped.
        assert!(!pass.update(runway, 1, false, &air));
        assert_eq!(pass.last(), None);
        assert!(!pass.update([0.; 3], 0, false, &air));
        assert_eq!(pass.last(), None);
        assert!(pass.update(runway, 0, false, &air));
        pass.reset();
        assert_eq!(pass.last(), None);
    }
}
