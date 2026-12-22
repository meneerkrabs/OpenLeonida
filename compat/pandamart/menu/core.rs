//! Single-threaded C ABI. No heap, callbacks or borrowed file data.
#![cfg_attr(target_os = "none", no_std)]
use core::mem::MaybeUninit;
use pandamart_core::{CATEGORIES, Catalog, Config, Shop, ShopError};

#[cfg(target_os = "none")]
#[panic_handler]
fn panic(_: &core::panic::PanicInfo) -> ! {
    // Invariant violation only; all input failures use explicit result codes.
    unsafe { core::arch::asm!("ud2", options(noreturn)) }
}

const PRICE: u32 = 0;
const BUY: u32 = 1;
const SELL: u32 = 2;
const BAD_STATE: u32 = 1;

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
#[repr(C)]
struct State {
    version: [u8; 4],
    paid: [u32; 4],
}
const EMPTY: State = State {
    version: *b"PM01",
    paid: [0; 4],
};

#[repr(C)]
struct ResultRow {
    code: u32,
    rows: u32,
    category: [u8; 20],
    name: [u8; 36],
    owned: u32,
    price: u32,
    balance: u32,
    state: State,
}

const _: () = assert!(size_of::<ResultRow>() == 96);

// PM01 pins this order. A nonzero little-endian word is paid dollars + 1,
// so even free orders survive a restart. Never trust a saved balance.
struct Item {
    name: &'static str,
    commands: [&'static str; 3],
}
macro_rules! item {
    ($name:literal) => {
        Item {
            name: concat!($name, "\0"),
            commands: [
                concat!("price ", $name),
                concat!("buy ", $name),
                concat!("sell ", $name),
            ],
        }
    };
}
const ITEMS: [Item; 4] = [
    item!("cat"),
    item!("dog"),
    item!("bmx"),
    item!("dealer_743d4f54"),
];

#[unsafe(no_mangle)]
extern "C" fn pm_categories() -> u32 {
    CATEGORIES as u32 + 1 // PM01 test shortcuts precede the read-only catalog
}

fn trade(
    config: &Config,
    mut state: State,
    category: u32,
    row: u32,
    action: u32,
) -> Result<ResultRow, u32> {
    if state.version != EMPTY.version {
        return Err(BAD_STATE);
    }
    let mut shop = Shop::new(config, 3000);
    for (item, paid) in ITEMS.iter().zip(state.paid) {
        if paid != 0 {
            let receipt = shop
                .execute(item.commands[BUY as usize])
                .map_err(|_| BAD_STATE)?;
            if receipt.price != u32::from_le(paid) - 1 {
                return Err(BAD_STATE);
            }
        }
    }
    let mut section = [0; 20];
    if category != 0 {
        if action != PRICE {
            return Err(BAD_ARGS);
        }
        let entry = config
            .listing(category as usize - 1, row as usize)
            .ok_or(BAD_ARGS)?;
        section[..19]
            .get_mut(..entry.section.len())
            .ok_or(BAD_ARGS)?
            .copy_from_slice(entry.section.as_bytes());
        // Match the complete NUL-terminated key, not a prefix or the row number.
        let owned = ITEMS
            .iter()
            .zip(state.paid)
            .any(|(item, paid)| paid != 0 && entry.name.starts_with(item.name.as_bytes()));
        return Ok(ResultRow {
            code: 0,
            rows: entry.rows as u32,
            category: section,
            name: entry.name,
            owned: owned.into(),
            price: entry.price,
            balance: shop.balance(),
            state,
        });
    }
    let item = ITEMS.get(row as usize).ok_or(BAD_ARGS)?;
    let command = item.commands.get(action as usize).ok_or(BAD_ARGS)?;
    let receipt = shop.execute(command).map_err(|e| match e {
        ShopError::InsufficientFunds => 2,
        ShopError::AlreadyOwned => 3,
        ShopError::NotOwned => 4,
        _ => BAD_STATE,
    })?;
    state.paid[row as usize] = if receipt.owned {
        (receipt.price + 1).to_le()
    } else {
        0
    };
    let mut name = [0; 36];
    name[..item.name.len()].copy_from_slice(item.name.as_bytes());
    section[..4].copy_from_slice(b"test");
    Ok(ResultRow {
        code: 0,
        rows: ITEMS.len() as u32,
        category: section,
        name,
        owned: receipt.owned.into(),
        price: receipt.price,
        balance: receipt.balance,
        state,
    })
}

const BAD_ARGS: u32 = 5;
const BAD_INI: u32 = 6;
const NOT_READY: u32 = 7;
const MAX_INI: usize = 128 * 1024;
const WORK_BYTES: usize = 32 * 1024;

// C owns a zero-initialized, aligned, fixed-address buffer. Never move or
// modify it between calls: the parsed config borrows its sibling catalog.
#[repr(C)]
struct Workspace<'a> {
    ready: u64,
    catalog: MaybeUninit<Catalog<'static>>,
    config: MaybeUninit<Config<'a>>,
    seen: [usize; pandamart_core::SLOTS],
}
const _: () = assert!(size_of::<Workspace>() <= WORK_BYTES && align_of::<Workspace>() <= 8);

fn valid(p: *const u64, n: usize) -> bool {
    !p.is_null() && p.is_aligned() && n == WORK_BYTES
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pm_load(p: *mut u64, n: usize, data: *const u8, len: usize) -> u32 {
    if !valid(p, n) {
        return BAD_ARGS;
    }
    // SAFETY: sole owner on the tick thread; C provides n initialized bytes.
    let w = unsafe { &mut *p.cast::<Workspace>() };
    w.ready = 0;
    if data.is_null() || len > MAX_INI {
        return BAD_ARGS;
    }
    // SAFETY: input is a separate, readable prefix for this call only.
    let bytes = unsafe { core::slice::from_raw_parts(data, len) };
    let Ok(text) = core::str::from_utf8(bytes) else {
        return BAD_INI;
    };
    let Ok(catalog) = Catalog::init_bundled(&mut w.catalog) else {
        return NOT_READY;
    };
    let prices = Config::init_in(&mut w.config, catalog);
    if prices
        .parse_with_scratch(text, &mut |_| {}, &mut w.seen)
        .faults
        != 0
    {
        return BAD_INI;
    }
    w.ready = p as u64;
    0
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pm_execute(
    p: *const u64,
    n: usize,
    state: State,
    category: u32,
    row: u32,
    op: u32,
) -> ResultRow {
    let result = if !valid(p, n) || category >= pm_categories() || op > SELL {
        Err(BAD_ARGS)
    } else {
        // SAFETY: only zeroed storage or the original pm_load buffer is valid.
        let w = unsafe { &*p.cast::<Workspace>() };
        if w.ready != p as u64 {
            Err(NOT_READY)
        } else {
            // SAFETY: only a complete successful load publishes this address.
            trade(
                unsafe { w.config.assume_init_ref() },
                state,
                category,
                row,
                op,
            )
        }
    };
    result.unwrap_or_else(|code| ResultRow {
        code,
        rows: 0,
        category: [0; 20],
        name: [0; 36],
        owned: 0,
        price: 0,
        balance: 0,
        state,
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn bounded_abi_refuses_invalid_arguments_and_invalidates_old_prices() {
        let mut space = [0u64; WORK_BYTES / 8];
        let p = space.as_mut_ptr();
        let ini = b"cat=23";
        let load = |p, n, data, len| unsafe { pm_load(p, n, data, len) };
        let exec = |p: *const u64, n, row, op| unsafe { pm_execute(p, n, EMPTY, 0, row, op) }.code;
        assert_eq!(exec(p, WORK_BYTES, 0, PRICE), NOT_READY);
        assert_eq!(
            load(core::ptr::null_mut(), WORK_BYTES, ini.as_ptr(), ini.len()),
            BAD_ARGS
        );
        assert_eq!(load(p, WORK_BYTES - 1, ini.as_ptr(), ini.len()), BAD_ARGS);
        assert_eq!(load(p, WORK_BYTES, core::ptr::null(), 3), BAD_ARGS);
        assert_eq!(load(p, WORK_BYTES, ini.as_ptr(), MAX_INI + 1), BAD_ARGS);
        assert_eq!(load(p, WORK_BYTES, ini.as_ptr(), ini.len()), 0);
        assert_eq!(exec(p, WORK_BYTES, 0, PRICE), 0);
        assert_eq!(exec(p, WORK_BYTES, 4, PRICE), BAD_ARGS);
        assert_eq!(exec(p, WORK_BYTES, 0, u32::MAX), BAD_ARGS);
        assert_eq!(exec(core::ptr::null(), WORK_BYTES, 0, PRICE), BAD_ARGS);
        assert_eq!(exec(p, 0, 0, PRICE), BAD_ARGS);
        assert_eq!(load(p, WORK_BYTES, b"\xff".as_ptr(), 1), BAD_INI);
        assert_eq!(exec(p, WORK_BYTES, 0, PRICE), NOT_READY);
        assert_eq!(load(p, WORK_BYTES, b"cat=no".as_ptr(), 6), BAD_INI);
    }

    #[test]
    fn catalog_matches_every_bundled_key_without_non_price_settings() {
        use pandamart_core::{TABLE, dealer};
        use std::{collections::BTreeMap, ffi::CStr};

        let mut space = [0u64; WORK_BYTES / 8];
        let p = space.as_mut_ptr();
        let mut ini = include_bytes!("../tests/pandamart.ini").to_vec();
        ini.resize(MAX_INI, b' ');
        assert_eq!(
            unsafe { pm_load(p, WORK_BYTES, ini.as_ptr(), ini.len()) },
            0
        );
        let execute =
            |category, row| unsafe { pm_execute(p, WORK_BYTES, EMPTY, category, row, PRICE) };
        let catalog = Catalog::bundled();
        let defaults = Config::new(&catalog);
        let mut expected = BTreeMap::new();
        for t in TABLE.iter().filter(|t| t.unit == "dollars") {
            expected.insert(t.key.to_owned(), (t.section, t.default as u32));
        }
        for v in catalog.vehicles() {
            expected.insert(
                v.name.to_owned(),
                ("vehicles", defaults.price(v.name).unwrap()),
            );
        }
        for order in dealer() {
            expected.insert(format!("dealer_{:08x}", order.id), ("dealer", order.price));
        }
        assert_eq!((pm_categories(), expected.len()), (18, 1233));
        for category in 1..pm_categories() {
            let count = execute(category, 0).rows;
            assert!(count > 0);
            for row in 0..count {
                let result = execute(category, row);
                assert_eq!((result.code, result.rows, result.state), (0, count, EMPTY));
                let key = CStr::from_bytes_until_nul(&result.name)
                    .unwrap()
                    .to_str()
                    .unwrap();
                let section = CStr::from_bytes_until_nul(&result.category)
                    .unwrap()
                    .to_str()
                    .unwrap();
                assert_eq!(expected.remove(key), Some((section, result.price)), "{key}");
            }
            assert_eq!(execute(category, count).code, BAD_ARGS);
        }
        assert!(expected.is_empty());
        assert_eq!(execute(pm_categories(), 0).code, BAD_ARGS);
        assert_eq!(execute(1, u32::MAX).code, BAD_ARGS);
    }

    #[test]
    fn cruise_is_a_read_only_quote_even_with_a_cheap_override() {
        let mut space = [0u64; WORK_BYTES / 8];
        let p = space.as_mut_ptr();
        let load = |ini: &[u8]| unsafe { pm_load(p, WORK_BYTES, ini.as_ptr(), ini.len()) };
        let cruise = |row, op| unsafe { pm_execute(p, WORK_BYTES, EMPTY, 5, row, op) };
        assert_eq!(load(b""), 0);
        let ship = cruise(0, PRICE);
        assert_eq!(ship.code, 0);
        assert_eq!(ship.price, 15_000_000);
        assert_eq!((ship.rows, ship.balance, ship.state), (7, 3000, EMPTY));
        assert_eq!(cruise(0, BUY).code, BAD_ARGS);
        assert_eq!(cruise(7, PRICE).code, BAD_ARGS);
        assert_eq!(load(b"[cruise_ship]\ncruise_ship=$1,234"), 0);
        assert_eq!(cruise(0, PRICE).price, 1234);
        assert_eq!(cruise(1, PRICE).price, 1_500_000);
        for op in [BUY, SELL] {
            let denied = cruise(0, op);
            assert_eq!((denied.code, denied.state), (BAD_ARGS, EMPTY));
        }
    }

    #[test]
    fn all_four_test_shortcuts_still_buy_and_refund_their_paid_prices() {
        let cat = Catalog::bundled();
        let mut config = Config::new(&cat);
        let report = config.parse("cat=0\ndog=1000\nbmx=1955", &mut |_| {});
        assert_eq!(report.faults, 0);
        let mut state = EMPTY;
        for (row, price) in [0, 1000, 1955, 45].into_iter().enumerate() {
            let paid = trade(&config, state, 0, row as u32, BUY).unwrap();
            assert_eq!((paid.owned, paid.price), (1, price));
            assert_eq!(u32::from_le(paid.state.paid[row]), price + 1);
            state = paid.state;
        }
        assert_eq!(trade(&config, state, 0, 0, PRICE).unwrap().balance, 0);
        for row in 0..4 {
            state = trade(&config, state, 0, row, SELL).unwrap().state;
        }
        assert_eq!(state, EMPTY);
    }

    #[test]
    fn checkout_replays_paid_items_without_repricing() {
        let cat = Catalog::bundled();
        let mut config = Config::new(&cat);
        config.parse("cat=23", &mut |_| {});
        let paid = trade(&config, EMPTY, 0, 0, BUY).unwrap();
        assert_eq!((paid.price, paid.balance), (23, 2977));
        let restored = trade(&config, paid.state, 0, 0, PRICE).unwrap();
        assert_eq!(restored.balance, paid.balance);
        assert_eq!(trade(&config, paid.state, 0, 0, SELL).unwrap().state, EMPTY);
        config.parse("cat=24", &mut |_| {});
        assert_eq!(
            trade(&config, paid.state, 0, 0, PRICE).err(),
            Some(BAD_STATE)
        );
    }
}
