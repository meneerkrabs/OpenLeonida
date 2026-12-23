//! shopbribes.rs `clear_price`, `road_price`, the road's time and their settings.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use pandamart_core::{Config, K};

/// Arriving: this flat distance from the marker the road was bought to.
pub const ARRIVED: f32 = 40.0;

/// $5,000 for one star, doubling a star with the default settings. Six stars at most.
pub fn clear_price(stars: i32, cfg: &Config<'_>) -> u32 {
    if stars <= 0 {
        return 0;
    }
    let step = cfg.get(K::CLEAR_STEP_PERCENT) / 100.0;
    (cfg.get(K::CLEAR_FIRST_STAR) * step.powi(stars.min(6) - 1))
        .round()
        .min(1e9) as u32
}

/// The base and a price a metre, rounded, at most the highest price.
pub fn road_price(metres: f32, cfg: &Config<'_>) -> u32 {
    let raw = cfg.get(K::ROAD_BASE) as f32 + cfg.get(K::ROAD_PER_METRE) as f32 * metres.max(0.0);
    let step = cfg.get(K::ROAD_ROUND) as f32;
    (((raw / step).round() * step) as u32).min(cfg.get(K::ROAD_MOST) as u32)
}

/// The road's deadline: a second for each so many metres and a base, capped.
pub fn road_seconds(metres: f32, cfg: &Config<'_>) -> u64 {
    ((metres.max(0.0) / cfg.get(K::ROAD_TIME_SPEED) as f32) as u64)
        .saturating_add(cfg.get(K::ROAD_TIME_SECONDS) as u64)
        .min(cfg.get(K::ROAD_TIME_MOST) as u64 * 60)
}
