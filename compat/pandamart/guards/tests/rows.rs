//! The phone rows' data: v7's tier texts, the model keys it measured, the wages line.
mod common;
use common::*;
use pandamart_guards::*;

#[test]
fn tier_texts_are_v7s_and_follow_its_style() {
    assert_eq!(
        TIERS.map(|t| t.weapon),
        ["pistol", "submachine gun", "carbine rifle"]
    );
    for t in &TIERS {
        assert!(t.about.to_lowercase().contains(t.weapon), "{}", t.name);
        assert!(
            !t.about.contains('!') && !t.about.to_lowercase().contains("please"),
            "{}",
            t.name
        );
    }
    assert_eq!(
        SUMMARY_TEXT,
        "Your people on the payroll. Tell them to wait here or to follow you, or dismiss one. Their wages are taken from your money at midnight, game time."
    );
}

#[test]
fn the_duty_words_are_v7s() {
    assert_eq!(Duty::With.line(), "with you");
    assert_eq!(Duty::Waiting.line(), "waiting where you left him");
    assert_eq!(Duty::Coming.line(), "on his way");
    assert_eq!(
        Duty::OffForMission.line(),
        "off duty until the mission ends"
    );
    assert_eq!(Duty::WaitingOutside.line(), "waiting outside");
    assert_eq!(Duty::WaitingAshore.line(), "waiting ashore");
}

/// v7's own check: the model keys of vise's ped catalogue (MurmurHash3, low 64 bits).
#[test]
fn model_keys_match_v7s_catalogue() {
    for (name, key) in [
        ("s_m_x_aa_bouncerlow_00", 0x3b0b_6383_38d4_0714u64),
        ("s_m_m_aa_bouncerhigh_00", 0xf634_49a8_e51d_b6a3),
        ("cs_delights_bouncer", 0x96d9_2d9f_2d39_d637),
        ("s_m_x_privatesecuritybodyguard_00", 0x4c52_6f3b_ba2d_8444),
        ("s_m_x_aa_privatesecurityhigh_00", 0x416b_e529_f932_4d33),
        ("s_m_x_aa_securityguard_00", 0x0f02_0235_cf8c_75c3),
        ("s_m_x_aa_privatesecurityhighend_00", 0x338c_29cb_996d_7d58),
        ("s_m_x_di_privatesecurity_00", 0xb665_2b39_f971_b7f6),
    ] {
        assert_eq!(pandamart_vehicles::model_key(name), key, "{name}");
    }
    for (t, tier) in TIERS.iter().enumerate() {
        assert!(!tier.models.is_empty() && !tier.loadouts.is_empty(), "{t}");
    }
}

#[test]
fn the_wages_line_is_one_days_wages_of_the_roster() {
    let mut r = rig(200_000);
    for t in [0, 2, 1] {
        r.hire(t).unwrap();
    }
    assert_eq!(daily(&r.guards.hired(), &r.cfg), 250 + 750 + 2_500);
    assert_eq!(daily(&[None; CAP], &r.cfg), 0);
}
