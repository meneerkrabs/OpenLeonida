// Adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../../LICENSE-PandaMart-MIT.txt.
use super::*;
impl Shop<'_> {
    pub(super) fn parking(&self, d: &mut Detail, free: bool) {
        d.chip = Chip::Yours;
        d.push(
            &self.live,
            Row::new(LOT, "View parked vehicles", Target::Lot),
        );
        if !self.owns(PARKING_LOT_EXPANSION) {
            let price = if free {
                0
            } else {
                self.cfg.get(PARKING_LOT_EXPANSION) as u32
            };
            d.push(
                &self.live,
                Row::new(
                    LOT - 1,
                    if price == 0 {
                        "Add 50 bays free"
                    } else {
                        "Add 50 bays"
                    },
                    Target::Buy,
                )
                .quote(Some(product(PARKING_LOT_EXPANSION)), price),
            );
        }
    }
    pub(super) fn island(&self, d: &mut Detail, free: bool) -> bool {
        d.chip = Chip::Yours;
        let pad = self.owns(ISLAND_HELIPAD);
        let p = Pin::landing(pad);
        d.push(
            &self.live,
            Row::new(
                p.key(),
                if pad { "Mark helipad" } else { "Mark landing" },
                Target::Gps(p),
            ),
        );
        for (n, name, k) in [
            (3, "Mansion", ISLAND_MANSION),
            (4, "Helipad", ISLAND_HELIPAD),
            (5, "Private dock", ISLAND_DOCK),
            (7, "Roving security", ISLAND_SECURITY),
            (8, "Workout area", ISLAND_GYM),
        ] {
            let target = if self.owns(k) {
                Target::Disabled("Yours")
            } else if n == 8 && self.live.gym_unavailable {
                Target::Disabled("Unavailable")
            } else {
                Target::Buy
            };
            d.push(
                &self.live,
                Row::new(0x504d_4900 + n, name, target).quote(
                    Some(product(k)),
                    if free { 0 } else { self.cfg.get(k) as u32 },
                ),
            );
        }
        if [ISLAND_MANSION, ISLAND_HELIPAD, ISLAND_DOCK, ISLAND_SECURITY]
            .into_iter()
            .all(|k| self.owns(k))
        {
            let target = match self.live.stock_sale {
                None => Target::Disabled("Loading"),
                Some(0) => Target::Disabled("No stock"),
                _ => Target::Ask,
            };
            let mut row = Row::new(0x504d_4906, "Sell all stock (-20%)", target);
            row.price = self.live.stock_sale;
            d.push(&self.live, row);
        }
        self.owns(ISLAND_MANSION) || self.owns(ISLAND_GYM)
    }
    pub(super) fn medical(&self, d: &mut Detail, i: Item, free: bool) {
        if i.count != 0 {
            d.chip = Chip::Yours;
        }
        let homes = HOMES
            .iter()
            .filter_map(|&(id, _, _)| self.item(id).filter(|h| h.count > 0));
        if homes.clone().any(|h| self.live.main_home == Some(h.key)) {
            if i.count == 0 {
                self.buy(d, i, free);
            }
        } else {
            for h in homes {
                d.push(&self.live, Row::new(h.key, view_home(h.key), Target::Open));
            }
        }
    }
    pub(super) fn pets(&self, d: &mut Detail, i: Item, free: bool) {
        let id = i.key & 255;
        if matches!(id, 11 | 20 | 29) {
            d.chip = Chip::State("Unavailable");
            return;
        }
        for &(home, way, upper) in HOMES {
            let Some(h) = self.item(home).filter(|h| h.count > 0) else {
                continue;
            };
            let key = 0x5054_0000 | (way << 8) | id;
            let active = self.live.active_pets.contains(&key);
            let has = active || self.live.installed.contains(&key);
            if !(upper
                || matches!(i.group, Group::Dogs | Group::Cats)
                || home == 0x5c9c_70e7 && has)
            {
                continue;
            }
            let target = if active {
                Target::Disabled("At home")
            } else if has {
                Target::Ask
            } else {
                Target::Buy
            };
            d.push(
                &self.live,
                Row::new(key, h.name, target)
                    .quote(i.product, if free || has { 0 } else { i.price.unwrap() }),
            );
        }
    }
    pub(super) fn manager(&self, d: &mut Detail) {
        let mut add =
            |n: u32, label| d.push(&self.live, Row::new(0x474d_0100 + n, label, Target::Ask));
        match self.live.garage {
            Garage::Busy => {}
            Garage::Reviewing { armed } => {
                add(0, "Keep vehicle");
                if armed {
                    add(4, "Remove permanently");
                }
            }
            mode => {
                add(0, "Refresh parked list");
                if let Garage::Browsing { several } = mode {
                    if several {
                        add(1, "Next vehicle");
                        add(2, "Previous vehicle");
                    }
                    add(3, "Review removal");
                }
            }
        }
        d.chip = Chip::NoCharge;
    }
    pub(super) fn service(&self, d: &mut Detail) {
        d.chip = Chip::NoCharge;
        let label = match d.key {
            0x504d_444c if self.live.dealer_active => "Dismiss dealer",
            k if Some(k) == self.live.ride => "Cancel ride",
            _ if self.live.ride.is_some() => return,
            0x504d_444c => "Call dealer",
            0x5254_0002 => "Call helicopter",
            _ => "Call chauffeur",
        };
        d.push(&self.live, Row::new(d.key, label, Target::Ask));
    }
    pub(super) fn guards(&self, d: &mut Detail, i: Item) {
        let n = self.live.guards.iter().filter(|&&b| b).count();
        if i.key == 0x4247_00ff {
            if n == 0 {
                d.chip = Chip::Count(0, 3);
                return;
            }
            d.chip = Chip::NoCharge;
            d.push(
                &self.live,
                Row::new(
                    i.key,
                    if self.live.waiting {
                        "Follow me"
                    } else {
                        "Wait here"
                    },
                    Target::Ask,
                ),
            );
            for (slot, label) in ["Dismiss guard 1", "Dismiss guard 2", "Dismiss guard 3"]
                .into_iter()
                .enumerate()
            {
                if self.live.guards[slot] {
                    d.push(
                        &self.live,
                        Row::new(0x4247_0100 + slot as u32, label, Target::Ask),
                    );
                }
            }
        } else {
            let label = [
                "Hire a doorman",
                "Hire a security detail",
                "Hire a private contractor",
            ][(i.key - 0x4247_0001) as usize];
            let price = i.price.unwrap();
            d.chip = Chip::Dollars(price);
            d.push(
                &self.live,
                Row::new(
                    i.key,
                    label,
                    if n == 3 {
                        Target::Disabled("3 of 3 hired")
                    } else {
                        Target::Ask
                    },
                )
                .quote(i.product, price),
            );
        }
    }
    pub(super) fn police(&self, d: &mut Detail) {
        let p = self.live.police;
        let stars = p.stars.clamp(1, 6);
        let clear = (self.cfg.get(CLEAR_FIRST_STAR)
            * (self.cfg.get(CLEAR_STEP_PERCENT) / 100.).powi(i32::from(stars) - 1))
        .round()
        .min(1e9) as u32;
        let (price, reason) = match d.key {
            0x4252_0001 => (
                Some(clear),
                if p.stars == 0 {
                    Some("Not wanted")
                } else {
                    None
                },
            ),
            0x4252_0002 => (
                Some(self.cfg.get(LOOK_PRICE) as u32),
                if p.looking_away {
                    Some("Active")
                } else if p.stars > 0 {
                    Some("Wanted")
                } else if p.road_active {
                    Some("Not now")
                } else {
                    None
                },
            ),
            _ => match p.marker_metres.filter(|m| m.is_finite()) {
                _ if p.road_active => (None, Some("Active")),
                None => (None, Some("No marker")),
                Some(m) if m < self.cfg.get(ROAD_MIN_METRES) as f32 => (None, Some("Too close")),
                Some(m) => {
                    let raw =
                        self.cfg.get(ROAD_BASE) as f32 + m * self.cfg.get(ROAD_PER_METRE) as f32;
                    let step = self.cfg.get(ROAD_ROUND) as f32;
                    let price =
                        (((raw / step).round() * step) as u32).min(self.cfg.get(ROAD_MOST) as u32);
                    (
                        Some(price),
                        if p.stars > 0 {
                            Some("Wanted")
                        } else if p.looking_away {
                            Some("Not now")
                        } else {
                            None
                        },
                    )
                }
            },
        };
        let reason = reason.or(p.mission.then_some("Not now"));
        d.chip = price.map_or(Chip::Checkout, Chip::Dollars);
        let mut row = Row::new(
            d.key,
            if reason.is_some() { d.name } else { "Pay" },
            reason.map_or(Target::Ask, Target::Disabled),
        );
        row.price = price;
        d.push(&self.live, row);
    }
    pub(super) fn empire(&self, d: &mut Detail, i: Item, free: bool) {
        if i.key == 0xe3e0_fff0 {
            d.chip = Chip::Count(
                self.list(Group::Empire, false)
                    .filter(|i| i.count > 0)
                    .count(),
                7,
            );
            if self.live.owed > 0 {
                d.push(
                    &self.live,
                    Row::new(i.key, "Collect", Target::Ask).quote(None, self.live.owed),
                );
            }
            return;
        }
        if i.count > 0 {
            d.chip = Chip::Yours;
        } else if self.business {
            self.buy(d, i, free);
        } else {
            d.push(
                &self.live,
                Row::new(
                    i.key,
                    "For sale to business owners",
                    Target::Disabled("Locked"),
                ),
            );
        }
        let op = ((i.key >> 4) & 0xfff) as usize;
        for (j, (name, percent)) in [
            ("Fill supplies", None),
            ("Equipment", Some(EQUIPMENT_PRICE_PERCENT)),
            ("Staff", Some(STAFF_PRICE_PERCENT)),
            ("Security", Some(SECURITY_PRICE_PERCENT)),
        ]
        .into_iter()
        .enumerate()
        {
            let k = i.key + 1 + j as u32;
            let mut r = Row::new(k, name, Target::Ask);
            if i.count == 0 {
                r.target = Target::Disabled("After buying");
            } else if let Some(percent) = percent {
                if self.live.installed.contains(&k) {
                    r.target = Target::Disabled("Bought");
                } else {
                    r.price = Some(
                        (i.price.unwrap() as f64 * (self.cfg.get(percent) / 100.)).round() as u32,
                    );
                }
            } else {
                let (cap, cost, bulk, room) = SUPPLIES[op];
                let mut cap = self.cfg.get(cap) as f32;
                if self.live.installed.contains(&(i.key + 3)) {
                    cap *= (self.cfg.get(STAFF_ROOM_PERCENT) / 100.) as f32;
                }
                if self.owns(room) {
                    cap *= (100. + self.cfg.get(STOCKROOM_PERCENT) as f32) / 100.;
                }
                let need = (cap as u32).saturating_sub(self.live.supplies[op]);
                let mut unit = self.cfg.get(cost) as u64;
                if self.owns(bulk) {
                    unit = unit * (100 - self.cfg.get(BULK_DISCOUNT_PERCENT) as u64) / 100;
                }
                if need == 0 {
                    r.target = Target::Disabled("Full");
                } else if let Ok(price) = u32::try_from(u64::from(need) * unit) {
                    r.price = Some(price);
                } else {
                    r.target = Target::Disabled("Unavailable");
                }
            }
            d.push(&self.live, r);
        }
    }
}
#[rustfmt::skip]
const SUPPLIES:[(K,K,K,K);7]=[
 (OP_TRAILER_SUPPLY_CAP,OP_TRAILER_SUPPLY_COST,UP_TRAILER_BULK,UP_TRAILER_STOCKROOM),
 (OP_GROW_SUPPLY_CAP,OP_GROW_SUPPLY_COST,UP_GROW_BULK,UP_GROW_STOCKROOM),
 (OP_WAREHOUSE_SUPPLY_CAP,OP_WAREHOUSE_SUPPLY_COST,UP_WAREHOUSE_BULK,UP_WAREHOUSE_STOCKROOM),
 (OP_LAB_SUPPLY_CAP,OP_LAB_SUPPLY_COST,UP_LAB_BULK,UP_LAB_STOCKROOM),
 (OP_DOCK_SUPPLY_CAP,OP_DOCK_SUPPLY_COST,UP_DOCK_BULK,UP_DOCK_STOCKROOM),
 (OP_WESTLINE_SUPPLY_CAP,OP_WESTLINE_SUPPLY_COST,UP_WESTLINE_BULK,UP_WESTLINE_STOCKROOM),
 (OP_NORTHWOOD_SUPPLY_CAP,OP_NORTHWOOD_SUPPLY_COST,UP_NORTHWOOD_BULK,UP_NORTHWOOD_STOCKROOM),
];
fn view_home(key: u32) -> &'static str {
    match key {
        0x01c6_75fb => "View Pegassi Penthouse",
        0x16aa_abe0 => "View Port Gellhorn Motel Room",
        0x242f_09fb => "View Bayside Apartment",
        0x2bfc_1c7d => "View Key Lento House",
        0x398a_64a7 => "View Watson Bay House",
        0x3bbf_01dd => "View Leonida Keys Trailer",
        0x5c9c_70e7 => "View Vice Seven Condo",
        0x85e7_36e9 => "View Port Gellhorn Motel Suite",
        0xcb30_8c9e => "View Key Lento Beach House",
        0x504d_4801 => "View RASPUTIN's vacation home",
        0x504d_4802 => "View East Grace House",
        0x504d_4803 => "View Gellhorn Motor Lodge",
        0x504d_4804 => "View Vice Seven Sky Loft",
        0x504d_4805 => "View Star Point House",
        0x504d_4806 => "View Little Cuba Upstairs",
        _ => "View home",
    }
}
