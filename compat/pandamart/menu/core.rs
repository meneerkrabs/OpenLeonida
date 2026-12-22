//! Single-threaded C ABI. No heap, callbacks or borrowed file data.
#![cfg_attr(target_os = "none", no_std)]
use core::{ffi::c_char, mem::MaybeUninit};
use pandamart_core::{Catalog, Config, Shop, ShopError};

#[cfg(target_os = "none")]
#[panic_handler]
fn panic(_: &core::panic::PanicInfo) -> ! {
    // Invariant violation only; all input failures use explicit result codes.
    unsafe { core::arch::asm!("ud2", options(noreturn)) }
}

#[cfg(test)]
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
    name: *const c_char,
    price: u32,
    balance: u32,
    state: State,
}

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

fn trade(config: &Config, mut state: State, row: u32, action: u32) -> Result<ResultRow, u32> {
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
    Ok(ResultRow {
        code: 0,
        name: item.name.as_ptr().cast(),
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
    row: u32,
    op: u32,
) -> ResultRow {
    let result = if !valid(p, n) || row as usize >= ITEMS.len() || op > SELL {
        Err(BAD_ARGS)
    } else {
        // SAFETY: only zeroed storage or the original pm_load buffer is valid.
        let w = unsafe { &*p.cast::<Workspace>() };
        if w.ready != p as u64 {
            Err(NOT_READY)
        } else {
            // SAFETY: only a complete successful load publishes this address.
            trade(unsafe { w.config.assume_init_ref() }, state, row, op)
        }
    };
    result.unwrap_or_else(|code| ResultRow {
        code,
        name: core::ptr::null(),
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
        let exec = |p: *const u64, n, row, op| unsafe { pm_execute(p, n, EMPTY, row, op) }.code;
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
    fn checkout_replays_paid_items_without_repricing() {
        let cat = Catalog::bundled();
        let mut config = Config::new(&cat);
        config.parse("cat=23", &mut |_| {});
        let paid = trade(&config, EMPTY, 0, BUY).unwrap();
        assert_eq!((paid.price, paid.balance), (23, 2977));
        let restored = trade(&config, paid.state, 0, PRICE).unwrap();
        assert_eq!(restored.balance, paid.balance);
        assert_eq!(trade(&config, paid.state, 0, SELL).unwrap().state, EMPTY);
        config.parse("cat=24", &mut |_| {});
        assert_eq!(trade(&config, paid.state, 0, PRICE).err(), Some(BAD_STATE));
    }
}
