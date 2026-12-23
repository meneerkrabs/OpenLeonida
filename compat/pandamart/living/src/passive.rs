//! A pet is a stationary, non-contact actor (shopetpassive.rs). Only the one animal made by
//! this home is changed, never a relationship between whole groups.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::{Entity, Intent, joaat};

pub const PLAYER_ALLY: u32 = joaat("rel_player_ally");

/// The host's readings of one pet's handle.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Reading {
    pub exists: bool,
    pub model: u64,
    pub is_player: bool,
    /// GET_PED_RELATIONSHIP_GROUP_HASH.
    pub group: u32,
    pub events_blocked: bool,
    pub collision_disabled: bool,
    /// IS_PED_IN_COMBAT against the player, and against anyone.
    pub owner_combat: bool,
    pub combat: bool,
    pub interior: u32,
    pub at: crate::Point,
}

impl Reading {
    /// The handle is still this animal: a stale handle never changes another actor.
    pub fn live(&self, model: u64) -> bool {
        model != 0 && self.exists && self.model == model && !self.is_player
    }

    pub fn calm(&self) -> bool {
        self.group == PLAYER_ALLY
            && self.events_blocked
            && self.collision_disabled
            && !self.owner_combat
            && !self.combat
    }
}

/// The protections, in v7 order.
pub fn protect(pet: Entity, out: &mut Vec<Intent>) {
    out.extend([
        Intent::MissionEntity(pet),
        Intent::BlockEvents(pet),
        Intent::SetRelation(pet, PLAYER_ALLY),
        Intent::NoFight(pet),
        Intent::Invincible(pet),
        Intent::Freeze(pet),
        Intent::Collision {
            entity: pet,
            on: false,
        },
        Intent::KeepTask(pet),
        Intent::StandStill(pet),
    ]);
}
