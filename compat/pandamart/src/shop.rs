use crate::{Config, config::SHOP_SLOTS};

/// Test inventory only. Prices cannot change during a session.
pub struct Shop<'a> {
    prices: &'a Config<'a>,
    balance: u32,
    owned: [bool; SHOP_SLOTS],
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum ShopError {
    BadCommand,
    UnknownItem,
    AlreadyOwned,
    NotOwned,
    InsufficientFunds,
    BalanceOverflow,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Receipt {
    pub price: u32,
    pub balance: u32,
    pub owned: bool,
}

impl<'a> Shop<'a> {
    pub fn new(prices: &'a Config<'a>, balance: u32) -> Self {
        Self {
            prices,
            balance,
            owned: [false; SHOP_SLOTS],
        }
    }

    pub fn balance(&self) -> u32 {
        self.balance
    }

    /// A quote is read-only. Buy one order or sell it back for the paid price.
    pub fn execute(&mut self, line: &str) -> Result<Receipt, ShopError> {
        use ShopError::*;
        let mut words = line.split_whitespace();
        let (Some(action), Some(name), None) = (words.next(), words.next(), words.next()) else {
            return Err(BadCommand);
        };
        let (slot, price) = self.prices.quote(name).ok_or(UnknownItem)?;
        let owned = &mut self.owned[slot];
        match action {
            "price" => (),
            "buy" if *owned => return Err(AlreadyOwned),
            "buy" => {
                self.balance = self.balance.checked_sub(price).ok_or(InsufficientFunds)?;
                *owned = true;
            }
            "sell" if !*owned => return Err(NotOwned),
            "sell" => {
                self.balance = self.balance.checked_add(price).ok_or(BalanceOverflow)?;
                *owned = false;
            }
            _ => return Err(BadCommand),
        }
        Ok(Receipt {
            price,
            balance: self.balance,
            owned: *owned,
        })
    }
}
