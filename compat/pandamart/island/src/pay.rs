//! Vault-only income (shopvaultpay.rs): the receipt of a collection the bank was asked for.
//! An empty account can lose its cash item altogether: the receipt targets the empty BuckMe
//! slot under the active character's bank, never a guessed balance, and never sends the same
//! transfer to a second destination on a delayed response. A lost request record is only
//! accepted on exact before-and-after proof for every stack. The item tree here is v7's
//! reading of the PC inventory; the host would need its own verified provider.
// Behaviour adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::joaat;

/// The cash item (shopmoney.rs `CASH`).
pub const CASH: u32 = 0x7c40_7083;
/// BuckMe's bank item (shopbuckme.rs `ID`), its native request ceiling and its limit.
pub const BUCKME: u32 = 0x00fc_0216;
pub const BUCKME_NATIVE: i64 = 400_000;
pub const LIMIT: i64 = 1_000_000_000;
/// The cash slot inside a BuckMe account (shopvaultpay.rs `BUCKME_SLOT`).
pub const BUCKME_SLOT: u32 = 0x9e5f_7b71;
/// The wallet container and the primary bank (shopmoney.rs `WALLET`, `PRIMARY`).
pub const WALLET: u32 = 0xed7f_9a66;
pub const PRIMARY: u32 = 0x3389_4998;
pub const PRIMARY_CAP: i64 = 85_000;
pub const STACK_MOST: i64 = 1_500_000;
/// The slot every bank account occupies under its holder, and a holder's root slot.
pub const ACCOUNT_SLOT: u32 = 0x58dd_14da;
pub const ROOT_SLOT: u32 = 0xc83a_e766;
pub const ROOT_ID: u32 = 0x33d9_3b8c;
/// The income request's key (shopmoney.rs `INCOME_KEY`).
pub const INCOME_KEY: u32 = joaat("larp_business_income");
/// After this a request that never answered is uncertain (shopmoney.rs `TIMEOUT_S`).
pub const TIMEOUT_S: u64 = 30;

pub const BUSY_TEXT: &str = "Payment busy. Try again in a moment.";
pub const UNVERIFIED: &str = "No verified bank account. Cash stays in the vault.";
pub const HELD: &str = "Deposit unconfirmed. Further pickups are on hold.";
pub const CHECK_CASH: &str = "Check your cash before continuing. Reload your save.";

/// One inventory item as v7 reads it (shop.rs `Item`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Item {
    pub guid: [u32; 4],
    pub id: u32,
    pub parent: [u32; 4],
    pub slot: u32,
    pub count: i64,
}

pub type Guid = [u32; 4];

/// An account's most (shopmoney.rs `cap_of`); a bank without a known cap has `STACK_MOST`.
pub fn cap_of(id: u32) -> Option<i64> {
    match id {
        BUCKME => Some(BUCKME_NATIVE),
        PRIMARY => Some(PRIMARY_CAP),
        0xdb44_180c => Some(STACK_MOST),
        _ => None,
    }
}

pub fn room(bank: u32, before: i64) -> u32 {
    let cap = cap_of(bank).unwrap_or(STACK_MOST);
    if !(0..cap).contains(&before) {
        return 0;
    }
    (cap - before) as u32
}

/// v7's `buckme::key`: the GUID as eight hex digits a word.
pub fn key(g: Guid) -> String {
    format!("{:08x}{:08x}{:08x}{:08x}", g[0], g[1], g[2], g[3])
}

pub fn parse_key(text: &str) -> Option<Guid> {
    if text.len() != 32 || !text.is_ascii() {
        return None;
    }
    let mut out = [0; 4];
    for (i, word) in out.iter_mut().enumerate() {
        *word = u32::from_str_radix(&text[i * 8..i * 8 + 8], 16).ok()?;
    }
    (out[0] == 0x8000_0000).then_some(out)
}

pub fn same_cash(a: Item, b: Item) -> bool {
    a == b
}

/// Whether `after` is exactly `expected` as a multiset of cash stacks.
pub fn exact_cash(expected: Vec<Item>, after: &[Item]) -> bool {
    let mut left = expected;
    for a in after {
        let Some(i) = left.iter().position(|e| *e == *a) else {
            return false;
        };
        left.swap_remove(i);
    }
    left.is_empty()
}

/// Only the active character's verified bank can identify an empty sibling.
/// A missing bank, a missing cash item and a duplicated item are different.
pub fn empty_buckme(
    holder: Guid,
    children: &[Item],
    all: &[Item],
) -> Result<Option<Item>, &'static str> {
    let mut banks = children.iter().filter(|v| v.id == BUCKME);
    let Some(bank) = banks.next() else {
        return Ok(None);
    };
    if banks.next().is_some()
        || bank.parent != holder
        || bank.slot != ACCOUNT_SLOT
        || bank.guid[0] != 0x8000_0000
        || all.iter().any(|c| c.parent == bank.guid)
    {
        return Err(UNVERIFIED);
    }
    Ok(Some(Item {
        id: CASH,
        guid: [0; 4],
        parent: bank.guid,
        slot: BUCKME_SLOT,
        count: 0,
    }))
}

/// Where the player's money is (shopmoney.rs `Purse`), as far as the vault needs it.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Purse {
    /// Exclude guessed account ownership from direct BuckMe changes.
    pub confirmed: bool,
    /// Where income is added, in turn: the player's cash stacks per account.
    pub into: Vec<Item>,
    /// The player's cash stacks.
    pub mine: Vec<Item>,
    pub wallet: Option<Guid>,
    /// The accounts with their item ids: (account, id).
    pub ids: Vec<(Guid, u32)>,
}

/// Use the phone's verified bank destinations if this character has no
/// BuckMe account. A shared slot can receive only at its current occupant.
pub fn alternate(
    p: &Purse,
    all: &[Item],
    mut occupant: impl FnMut((Guid, u32)) -> Option<Guid>,
) -> Option<(Item, u32)> {
    if !p.confirmed {
        return None;
    }
    p.into.iter().find_map(|c| {
        let &(_, bank) = p.ids.iter().find(|x| x.0 == c.parent)?;
        if matches!(bank, 0 | WALLET | BUCKME) {
            return None;
        }
        let guid = occupant((c.parent, c.slot))?;
        let mut hits = all.iter().filter(|s| s.guid == guid);
        let item = *hits.next()?;
        if hits.next().is_some()
            || item.id != CASH
            || item.parent != c.parent
            || item.slot != c.slot
            || item.count <= 0
            || Some(guid) == p.wallet
            || !p.mine.iter().any(|s| same_cash(*s, item))
            || room(bank, item.count) == 0
        {
            return None;
        }
        Some((item, bank))
    })
}

/// What the save sampler reads of a request and the cash (shopvaultpay.rs `poll`'s natives).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Probe<'a> {
    pub inventory: u32,
    pub generation: u64,
    pub now: u64,
    /// REQUEST_OUTCOME's status of the request, when its record was found.
    pub state: Option<i32>,
    /// The bank item still stands under its GUID with the receipt's bank id.
    pub bank_ok: bool,
    /// The player's cash stacks now.
    pub stacks: &'a [Item],
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Outcome {
    Waiting,
    Credited(u32),
    Refused,
    Uncertain,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Live {
    pub save: u64,
    pub inventory: u32,
    pub request: u64,
    pub sent: u64,
    pub before: Vec<Item>,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Receipt {
    pub target: Item,
    pub bank: u32,
    pub amount: u32,
    pub live: Option<Live>,
    /// An uncertain request: the credit is only accepted in full.
    pub held: bool,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Payment {
    Paid(u32),
    Sent(Receipt),
}

impl Receipt {
    pub fn destination(&self) -> &'static str {
        if self.bank == BUCKME {
            "BuckMe"
        } else {
            "your bank"
        }
    }

    /// Never persist a request handle. An empty BuckMe slot has no cash GUID.
    pub fn record(&self) -> String {
        let c = self.target;
        let guid_key = if c.count == 0 {
            "-".to_owned()
        } else {
            key(c.guid)
        };
        let suffix = if self.held { " held" } else { "" };
        format!(
            "{} {} {guid_key} {} {} {}{suffix}",
            self.bank,
            key(c.parent),
            c.slot,
            c.count,
            self.amount
        )
    }

    pub fn parse(words: &[&str]) -> Option<Self> {
        let held = words.last() == Some(&"held");
        let words = if held {
            &words[..words.len() - 1]
        } else {
            words
        };
        let [id, parent, key, slot, before, amount] = words else {
            return None;
        };
        let bank = id.parse().ok()?;
        let amount = amount.parse().ok()?;
        let count = before.parse().ok()?;
        let slot = slot.parse().ok()?;
        if matches!(bank, 0 | WALLET) || amount == 0 || amount > room(bank, count) {
            return None;
        }
        let guid = if count == 0 {
            if bank != BUCKME || *key != "-" || slot != BUCKME_SLOT {
                return None;
            }
            [0; 4]
        } else {
            if count <= 0 {
                return None;
            }
            parse_key(key)?
        };
        let target = Item {
            id: CASH,
            guid,
            parent: parse_key(parent)?,
            slot,
            count,
        };
        Some(Self {
            target,
            bank,
            amount,
            live: None,
            held,
        })
    }

    pub fn observed(&self, current: Option<Item>, state: Option<i32>, expired: bool) -> Outcome {
        use Outcome::*;
        let c = self.target;
        let unresolved = if expired { Uncertain } else { Waiting };
        let got = match current {
            Some(s)
                if s.parent == c.parent
                    && s.slot == c.slot
                    && s.id == CASH
                    && s.guid[0] == 0x8000_0000
                    && (c.count == 0 || s.guid == c.guid) =>
            {
                s.count.saturating_sub(c.count)
            }
            None if c.count == 0 => 0,
            _ => return unresolved,
        };
        if self.held && got != i64::from(self.amount) {
            return Uncertain;
        }
        if (self.live.is_none() || state == Some(5)) && (1..=i64::from(self.amount)).contains(&got)
        {
            return Credited(got as u32);
        }
        if got == 0 && (self.live.is_none() || state == Some(6)) {
            return Refused;
        }
        unresolved
    }

    /// A newly created stack may be visible to the cash census before
    /// the slot lookup resolves it. Existing stacks keep their identity
    /// even when another occupant becomes first after loading a save.
    pub fn reconcile(&self, all: &[Item], state: Option<i32>, expired: bool) -> Outcome {
        use Outcome::*;
        let c = self.target;
        let unresolved = if expired { Uncertain } else { Waiting };
        if all.is_empty() {
            return unresolved;
        }
        let mut matches = all.iter().copied().filter(|v| {
            if c.count == 0 {
                v.parent == c.parent
            } else {
                v.guid == c.guid
            }
        });
        let current = matches.next();
        if matches.next().is_some() {
            return unresolved;
        }
        // The request record can already be gone when the sampler runs.
        // Accept a missing record only on exact before/after proof for
        // every stack. No partial credit, refusal or second destination.
        if let (Some(live), None, Some(item)) = (&self.live, state, current) {
            if item.id != CASH
                || item.guid[0] != 0x8000_0000
                || item.parent != c.parent
                || item.slot != c.slot
                || item.count != c.count + i64::from(self.amount)
            {
                return unresolved;
            }
            let mut expected = live.before.clone();
            if c.count == 0 {
                if expected
                    .iter()
                    .any(|v| v.guid == item.guid || v.parent == c.parent)
                {
                    return unresolved;
                }
                expected.push(item);
            } else {
                let Some(previous) = expected.iter_mut().find(|v| same_cash(**v, c)) else {
                    return unresolved;
                };
                previous.count += i64::from(self.amount);
            }
            if exact_cash(expected, all) {
                return Credited(self.amount);
            }
            return unresolved;
        }
        self.observed(current, state, expired)
    }

    /// Never settle from the total phone balance.
    pub fn poll(&self, p: &Probe<'_>) -> Outcome {
        use Outcome::*;
        let expired = self
            .live
            .as_ref()
            .is_none_or(|r| p.now.saturating_sub(r.sent) >= TIMEOUT_S * 1000);
        let unresolved = if expired { Uncertain } else { Waiting };
        let state = if let Some(r) = &self.live {
            if r.inventory != p.inventory || r.save != p.generation {
                return unresolved;
            }
            if matches!(p.state, Some(n) if n != 5 && n != 6) {
                return unresolved;
            }
            p.state
        } else {
            None
        };
        if !p.bank_ok {
            return unresolved;
        }
        self.reconcile(p.stacks, state, expired)
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use Outcome::*;

    const HOLDER: Guid = [0x8000_0000, 0, 2, 3];
    const BANK: Item = Item {
        id: BUCKME,
        guid: [0x8000_0000, 0, 4, 5],
        parent: HOLDER,
        slot: ACCOUNT_SLOT,
        count: 1,
    };
    const CASH_ITEM: Item = Item {
        id: CASH,
        guid: [0x8000_0000, 0, 6, 7],
        parent: BANK.guid,
        slot: BUCKME_SLOT,
        count: 500,
    };

    fn receipt(target: Item) -> Receipt {
        Receipt {
            target,
            bank: BUCKME,
            amount: 500,
            held: false,
            live: Some(Live {
                save: 3,
                inventory: 2,
                request: 1,
                sent: 100,
                before: vec![target],
            }),
        }
    }

    fn probe<'a>(stacks: &'a [Item], state: Option<i32>, now: u64) -> Probe<'a> {
        Probe {
            inventory: 2,
            generation: 3,
            now,
            state,
            bank_ok: true,
            stacks,
        }
    }

    #[test]
    fn refill_only_a_single_empty_buckme_under_the_active_holder() {
        assert!(empty_buckme(HOLDER, &[], &[]).unwrap().is_none());
        assert!(empty_buckme([1; 4], &[BANK], &[]).is_err());
        assert!(empty_buckme(HOLDER, &[BANK, BANK], &[]).is_err());
        assert!(empty_buckme(HOLDER, &[BANK], &[CASH_ITEM]).is_err());
        let empty = empty_buckme(HOLDER, &[BANK], &[]).unwrap().unwrap();
        let r = receipt(empty);
        assert_eq!(r.observed(None, None, false), Waiting);
        assert_eq!(r.observed(None, Some(6), false), Refused);
        assert_eq!(r.observed(None, None, true), Uncertain);
        assert_eq!(r.observed(Some(CASH_ITEM), Some(5), false), Credited(500));
        for bad in [
            Item {
                parent: HOLDER,
                ..CASH_ITEM
            },
            Item {
                slot: 17,
                ..CASH_ITEM
            },
            Item {
                count: 501,
                ..CASH_ITEM
            },
        ] {
            assert_eq!(r.observed(Some(bad), Some(5), true), Uncertain);
        }
        let loaded = Receipt::parse(&r.record().split_whitespace().collect::<Vec<_>>()).unwrap();
        assert!(loaded.live.is_none());
        assert_eq!(
            r.record(),
            format!("{} {} - {} 0 500", BUCKME, key(BANK.guid), BUCKME_SLOT)
        );
        assert_eq!(loaded.observed(Some(CASH_ITEM), None, true), Credited(500));
        assert_eq!(loaded.observed(None, None, true), Refused);
        assert_eq!(loaded.destination(), "BuckMe");
    }

    #[test]
    fn lost_request_requires_exact_new_cash_and_unchanged_other_stacks() {
        let mut r = receipt(empty_buckme(HOLDER, &[BANK], &[]).unwrap().unwrap());
        let other = Item {
            parent: HOLDER,
            guid: [0x8000_0000, 1, 1, 2],
            ..CASH_ITEM
        };
        r.live.as_mut().unwrap().before = vec![other];
        assert_eq!(r.reconcile(&[other, CASH_ITEM], None, false), Credited(500));
        assert_eq!(r.reconcile(&[other, CASH_ITEM], Some(6), true), Uncertain);
        assert_eq!(
            r.reconcile(
                &[
                    other,
                    Item {
                        count: 499,
                        ..CASH_ITEM
                    }
                ],
                None,
                true
            ),
            Uncertain
        );
        assert_eq!(
            r.reconcile(
                &[
                    Item {
                        count: 499,
                        ..other
                    },
                    CASH_ITEM
                ],
                None,
                true
            ),
            Uncertain
        );
        assert_eq!(
            r.reconcile(&[other, CASH_ITEM, CASH_ITEM], None, true),
            Uncertain
        );
        assert_eq!(r.reconcile(&[other], None, true), Uncertain);
        assert_eq!(r.reconcile(&[], None, true), Uncertain);
        r.held = true;
        let held = Receipt::parse(&r.record().split_whitespace().collect::<Vec<_>>()).unwrap();
        assert!(held.held);
        assert_eq!(held.reconcile(&[other], None, true), Uncertain);
        assert_eq!(
            held.reconcile(&[other, CASH_ITEM], None, true),
            Credited(500)
        );
    }

    #[test]
    fn resuming_a_native_credit_requires_the_same_account_and_item() {
        let r = receipt(CASH_ITEM);
        let after = Item {
            count: 800,
            ..CASH_ITEM
        };
        assert_eq!(r.observed(Some(after), None, true), Uncertain);
        assert_eq!(r.observed(Some(after), Some(6), true), Uncertain);
        assert_eq!(r.observed(Some(after), Some(5), false), Credited(300));
        let loaded = Receipt::parse(&r.record().split_whitespace().collect::<Vec<_>>()).unwrap();
        assert_eq!(loaded.observed(Some(after), None, true), Credited(300));
        assert_eq!(
            loaded.observed(
                Some(Item {
                    guid: HOLDER,
                    ..after
                }),
                None,
                true
            ),
            Uncertain
        );
        assert_eq!(loaded.observed(Some(CASH_ITEM), None, true), Refused);
        for amount in [0, 399_501, u32::MAX] {
            let bad = Receipt {
                amount,
                ..r.clone()
            }
            .record();
            assert!(Receipt::parse(&bad.split_whitespace().collect::<Vec<_>>()).is_none());
        }
    }

    #[test]
    fn absent_buckme_uses_only_the_active_banks_resolved_occupant() {
        let first = CASH_ITEM;
        let second = Item {
            guid: [0x8000_0000, 1, 6, 7],
            count: 1_499_995,
            ..first
        };
        let all = [first, second];
        let mut p = Purse {
            confirmed: true,
            into: vec![first],
            mine: all.to_vec(),
            wallet: None,
            ids: vec![(first.parent, 0xdb44_180c)],
        };
        let (item, bank) = alternate(&p, &all, |_| Some(second.guid)).unwrap();
        assert_eq!(item.guid, second.guid);
        assert_eq!(room(bank, item.count), 5);
        assert!(alternate(&p, &all, |_| None).is_none());
        p.mine.pop();
        assert!(alternate(&p, &all, |_| Some(second.guid)).is_none());
        for id in [0, WALLET, BUCKME] {
            p.ids[0].1 = id;
            assert!(alternate(&p, &all, |_| Some(first.guid)).is_none());
        }
        p.ids[0].1 = PRIMARY;
        p.confirmed = false;
        assert!(alternate(&p, &all, |_| Some(first.guid)).is_none());
    }

    #[test]
    fn a_poll_needs_the_same_inventory_save_and_bank_and_times_out_after_thirty_seconds() {
        let r = receipt(CASH_ITEM);
        let after = Item {
            count: 800,
            ..CASH_ITEM
        };
        // A request still pending is waited for, never credited from the total.
        assert_eq!(r.poll(&probe(&[after], Some(1), 1_000)), Waiting);
        assert_eq!(r.poll(&probe(&[after], Some(5), 1_000)), Credited(300));
        assert_eq!(r.poll(&probe(&[CASH_ITEM], Some(6), 1_000)), Refused);
        // Another inventory or save: uncertain, whatever the stacks say.
        let stacks = [after];
        let mut other = probe(&stacks, Some(5), 1_000);
        other.inventory = 9;
        assert_eq!(r.poll(&other), Waiting);
        other.now = 31_000;
        assert_eq!(r.poll(&other), Uncertain);
        let mut other = probe(&stacks, Some(5), 1_000);
        other.generation = 4;
        assert_eq!(r.poll(&other), Waiting);
        // A bank item gone: unresolved.
        let mut gone = probe(&stacks, Some(5), 1_000);
        gone.bank_ok = false;
        assert_eq!(r.poll(&gone), Waiting);
        // At the timeout a loaded receipt settles from the stacks alone.
        let loaded = Receipt::parse(&r.record().split_whitespace().collect::<Vec<_>>()).unwrap();
        assert_eq!(loaded.poll(&probe(&[after], None, 100_000)), Credited(300));
        assert_eq!(loaded.poll(&probe(&[CASH_ITEM], None, 100_000)), Refused);
        // A record that disappeared (state None) with the live request: exact proof only.
        let short = [Item {
            count: 799,
            ..CASH_ITEM
        }];
        let lost = probe(&short, None, 1_000);
        assert_eq!(r.poll(&lost), Waiting);
        assert_eq!(INCOME_KEY, joaat("larp_business_income"));
        assert_eq!(cap_of(BUCKME), Some(BUCKME_NATIVE));
        assert_eq!(room(BUCKME, 399_500), 500);
        assert_eq!(room(0xdb44_180c, -1), 0);
        assert_eq!(room(0x1234, 10), STACK_MOST as u32 - 10);
        assert_eq!(parse_key("8000000000000000000000000000000g"), None);
        assert_eq!(parse_key("00000000000000000000000000000001"), None);
        assert_eq!(parse_key(&key(BANK.guid)), Some(BANK.guid));
    }
}
