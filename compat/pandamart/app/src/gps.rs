// Adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use pandamart_ship::{Destination, Point};

/// The same owner must supply both calls. None includes inactive/unavailable.
pub trait WaypointAdapter {
    fn set(&mut self, xyz: [f32; 3]) -> bool;
    fn active_xy(&self) -> Option<Point>;
}
#[derive(Clone, Copy, PartialEq, Debug)]
pub struct Pin {
    key: u32,
    xyz: [f32; 3],
}
impl Pin {
    pub fn key(self) -> u32 {
        self.key
    }
    pub fn xyz(self) -> [f32; 3] {
        self.xyz
    }
    pub fn for_listing(key: u32) -> Option<Self> {
        let i = ROUTES.iter().position(|&(k, _)| k == key)?;
        let xyz = match ROUTES[i].1 {
            Point(xyz) => xyz,
            Door([x, y, z]) => [x, y, z - 0.5],
            Garage([x, y, z], [ix, iy]) => {
                let (dx, dy) = (ix - x, iy - y);
                let n = (dx * dx + dy * dy).sqrt().max(0.01);
                [x - dx / n, y - dy / n, z + 0.5 - 0.5]
            }
        };
        (xyz[2] > -1000. && xyz.iter().all(|v| v.is_finite())).then_some(Self {
            key: 0x5750_0000 + i as u32,
            xyz,
        })
    }
    pub(crate) fn landing(pad: bool) -> Self {
        Self {
            key: 0x504d_4902,
            xyz: if pad {
                [-7656.7, -5644.2, 3.10]
            } else {
                [-7635.04, -5647.56, 1.668]
            },
        }
    }
    pub fn mark(self, adapter: &mut impl WaypointAdapter) -> bool {
        let radius = if self.key == 0x504d_4902 { 15. } else { 5. };
        adapter.set(self.xyz)
            && adapter
                .active_xy()
                .is_some_and(|[x, y]| (x - self.xyz[0]).hypot(y - self.xyz[1]) < radius)
    }
}
/// Straight-line vector to the route end, NOT a navigable leg or road ETA.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Course {
    pub target: Point,
    pub metres: f32,
    /// Degrees counter-clockwise from north, absent at the goal.
    pub heading: Option<f32>,
}
impl Course {
    pub fn to(dest: Destination, from: Point) -> Option<Self> {
        let target = dest.endpoint();
        let (dx, dy) = (target[0] - from[0], target[1] - from[1]);
        let metres = dx.hypot(dy);
        metres.is_finite().then(|| Self {
            target,
            metres,
            heading: (metres > 0.).then(|| (-dx).atan2(dy).to_degrees().rem_euclid(360.)),
        })
    }
}

#[derive(Clone, Copy)]
enum Entrance {
    Point([f32; 3]),
    Door([f32; 3]),
    Garage([f32; 3], Point),
}
use Entrance::*;
// shopwaypoint::attach before group sorting. In this fixed v7 catalogue
// no existing key occupies the WP range (checked across the tree in tests).
#[rustfmt::skip]
const ROUTES:&[(u32,Entrance)]=&[
    (0x03a8_c82a, Garage([-978.27, 1382.35, 5.05], [-978.28, 1376.91])), // Del Rio Boulevard Garage
    (0x1d29_20c4, Garage([1510.8, 2053.22, 5.94], [1507.82, 2057.77])), // Bonita Court Garage
    (0x2579_7657, Garage([1825.42, 1020.52, 4.0], [1819.98, 1020.57])), // Atlantic Court Garage
    (0x3a65_e599, Garage([-3988.59, -3005.88, 5.15], [-3989.62, -3000.59])), // Paradise Garage
    (0x3ce7_6600, Garage([-5449.5, 3593.83, 68.48], [-5442.11, 3595.83])), // Mitchel Auto Center
    (0x4035_403b, Garage([-6836.04, 16.82, 9.45], [-6841.39, 16.05])), // Vela Rota Drive Garage
    (0x4b6d_c92f, Garage([-2919.57, 4216.14, 24.3], [-2926.28, 4212.76])), // Store n' Bolt
    (0x54b8_0379, Garage([-2349.46, -3426.35, 9.65], [-2343.72, -3427.03])), // McClane Garage
    (0x5f52_94a6, Garage([-2326.72, -5702.18, 4.37], [-2325.49, -5705.67])), // Scuttlebutt Drive Garage
    (0x6a1e_2fa5, Garage([-1410.8, -1281.43, 3.39], [-1414.22, -1287.09])), // Southside Storage
    (0x6b73_f22b, Garage([-6626.43, 3654.51, 5.42], [-6628.1, 3659.89])), // Port Gellhorn Station Garage
    (0x7223_969a, Garage([-2681.13, 4032.7, 25.13], [-2685.95, 4030.27])), // Wyatt Motors
    (0x7225_4fb4, Garage([1655.13, 443.26, 3.57], [1660.64, 442.1])), // Thompson Court Garage
    (0x8239_8b06, Garage([1951.15, 862.26, 4.71], [1947.46, 862.53])), // Shore Court Garage
    (0x846a_e545, Point([-1709.16, 2633.99, 14.01])), // Garage (24)
    (0xa5e2_22d4, Garage([-670.73, 1385.55, 3.73], [-673.11, 1382.71])), // Caledonia Boulevard Garage
    (0xba1c_a319, Garage([-1820.44, 442.46, 3.66], [-1825.82, 442.06])), // Domestic Timbers Garage
    (0xbb1c_2bf6, Garage([-343.35, 1709.15, 3.92], [-348.22, 1712.06])), // NE 15th Street Garage
    (0xd113_02f8, Garage([-1406.87, -698.48, 3.71], [-1407.81, -693.08])), // 7th Avenue Garage
    (0xfac1_0001, Point([-4220.5 - 26., 5564. - 15., 108.15])), // Northern Airfield & Hangar
    (0x01c6_75fb, Door([-28.60, -939.30, 10.20])), // Pegassi Penthouse
    (0x16aa_abe0, Door([-5365.56, 3490.00, 66.30])), // Port Gellhorn Motel Room
    (0x242f_09fb, Door([-466.60, 1231.90, 4.30])), // Bayside Apartment
    (0x2bfc_1c7d, Door([-2347.99, -5564.83, 3.06])), // Key Lento House
    (0x398a_64a7, Door([-4590.25, -2926.61, 5.73])), // Watson Bay House
    (0x3bbf_01dd, Door([-2675.45, -6052.9, 3.74])), // Leonida Keys Trailer
    (0x5c9c_70e7, Door([-1050.49, -1049.05, 2.06])), // Vice Seven Condo
    (0x85e7_36e9, Door([-5360.31, 3480.52, 66.30])), // Port Gellhorn Motel Suite
    (0xcb30_8c9e, Door([-2316.04, -5520.29, 6.14])), // Key Lento Beach House
    (0x504d_4801, Door([-1444.20, 2986.36, 15.19])), // RASPUTIN's vacation home
    (0x504d_4802, Door([-1419.24, 2987.90, 14.35])), // East Grace House
    (0x504d_4803, Door([-5352.94, 3467.22, 66.30])), // Gellhorn Motor Lodge
    (0x504d_4804, Door([-1068.10, -1015.84, 2.70])), // Vice Seven Sky Loft
    (0x504d_4805, Door([-7434.42, 667.67, 3.17])), // Star Point House
    (0x504d_4806, Door([-1137.22, 207.24, 5.91])), // Little Cuba Upstairs
    (0x4d4a_6161, Point([-1371.89, 786.62, 4.55])), // Bump & Grind Coffee
    (0xea17_bc53, Point([-1986.52, 197.81, 3.35])), // RON Car Wash - Salton
    (0x58b6_a980, Point([-1220.63, -125.60, 2.20])), // Riverbank Waterside Bar
    (0xd77b_c105, Point([-2245.72, -5276.69, 3.64])), // The Rusty Anchor
    (0x58e5_6bff, Point([-1618.10, 397.96, 3.35])), // Vice Auto Customs
    (0x9d02_47d1, Point([-785.22, 487.56, 3.43])), // The Vault
    (0x23c5_7523, Point([-6361.54, 3588.88, 8.0])), // Delights Cabaret
    (0x9bfe_bfda, Point([-372.50, 1510.60, 2.95])), // Dynamix Fitness
    (0xd48c_5976, Point([-436.56, 1631.85, 4.03])), // 247 - Bayside
    (0xda7a_582f, Point([-372.30, 1557.43, 3.00])), // Electric Boulevard
    (0xed77_b2ec, Point([-1311.53, 2890.51, 11.45])), // Empowered Electronics
    (0x637c_ec4f, Point([-1293.06, -395.30, 3.29])), // Liquor Store
    (0xd72e_7e9f, Point([-1390.30, 2868.32, 11.16])), // Peewees - Belville
    (0x6387_3468, Point([-1303.60, 819.02, 6.60])), // Salon Belle
    (0xe3e0_0000, Point([-3478.90, -4494.40, 3.0])), // Sunrise RV Park Trailer
    (0xe3e0_0010, Point([-1384.50, 7121.50, 32.2])), // Northern Weed Grow
    (0xe3e0_0020, Point([-6500.52, 3558.10, 6.0])), // June Warehouse
    (0xe3e0_0030, Point([-1200.57, 3728.34, 35.43])), // Farm Fix Lab
    (0xe3e0_0040, Point([-5355.67, -3131.72, 4.0])), // Palmer Fishing Dock
    (0xe3e0_0050, Point([-4381.25, -250.50, 13.12])), // Westline Warehouse
    (0xe3e0_0060, Point([-4019.90, 6880.00, 100.40])), // Northwood Sawmill
    (0x504c_00ff, Point([-60.85, 17.16, 1.95])), // Parking lot
];
