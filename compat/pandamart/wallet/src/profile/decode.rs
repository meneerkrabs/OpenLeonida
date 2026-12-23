//! Parse into private candidates, including the unselected snapshots. Never
//! publish a valid prefix of a damaged file or use the latest INI as a receipt.
use super::{KEEP, Loaded, MAX_BYTES, checksum, total};
use crate::{Funds, Key, Kind, LIMIT, LOG, ORDERS, Offer, Order, Transaction, Wallet};
use pandamart_core::{Catalog, Config};
use std::{
    io::{self, ErrorKind},
    str::{FromStr, SplitAsciiWhitespace},
};

pub(super) fn read(
    text: &str,
    profile: u64,
    observed: Option<u64>,
) -> io::Result<(Wallet, Loaded)> {
    let bad = ErrorKind::InvalidData;
    if text.len() as u64 > MAX_BYTES {
        return Err(bad.into());
    }
    let (header, body) = text.split_once('\n').ok_or(bad)?;
    let (version, sum) = header.split_once(' ').ok_or(bad)?;
    if version != "PMW1" {
        return Err(ErrorKind::Unsupported.into());
    }
    if u32::from_str_radix(sum, 16).ok() != Some(checksum(body)) {
        return Err(bad.into());
    }
    let (id, states) = body.split_once('\n').ok_or(bad)?;
    if id.parse::<u64>().ok() != Some(profile) {
        return Err(ErrorKind::InvalidInput.into());
    }
    let catalog = Catalog::bundled();
    let cfg = Config::new(&catalog);
    let mut input = Input(states.split_ascii_whitespace());
    let mut wallet = input.state(profile, &cfg).ok_or(bad)?;
    let mut source = if observed.is_none_or(|v| total(wallet.funds) == v) {
        Loaded::Current
    } else {
        Loaded::Unmatched
    };
    let mut totals = vec![total(wallet.funds)];
    while input.0.clone().next().is_some() {
        if totals.len() > KEEP {
            return Err(bad.into());
        }
        let earlier = input.state(profile, &cfg).ok_or(bad)?;
        let cash = total(earlier.funds);
        if totals.contains(&cash) {
            return Err(bad.into());
        }
        totals.push(cash);
        if observed == Some(cash) {
            wallet = earlier;
            source = Loaded::Earlier;
        }
    }
    Ok((wallet, source))
}

struct Input<'a>(SplitAsciiWhitespace<'a>);
impl Input<'_> {
    fn expect(&mut self, tag: &str) -> Option<()> {
        (self.0.next()? == tag).then_some(())
    }
    fn number<T: FromStr>(&mut self) -> Option<T> {
        self.0.next()?.parse().ok()
    }
    fn funds(&mut self) -> Option<Funds> {
        Funds {
            cash: self.number()?,
            buckme: self.number()?,
        }
        .checked()
        .ok()
    }
    fn key(&mut self, cfg: &Config<'_>) -> Option<Key> {
        let name = self.0.next()?;
        cfg.price(name)?;
        Key::parse(name).ok()
    }

    fn state(&mut self, profile: u64, cfg: &Config<'_>) -> Option<Wallet> {
        self.expect("state")?;
        let mut wallet = Wallet::funded(profile, self.funds()?).ok()?;
        let orders: usize = self.number()?;
        let entries: usize = self.number()?;
        if orders > ORDERS || entries > LOG {
            return None;
        }
        for _ in 0..orders {
            self.expect("order")?;
            let key = self.key(cfg)?;
            if wallet.availability(key).ok()? == Offer::Owned {
                return None;
            }
            let paid = self.funds()?;
            let last = self.number()?;
            let unpaid = self.number()?;
            let business = key.setting().is_some_and(|s| s.section == "businesses");
            if total(paid) > u64::from(LIMIT)
                || (!business && (last != 0 || unpaid != 0))
                || (last == 0 && unpaid != 0)
            {
                return None;
            }
            wallet.orders.push(Order {
                key,
                paid,
                last,
                unpaid,
            });
        }
        for _ in 0..entries {
            let tx = self.transaction(cfg)?;
            if let Some(prev) = wallet.log.back() {
                if prev.number.checked_add(1)? != tx.number || prev.after != tx.before {
                    return None;
                }
            } else if tx.number == 0 || (entries < LOG && tx.number != 1) {
                return None;
            }
            wallet.log.push_back(tx);
        }
        check_receipts(&wallet)?;
        match wallet.log.back() {
            Some(t) if t.after != wallet.funds || t.number < orders as u64 => None,
            None if orders != 0 => None,
            _ => Some(wallet),
        }
    }

    fn transaction(&mut self, cfg: &Config<'_>) -> Option<Transaction> {
        self.expect("tx")?;
        let number = self.number()?;
        let kind = match self.0.next()? {
            "buy" => Kind::Buy(self.key(cfg)?),
            "sell" => Kind::Sell(self.key(cfg)?),
            "retire" => Kind::Retire(self.key(cfg)?, self.number()?, self.funds()?),
            "charge" => Kind::Charge(self.key(cfg)?),
            "withdraw" => Kind::Withdraw(self.number()?),
            "deposit" => {
                self.expect("-")?;
                Kind::Deposit
            }
            "payday" => {
                self.expect("-")?;
                Kind::Payday
            }
            "income" => {
                self.expect("-")?;
                Kind::Income
            }
            _ => return None,
        };
        let before = self.funds()?;
        let after = self.funds()?;
        let valid = match kind {
            Kind::Deposit | Kind::Payday => {
                before.cash == after.cash && before.buckme > 0 && before.buckme < after.buckme
            }
            Kind::Income => {
                if before.buckme > 0 {
                    before.cash == after.cash && before.buckme < after.buckme
                } else {
                    after.buckme == 0 && before.cash < after.cash
                }
            }
            Kind::Buy(_) | Kind::Charge(_) => {
                let price = u32::try_from(total(before).checked_sub(total(after))?).ok()?;
                price <= LIMIT && before.debit(price).ok()? == after
            }
            Kind::Withdraw(amount) => {
                // A stated amount, not a setting: the debit must be exactly that amount.
                let price = u32::try_from(total(before).checked_sub(total(after))?).ok()?;
                price == amount
                    && amount > 0
                    && amount <= LIMIT
                    && before.debit(price).ok()? == after
            }
            Kind::Retire(key, _, paid) => {
                key.repeatable() && before == after && total(paid) <= u64::from(LIMIT)
            }
            Kind::Sell(_) => {
                after.cash >= before.cash
                    && after.buckme >= before.buckme
                    && total(after) - total(before) <= u64::from(LIMIT)
            }
        };
        valid.then_some(Transaction {
            number,
            kind,
            before,
            after,
        })
    }
}

// Undo the retained log tail per key. A sold copy is always the newest
// remaining copy, regardless of purchases of other models in between.
fn check_receipts(wallet: &Wallet) -> Option<()> {
    let mut owned: Vec<_> = wallet.orders.iter().map(|o| (o.key, o.paid)).collect();
    for t in wallet.log.iter().rev() {
        let paid = Funds {
            cash: t.before.cash.abs_diff(t.after.cash),
            buckme: t.before.buckme.abs_diff(t.after.buckme),
        };
        match t.kind {
            Kind::Retire(k, copy, original) => {
                if owned.len() == ORDERS || copy > owned.iter().filter(|o| o.0 == k).count() {
                    return None;
                }
                let index = owned
                    .iter()
                    .enumerate()
                    .filter(|(_, o)| o.0 == k)
                    .nth(copy)
                    .map_or(owned.len(), |(i, _)| i);
                owned.insert(index, (k, original));
            }
            Kind::Sell(k) => {
                if k.permanent()
                    || owned.len() == ORDERS
                    || (!k.repeatable() && owned.iter().any(|o| o.0 == k))
                {
                    return None;
                }
                owned.push((k, paid));
            }
            Kind::Buy(k) => {
                let i = owned.iter().rposition(|o| o.0 == k)?;
                if owned.remove(i).1 != paid {
                    return None;
                }
            }
            _ => (),
        }
    }
    let earlier = wallet.log.front().map_or(0, |t| t.number - 1);
    (owned.len() as u64 <= earlier).then_some(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn matching_checksum_cannot_turn_a_free_order_into_a_paid_refund() {
        let body = "4\nstate 3000 0 1 1\norder cat 1500 0 0 0\ntx 1 buy cat 3000 0 3000 0\n";
        let text = format!("PMW1 {:08x}\n{body}", checksum(body));
        assert!(read(&text, 4, None).is_err());
    }

    #[test]
    fn a_charge_line_needs_its_own_debit_and_a_known_setting() {
        // The paid deckhand: a debit without an order, so nothing is owned afterwards.
        let body = "4\nstate 0 0 0 1\ntx 1 charge yacht_deckhand 40000 0 0 0\n";
        let text = format!("PMW1 {:08x}\n{body}", checksum(body));
        let (w, source) = read(&text, 4, None).unwrap();
        assert_eq!(source, Loaded::Current);
        assert_eq!(w.funds().cash, 0);
        assert_eq!(w.count("yacht_deckhand"), 0);
        // Money appearing, an unknown setting and a balance that does not match the state
        // are not receipts, whatever the checksum says.
        for body in [
            "4\nstate 50000 0 0 1\ntx 1 charge yacht_deckhand 40000 0 50000 0\n",
            "4\nstate 0 0 0 1\ntx 1 charge no_such_setting 40000 0 0 0\n",
            "4\nstate 0 0 0 1\ntx 1 charge yacht_deckhand 40000 0 20000 0\n",
            "4\nstate 0 0 0 1\ntx 1 charge yacht_deckhand 40000 0 0 0 0\n",
        ] {
            let text = format!("PMW1 {:08x}\n{body}", checksum(body));
            assert!(read(&text, 4, None).is_err(), "{body:?}");
        }
    }
}
