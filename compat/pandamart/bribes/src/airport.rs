//! shopairport.rs: city airport access goes with the airfield deed. The airport warns the
//! owner first, then starts a separate police incident; the warning is declined while he is
//! still completely clean. No wanted ceiling, ignore flag, crime record edits or timed grace.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::Point;

/// The north strip shows this dispatch (`_GET_CRIME_DISPATCH_TYPE_FOR_PLAYER`) about six
/// seconds before airport_law_response.
pub const WARNING: u32 = 0x51b1_978e;

/// Ground bounds from map landmarks. The game must also confirm restricted ground and the
/// exact airport warning. Public parking and streets are left out.
pub fn airside([x, y, z]: Point) -> bool {
    if !(-4.0..=90.0).contains(&z) || !(-3710.0..=-1970.0).contains(&x) {
        return false;
    }
    let south = -575.0 - (x + 3584.0) * 0.6304;
    (-560.0..=-45.0).contains(&y)
        || (x < -2450.0 && y <= -500.0 && y >= south - 130.0)
        || (x <= -2050.0 && (y - south).abs() <= 145.0)
}

/// v7 `eligible`: the owner of the deed, no mission objective, airside, no star, no score and
/// no incident. Never clear an active response or existing stars.
pub fn eligible(
    owner: bool,
    mission: bool,
    pos: Point,
    stars: i32,
    score: i32,
    incident: i32,
) -> bool {
    owner && !mission && airside(pos) && stars == 0 && score == 0 && incident == -1
}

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
    /// this tick (the host then applies `Intent::DeclineWarning`).
    pub fn update(&mut self, pos: Point, stars: i32, mission: bool, air: &Air) -> bool {
        if !airside(pos) || !eligible(air.owner, mission, pos, stars, air.score, air.incident) {
            self.last = None;
            return false;
        }
        let (Some(inside), Some(kind)) = (air.restricted, air.dispatch) else {
            return false;
        };
        self.last = Some((kind, inside));
        inside && kind == WARNING
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn only_an_unwanted_owner_on_the_airside_can_decline_a_warning() {
        let runway = [-2554.73, -270., 4.68];
        for p in [
            runway,
            [-2554.73, -118.84, 4.32],
            [-2855., -1035., 4.],
            [-2056., -482., 4.],
        ] {
            assert!(eligible(true, false, p, 0, 0, -1));
        }
        for p in [
            [-2110.2, -790.9, 4.4],
            [-1595.55, -667.36, 3.86],
            [-2554., -270., 300.],
            [f32::NAN, -200., 4.],
        ] {
            assert!(!eligible(true, false, p, 0, 0, -1));
        }
        assert!(!eligible(false, false, runway, 0, 0, -1));
        assert!(!eligible(true, true, runway, 0, 0, -1));
        assert!(!eligible(true, false, runway, 1, 0, -1));
        assert!(!eligible(true, false, runway, 0, 1, -1));
        assert!(!eligible(true, false, runway, 0, 0, 0));
    }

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
