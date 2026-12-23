use crate::Error;
use pandamart_core::{Catalog, Config, K, Vehicle};
use std::sync::LazyLock;

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Quote {
    pub name: &'static str,
    pub spec: u32,
    pub model: u64,
    pub price: u32,
    pub aircraft: bool,
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum TitlePrice {
    Cash(u32),
    GreenSportsCar,
    Unsold,
}

pub type PriceReader<'a> = dyn Fn(u32) -> Option<TitlePrice> + 'a;

// v7 shopphone::class_of. Aircraft are priced here, never admitted to a road garage.
const HELIS: &[&str] = &[
    "buzzard",
    "cargobob",
    "maverick",
    "polmav",
    "seasparrow",
    "supervolito",
    "swift",
    "valkyrie",
    "volatus",
];
const PLANES: &[&str] = &[
    "dodo", "duster", "jet", "lazer", "mammatus", "nimbus", "shamal",
];
const SERVICE: &[&str] = &[
    "airbus",
    "airtug",
    "ambulance",
    "benson",
    "biff",
    "boxville",
    "bulldozer",
    "burrito",
    "caddy",
    "coach",
    "dump",
    "firetruk",
    "forklift",
    "hauler",
    "journey",
    "mule",
    "packer",
    "rhino",
    "riot",
    "ripley",
    "rubble",
    "rumpo",
    "speedo",
    "stockade",
    "tiptruck",
    "towtruck",
    "youga2",
];
static CATALOG: LazyLock<Catalog<'static>> = LazyLock::new(Catalog::bundled);

pub(crate) fn vehicle(name: &str) -> Result<Vehicle<'static>, Error> {
    CATALOG
        .vehicles()
        .iter()
        .find(|row| row.name.eq_ignore_ascii_case(name))
        .copied()
        .ok_or(Error::Unknown)
}
pub(crate) fn aircraft(name: &str) -> bool {
    HELIS.contains(&name) || PLANES.contains(&name)
}

/// The public page doesn't identify the green car. Never assign its price by colour or guess a spec.
pub fn quote(cfg: &Config<'_>, name: &str, title: &PriceReader<'_>) -> Result<Quote, Error> {
    let Vehicle { id: spec, name } = vehicle(name)?;
    let aircraft = aircraft(name);
    let unsold = cfg.get(K::UNSOLD_VEHICLE) as u32;
    let price = if let Some(price) = cfg.vehicle_price(spec) {
        price
    } else if matches!(name, "yakuruna" | "dibnah" | "submersible") {
        cfg.price(name).ok_or(Error::NoPrice)?
    } else if aircraft || SERVICE.contains(&name) {
        unsold
    } else {
        match title(spec) {
            Some(TitlePrice::Cash(amount)) if amount <= pandamart_wallet::LIMIT => amount,
            Some(TitlePrice::GreenSportsCar) => 34_750,
            Some(TitlePrice::Unsold) => unsold,
            _ => return Err(Error::NoPrice),
        }
    };
    Ok(Quote {
        name,
        spec,
        price,
        aircraft,
        model: model_key(name),
    })
}

// Adapted from v7 shoprooms.rs (Leering, MIT).
/// MurmurHash3_x64_128 (Austin Appleby, public domain), seed 0: the low 64
/// bits, the title's model key of a (lower-cased) name. Written here from
/// the algorithm; checked against keys the game uses (prop_am_tv_04a
/// 0x5e8929157760868e). Shared with the yacht, home and business crates,
/// which match pool models and name crew and prop models.
pub fn model_key(text: &str) -> u64 {
    const C1: u64 = 0x87c3_7b91_1142_53d5;
    const C2: u64 = 0x4cf5_ad43_2745_937f;
    fn fmix(mut k: u64) -> u64 {
        k ^= k >> 33;
        k = k.wrapping_mul(0xff51_afd7_ed55_8ccd);
        k ^= k >> 33;
        k = k.wrapping_mul(0xc4ce_b9fe_1a85_ec53);
        k ^ (k >> 33)
    }
    let d = text.as_bytes();
    let (mut h1, mut h2) = (0u64, 0u64);
    let blocks = d.len() / 16;
    let word = |b: &[u8]| b.iter().rev().fold(0u64, |a, &x| a << 8 | u64::from(x));
    for i in 0..blocks {
        let k1 = word(&d[i * 16..i * 16 + 8])
            .wrapping_mul(C1)
            .rotate_left(31)
            .wrapping_mul(C2);
        h1 ^= k1;
        h1 = h1
            .rotate_left(27)
            .wrapping_add(h2)
            .wrapping_mul(5)
            .wrapping_add(0x52dc_e729);
        let k2 = word(&d[i * 16 + 8..i * 16 + 16])
            .wrapping_mul(C2)
            .rotate_left(33)
            .wrapping_mul(C1);
        h2 ^= k2;
        h2 = h2
            .rotate_left(31)
            .wrapping_add(h1)
            .wrapping_mul(5)
            .wrapping_add(0x3849_5ab5);
    }
    let tail = &d[blocks * 16..];
    if tail.len() > 8 {
        h2 ^= word(&tail[8..])
            .wrapping_mul(C2)
            .rotate_left(33)
            .wrapping_mul(C1);
    }
    if !tail.is_empty() {
        h1 ^= word(&tail[..tail.len().min(8)])
            .wrapping_mul(C1)
            .rotate_left(31)
            .wrapping_mul(C2);
    }
    h1 ^= d.len() as u64;
    h2 ^= d.len() as u64;
    h1 = h1.wrapping_add(h2);
    h2 = h2.wrapping_add(h1);
    h1 = fmix(h1);
    h2 = fmix(h2);
    h1.wrapping_add(h2)
}
