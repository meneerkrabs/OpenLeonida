mod common;
use common::lines;
use pandamart_core::{Catalog, Config, K};
use pandamart_homes::life::{self, Life, Pressed};
use pandamart_homes::way::PENTHOUSE;
use pandamart_living::Intent;
use pandamart_living::fitness::*;

const LUCIA: u32 = 0xD058_819F;
const JASON: u32 = 0x072B_3FF4;
const DAY: i64 = 86_400;

fn sight(player: u32, epoch: i64, rank: i32) -> Sight {
    Sight {
        player,
        epoch,
        rank,
        paired: rank,
    }
}

#[test]
fn one_rank_delta_an_in_game_day_per_character() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let mut f = Fitness::default();
    let mut out = Vec::new();
    let r = f.train(&cfg, sight(JASON, 10 * DAY, 40), &mut out);
    assert_eq!(r, Some(Outcome::Rose { from: 40, to: 42 }));
    let set = |index, value| Intent::SetCharStat {
        character: 0x257E_5BAC,
        index,
        value,
    };
    let stat = |kind| Intent::SetStat {
        id: stat_id(kind, STAMINA_ITEM, 0x2535_0E5C),
        value: 42,
    };
    assert_eq!(
        out,
        [set(1, 42), set(31, 42), stat(KINDS[0]), stat(KINDS[1])]
    );

    // The same day, to its last second.
    out.clear();
    let again = f.train(&cfg, sight(JASON, 11 * DAY - 1, 42), &mut out);
    assert_eq!(again, Some(Outcome::AlreadyToday));
    assert!(out.is_empty());
    // Character switch: Lucia has her own day.
    let lucia = f.train(&cfg, sight(LUCIA, 10 * DAY, 7), &mut out);
    assert_eq!(lucia, Some(Outcome::Rose { from: 7, to: 9 }));
    assert!(out.contains(&Intent::SetCharStat {
        character: 0x2FE5_AF54,
        index: 1,
        value: 9
    }));
    // Day rollover.
    out.clear();
    let next = f.train(&cfg, sight(JASON, 11 * DAY, 42), &mut out);
    assert_eq!(next, Some(Outcome::Rose { from: 42, to: 44 }));
}

#[test]
fn paired_statistic_cap_and_refusals() {
    let catalog = Catalog::bundled();
    let mut cfg = Config::new(&catalog);
    cfg.parse("[home_life]\nworkout_stamina_gain = 20\n", &mut |_| {});
    assert_eq!(cfg.get(K::STAMINA_GAIN), 20.0);
    let mut f = Fitness::default();
    let mut out = Vec::new();
    let apart = Sight {
        paired: 50,
        ..sight(JASON, DAY, 90)
    };
    assert_eq!(
        f.train(&cfg, apart, &mut out),
        Some(Outcome::Rose { from: 90, to: 100 })
    );
    assert!(
        !out.iter()
            .any(|i| matches!(i, Intent::SetCharStat { index: 31, .. }))
    );
    out.clear();
    let full = f.train(&cfg, sight(LUCIA, DAY, 100), &mut out);
    assert_eq!(full, Some(Outcome::Highest));
    assert_eq!(f.train(&cfg, sight(LUCIA, DAY, -1), &mut out), None);
    assert_eq!(f.train(&cfg, sight(LUCIA, DAY, 101), &mut out), None);
    assert_eq!(f.train(&cfg, sight(1, DAY, 10), &mut out), None);
    assert!(out.is_empty());
    // An unknown clock still trains and records no day.
    let before = f.save_lines();
    for _ in 0..2 {
        assert!(matches!(
            f.train(&cfg, sight(LUCIA, 0, 10), &mut out),
            Some(Outcome::Rose { .. })
        ));
    }
    assert_eq!(f.save_lines(), before);
}

#[test]
fn save_lines_round_trip() {
    let mut f = Fitness::default();
    let saved = lines("t 257e5bac 18140\nt 2fe5af54 18139");
    f.restore(&lines(
        "x 1 2\nt zz 1\nt 1\nt 257e5bac 18140\nt 2fe5af54 18139",
    ));
    assert_eq!(f.save_lines(), saved);
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let r = f.train(&cfg, sight(JASON, 18140 * DAY, 5), &mut Vec::new());
    assert_eq!(r, Some(Outcome::AlreadyToday));
    f.restore(&[]);
    assert!(f.save_lines().is_empty());
}

#[test]
fn a_work_out_in_the_homes_core_asks_for_the_gain() {
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let mut life_core = Life::default();
    let mut wallet = pandamart_wallet::Wallet::new(1);
    let mut out = Vec::new();
    let sight = life::Sight {
        pos: [0.73, -965.49, 183.34],
        home: Some(PENTHOUSE),
        ..life::Sight::default()
    };
    let frame = pandamart_vehicles::Frame {
        owner: pandamart_vehicles::Owner {
            profile: 1,
            generation: 1,
            actor: common::ME,
            inventory: 0xc000_0001,
        },
        ms: 1000,
    };
    let y = Pressed { home: true };
    life_core.tick(frame, &cfg, &sight, y, &mut wallet, &mut out);
    assert!(out.contains(&pandamart_homes::Intent::Train));
}
