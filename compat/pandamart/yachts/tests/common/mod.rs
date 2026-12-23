#![allow(dead_code)]

use pandamart_wallet::{Funds, Wallet};
use pandamart_yachts::*;

pub const OWNER: Owner = Owner {
    profile: 77,
    generation: 1,
    actor: [7, 9],
    inventory: 0xc000_0001,
};
pub const ID: Guid = [0x8000_0000, 0, 11, 17];

pub fn at(ms: u64) -> Frame {
    Frame { owner: OWNER, ms }
}

pub fn funded(cash: u32) -> Wallet {
    Wallet::funded(77, Funds { cash, buckme: 0 }).unwrap()
}

/// A save's state lines.
pub fn lines(text: &str) -> Vec<String> {
    text.lines().map(str::to_owned).collect()
}
