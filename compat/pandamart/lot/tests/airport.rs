use pandamart_lot::*;

#[test]
fn only_an_unwanted_owner_on_the_airside_can_decline_a_warning() {
    let runway = [-2554.73, -270.0, 4.68];
    let calm = Police {
        at: runway,
        stars: 0,
        score: 0,
        incident: -1,
        mission: false,
        restricted: true,
        dispatch: WARNING,
    };
    for at in [
        runway,
        [-2554.73, -118.84, 4.32],
        [-2855.0, -1035.0, 4.0],
        [-2056.0, -482.0, 4.0],
    ] {
        assert_eq!(
            Police { at, ..calm }.decline(true),
            Some(Intent::ClearWarning)
        );
    }
    assert_eq!(calm.decline(false), None);
    for other in [
        Police {
            at: [-2110.2, -790.9, 4.4],
            ..calm
        },
        Police {
            at: [-1595.55, -667.36, 3.86],
            ..calm
        },
        Police {
            at: [-2554.0, -270.0, 300.0],
            ..calm
        },
        Police {
            at: [f32::NAN, -200.0, 4.0],
            ..calm
        },
        Police { stars: 1, ..calm },
        Police { score: 1, ..calm },
        Police {
            incident: 0,
            ..calm
        },
        Police {
            mission: true,
            ..calm
        },
        Police {
            restricted: false,
            ..calm
        },
        Police {
            dispatch: 0,
            ..calm
        },
    ] {
        assert_eq!(other.decline(true), None, "{other:?}");
    }
}
