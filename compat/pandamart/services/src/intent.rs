//! Every effect the core wants. The host applies them in order.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::{Entity, Point};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Make {
    Vehicle,
    Ped,
}

#[derive(Clone, Copy, Debug)]
pub enum Prompt {
    /// "Chauffeur", "Destination" or the PandaMed equivalents with metres left.
    Road {
        rescue: bool,
        driving: bool,
        left: f32,
    },
    ChauffeurWaiting(f32),
    HoldToRide(f32),
    ExitVehicleToBoard(f32),
    MeetTruck(f32),
    Evacuating,
    Searching(f32),
    StepAway(f32),
    Landing(f32),
    HoldToBoard(f32),
    Helicopter(f32),
    Cruise {
        rescue: bool,
        returning: bool,
        left: f32,
    },
    LandingSearch(f32),
    /// Metres from the waypoint, the home or (returning) the pickup point.
    LandingFound {
        rescue: bool,
        returning: bool,
        away: f32,
    },
    PressToGetOut,
    Settling,
    /// "Step {ceil} m away from the helipad centre" (the owner called from the H).
    StepOffPad(f32),
    /// "Waiting for the helipad to clear" (the slab is still streaming).
    PadWaiting,
    HoldToShop(f32),
    MeetDealer(f32),
    Counter(crate::View),
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Channel {
    Ride,
    Chauffeur,
    Dealer,
}

#[derive(Clone, Copy, Debug)]
pub enum Intent {
    Request(&'static str),
    Release(&'static str),
    /// `at` is x, y, z and heading in degrees. Answered through `World::spawned(ticket)`.
    Spawn {
        ticket: u64,
        make: Make,
        model: &'static str,
        at: [f32; 4],
    },
    Mission(Entity),
    OnGround(Entity),
    Freeze(Entity, bool),
    Engine(Entity, bool),
    Seat {
        ped: Entity,
        car: Entity,
        seat: i32,
    },
    BlockEvents(Entity, bool),
    Ally(Entity),
    /// Strong vehicle, unburstable tyres, invincible; `false` restores defaults.
    Reinforce(Entity, bool),
    Protect(Entity, bool),
    /// TASK_VEHICLE_DRIVE_TO_COORD with v7's driving style, after releasing any halt.
    Drive {
        driver: Entity,
        car: Entity,
        to: Point,
        speed: f32,
        style: u64,
    },
    Halt {
        driver: Entity,
        car: Entity,
    },
    Handbrake(Entity, bool),
    /// Release a halt, lift the handbrake and start the engine.
    Unstick(Entity),
    ForwardSpeed(Entity, f32),
    /// Move and rotate our own entity (never the player).
    Place {
        entity: Entity,
        pos: Point,
        pitch: f32,
        heading: f32,
    },
    LeaveVehicle(Entity),
    /// Hand the entity back to the game.
    NoLongerNeeded(Entity),
    Delete(Entity),
    RequestCollision(Point),
    Focus(Point),
    ClearFocus,
    SetHealth(Entity, i32),
    EquipMedic(Entity),
    CheckWeapon(Entity),
    /// TASK_COMBAT_PED: the medic, not yet fighting, defends the patient against `target`, a
    /// confirmed attacker of this scan whose head he saw (v7 `cover`). The engine owns the weapon.
    Cover {
        medic: Entity,
        target: Entity,
    },
    RemoveMedic(Entity),
    /// Ask the host to set the patient down at the booked home's exterior door.
    HomeHandoff {
        home: u32,
        door: [f32; 4],
    },
    Dealer(crate::DealerNotice),
    Prompt(Channel, Option<Prompt>),
    Status(&'static str),
}
