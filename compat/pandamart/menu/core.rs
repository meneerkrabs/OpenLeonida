//! Host-only C ABI. Keep std and unsafe out of pandamart-core.
use pandamart_core::{Catalog, Config, Shop, ShopError};
use std::{
    ffi::{CStr, c_char},
    sync::LazyLock,
};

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
const ITEMS: [&CStr; 4] = [c"cat", c"dog", c"bmx", c"dealer_743d4f54"];

fn trade(config: &Config, mut state: State, row: u32, action: u32) -> Result<ResultRow, u32> {
    if state.version != EMPTY.version {
        return Err(BAD_STATE);
    }
    let mut shop = Shop::new(config, 3000);
    for (item, paid) in ITEMS.iter().zip(state.paid) {
        if paid != 0 {
            let receipt = shop
                .execute(&format!("buy {}", item.to_string_lossy()))
                .map_err(|_| BAD_STATE)?;
            if receipt.price != u32::from_le(paid) - 1 {
                return Err(BAD_STATE);
            }
        }
    }
    let item = ITEMS.get(row as usize).ok_or(BAD_STATE)?;
    let verb = match action {
        PRICE => "price",
        BUY => "buy",
        SELL => "sell",
        _ => return Err(BAD_STATE),
    };
    let receipt = shop
        .execute(&format!("{verb} {}", item.to_string_lossy()))
        .map_err(|e| match e {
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
        name: item.as_ptr(),
        price: receipt.price,
        balance: receipt.balance,
        state,
    })
}

// Only this host adapter owns heap objects. The C side borrows the result
// on the same thread, and releases it once on stop (never from Luau).
static CATALOG: LazyLock<Catalog> = LazyLock::new(Catalog::bundled);

#[unsafe(no_mangle)]
unsafe extern "C" fn pm_load(data: *const u8, len: usize) -> *mut Config<'static> {
    // SAFETY: shop.c passes the initialized prefix of its INI buffer for this call.
    let bytes = unsafe { std::slice::from_raw_parts(data, len) };
    let Ok(text) = std::str::from_utf8(bytes) else {
        return std::ptr::null_mut();
    };
    let mut prices = Box::new(Config::new(&CATALOG));
    if prices.parse(text, &mut |_| {}).faults != 0 {
        return std::ptr::null_mut();
    }
    Box::into_raw(prices)
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pm_free(ptr: *mut Config<'static>) {
    // SAFETY: the unique, non-null pm_load result is returned exactly once.
    drop(unsafe { Box::from_raw(ptr) });
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pm_execute(
    ptr: *const Config<'static>,
    state: State,
    row: u32,
    op: u32,
) -> ResultRow {
    // SAFETY: the adapter only calls this while the price sheet is live.
    trade(unsafe { &*ptr }, state, row, op).unwrap_or_else(|code| ResultRow {
        code,
        name: std::ptr::null(),
        price: 0,
        balance: 0,
        state,
    })
}

#[cfg(test)]
mod tests {
    use super::*;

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
