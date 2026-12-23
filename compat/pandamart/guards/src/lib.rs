//! Offline bodyguards: three slots, three tiers, wages at in-game midnight, follow or wait,
//! the player's group, his car, combat, death and dismissal; guards stay away on missions
//! and out of homes, his yacht, the cruise ship and business rooms. Fictional single-player
//! gameplay. No title calls, no console actions and no file of its own: every effect is an
//! [`Intent`] for the host.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
#![forbid(unsafe_code)]

mod away;
pub use away::*;
mod pay;
pub use pay::*;
mod body;
pub use body::*;
pub mod native;

use pandamart_core::K;
pub use pandamart_vehicles::{Entity, Frame, Owner};

/// A world place (x, y, z).
pub type Point = [f32; 3];
/// The player's 16-byte ped group.
pub type Group = [u64; 2];

/// At most this many guards: a four-seat car takes the player and three.
pub const CAP: usize = 3;
/// Wages for at most this many days at once.
pub const MOST_DAYS: i64 = 7;

/// What the player buys (append only: saves use the index).
#[derive(Clone, Copy, Debug)]
pub struct Tier {
    /// The phone's name and the name inside a sentence.
    pub name: &'static str,
    pub one: &'static str,
    /// The phone's "Weapon" line and the tier's page text.
    pub weapon: &'static str,
    pub about: &'static str,
    pub fee: K,
    pub wage: K,
    /// Models in order of choice; the first the title has is used.
    pub models: &'static [&'static str],
    /// Loadouts in order of choice, the next if the first left him unarmed.
    pub loadouts: &'static [u32],
    /// Health as a share of the model's own (of at least 100).
    pub health: f32,
    pub accuracy: u8,
    pub ability: u8,
}

/// The summary page's text (v7's `detail` of its summary row).
pub const SUMMARY_TEXT: &str = "Your people on the payroll. Tell them to wait here or to follow you, or dismiss one. Their wages are taken from your money at midnight, game time.";

pub const TIERS: [Tier; 3] = [
    Tier {
        name: "Doorman",
        one: "doorman",
        weapon: "pistol",
        about: "A doorman, armed with a pistol. He follows you on foot, rides in your car and fights anyone who attacks you, without being asked.",
        fee: K::GUARD_DOORMAN_FEE,
        wage: K::GUARD_DOORMAN_WAGE,
        models: &[
            "s_m_x_aa_bouncerlow_00",
            "s_m_m_aa_bouncerhigh_00",
            "cs_delights_bouncer",
        ],
        loadouts: &[0x8db3_5c42, 0x4bd7_8a34],
        health: 1.0,
        accuracy: 35,
        ability: 1,
    },
    Tier {
        name: "Security detail",
        one: "security detail",
        weapon: "submachine gun",
        about: "A security detail, armed with a submachine gun, with half again a doorman's health. He follows you, rides in your car and fights anyone who attacks you, without being asked.",
        fee: K::GUARD_DETAIL_FEE,
        wage: K::GUARD_DETAIL_WAGE,
        models: &[
            "s_m_x_privatesecuritybodyguard_00",
            "s_m_x_aa_privatesecurityhigh_00",
            "s_m_x_aa_securityguard_00",
        ],
        loadouts: &[0x6484_b32e, 0x2eb5_fe5b],
        health: 1.5,
        accuracy: 50,
        ability: 2,
    },
    Tier {
        name: "Private contractor",
        one: "private contractor",
        weapon: "carbine rifle",
        about: "A private contractor, armed with a carbine rifle, with two and a half times a doorman's health. He follows you, rides in your car and fights anyone who attacks you, without being asked.",
        fee: K::GUARD_CONTRACTOR_FEE,
        wage: K::GUARD_CONTRACTOR_WAGE,
        models: &[
            "s_m_x_aa_privatesecurityhighend_00",
            "s_m_x_di_privatesecurity_00",
            "s_m_x_aa_privatesecurityhigh_00",
        ],
        loadouts: &[0x17f4_910c, 0xb718_0766],
        health: 2.5,
        accuracy: 65,
        ability: 2,
    },
];

/// Flat and height distance.
pub fn dist(a: Point, b: Point) -> f32 {
    ((a[0] - b[0]).powi(2) + (a[1] - b[1]).powi(2) + (a[2] - b[2]).powi(2)).sqrt()
}
