// Adapted from PandaMart v7 shopairport.rs.
//! City airport access goes with the airfield deed. The airport warns first, then starts a
//! separate police incident; the owner declines the warning while still completely clean.
//! No wanted ceiling, ignore flag, crime record edit or timed grace.
use crate::Intent;

/// The dispatch type of the airside warning.
pub const WARNING: u32 = 0x51b1_978e;

/// Ground bounds from map landmarks. The game must also confirm restricted ground.
pub fn airside([x, y, z]: [f32; 3]) -> bool {
    if !(-4.0..=90.0).contains(&z) || !(-3710.0..=-1970.0).contains(&x) {
        return false;
    }
    let south = -575.0 - (x + 3584.0) * 0.6304;
    (-560.0..=-45.0).contains(&y)
        || (x < -2450.0 && y <= -500.0 && y >= south - 130.0)
        || (x <= -2050.0 && (y - south).abs() <= 145.0)
}

#[derive(Clone, Copy, Debug)]
pub struct Police {
    pub at: [f32; 3],
    pub stars: i32,
    pub score: i32,
    /// -1 when there is no incident.
    pub incident: i32,
    pub mission: bool,
    /// The game reports him trespassing.
    pub restricted: bool,
    /// The pending crime dispatch type.
    pub dispatch: u32,
}

impl Police {
    /// `airfield_owned` is this save's deed ([`crate::Hangar::owned`]).
    pub fn decline(&self, airfield_owned: bool) -> Option<Intent> {
        (airfield_owned
            && !self.mission
            && airside(self.at)
            && self.stars == 0
            && self.score == 0
            && self.incident == -1
            && self.restricted
            && self.dispatch == WARNING)
            .then_some(Intent::ClearWarning)
    }
}
