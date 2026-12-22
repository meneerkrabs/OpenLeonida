// Adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use pandamart_app::*;
use pandamart_ship::Destination::*;

#[derive(Default)]
struct Gps {
    marks: usize,
    read: Option<[f32; 2]>,
    refused: bool,
}
impl WaypointAdapter for Gps {
    fn set(&mut self, _: [f32; 3]) -> bool {
        self.marks += 1;
        !self.refused
    }
    fn active_xy(&self) -> Option<[f32; 2]> {
        self.read
    }
}
#[test]
fn only_confirmed_entrances_and_active_near_readbacks() {
    for key in [
        0,
        0x1d28_5cdb,
        0x3bb3_ec12,
        0x504d_4901,
        0xe3e0_fff0,
        0xe3e0_0001,
        0x504d_434f,
        0x4352_5553,
    ] {
        assert_eq!(Pin::for_listing(key), None);
    }
    let p = Pin::for_listing(0x01c6_75fb).unwrap();
    assert_eq!(p.xyz(), [-28.60, -939.30, 9.70]);
    assert_eq!(
        Pin::for_listing(0x23c5_7523).unwrap().xyz(),
        [-6361.54, 3588.88, 8.]
    );
    assert_eq!(
        Pin::for_listing(0xfac1_0001).unwrap().xyz(),
        [-4246.5, 5549., 108.15]
    );
    let mut gps = Gps::default();
    for (read, ok) in [
        (None, false),
        (Some([f32::NAN, 0.]), false),
        (Some([-23.60, -939.30]), false),
        (Some([-24., -939.30]), true),
    ] {
        gps.read = read;
        assert_eq!(p.mark(&mut gps), ok);
    }
    gps.refused = true;
    assert!(!p.mark(&mut gps));
    assert_eq!(gps.marks, 5);
}
#[test]
fn six_captain_courses_are_not_property_pins() {
    for (dest, end) in [
        (South, [1500., -2600.]),
        (OpenSea, [2600., -3300.]),
        (East, [2400., -1800.]),
        (Dalton, [-400., -3050.]),
        (Keys, [-2050., -5900.]),
        (Harbour, [150., -100.]),
    ] {
        let [x, y] = end;
        for (from, heading) in [
            ([x, y - 100.], 0.),
            ([x + 100., y], 90.),
            ([x, y + 100.], 180.),
            ([x - 100., y], 270.),
        ] {
            let c = Course::to(dest, from).unwrap();
            assert_eq!(c.target, end);
            assert_eq!(c.metres, 100.);
            assert_eq!(c.heading, Some(heading));
        }
        assert_eq!(Course::to(dest, end).unwrap().heading, None);
        assert!(Course::to(dest, [f32::INFINITY, 0.]).is_none());
    }
}
#[test]
fn island_landing_is_owned_and_read_back_with_its_own_radius() {
    use pandamart_core::{Catalog, Config};
    use pandamart_wallet::{Prices, Wallet};
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let mut w = Wallet::new(1);
    for (name, label, xyz) in [
        (
            "private_island",
            "Mark landing",
            [-7635.04, -5647.56, 1.668],
        ),
        ("island_helipad", "Mark helipad", [-7656.7, -5644.2, 3.10]),
    ] {
        w.buy(&cfg, name, Prices::Free, 1).unwrap();
        let s = Shop::new(&cfg, &w, Live::default());
        let d = s.detail(0x504d_4901, false).unwrap();
        let row = d.buttons()[0];
        assert_eq!(row.label, label);
        let Target::Gps(pin) = row.target else {
            panic!("not a waypoint")
        };
        assert_eq!(pin.xyz(), xyz);
        let mut gps = Gps {
            read: Some([xyz[0] + 15., xyz[1]]),
            ..Default::default()
        };
        assert!(!pin.mark(&mut gps));
        gps.read = Some([xyz[0] + 14., xyz[1]]);
        assert!(pin.mark(&mut gps));
    }
}
