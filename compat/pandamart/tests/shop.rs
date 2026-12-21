use pandamart_core::{Catalog, Config, Receipt, Shop, ShopError::*};

#[test]
fn buy_and_sell_at_the_same_test_price_once_per_key() {
    let catalog = Catalog::bundled();
    let mut prices = Config::new(&catalog);
    prices.parse("cat=$20\nbmx=0\ndealer_743d4f54=10", &mut |_| {});
    let mut shop = Shop::new(&prices, 30);
    let quote = Receipt {
        price: 20,
        balance: 30,
        owned: false,
    };
    assert_eq!(shop.execute("price cat"), Ok(quote));
    assert_eq!(shop.balance(), 30);
    assert_eq!(
        shop.execute(" buy CAT  "),
        Ok(Receipt {
            price: 20,
            balance: 10,
            owned: true
        })
    );
    assert_eq!(shop.execute("buy cat"), Err(AlreadyOwned));
    assert_eq!(shop.execute("buy dealer_743d4f54").unwrap().balance, 0);
    assert_eq!(shop.execute("buy bmx").unwrap().balance, 0);
    assert_eq!(shop.execute("sell bmx").unwrap().balance, 0);
    assert_eq!(shop.execute("sell DEALER_743D4F54").unwrap().balance, 10);
    assert_eq!(shop.execute("sell cat"), Ok(quote));
    assert_eq!(shop.execute("sell cat"), Err(NotOwned));
    assert_eq!(shop.balance(), 30);
}

#[test]
fn failures_do_not_change_either_side_of_a_trade() {
    let catalog = Catalog::bundled();
    let prices = Config::new(&catalog);
    let mut shop = Shop::new(&prices, 1500);
    for input in ["", "buy", "buy cat dog", "sell cat 10", "give cat"] {
        assert_eq!(shop.execute(input), Err(BadCommand));
    }
    for input in ["buy missing", "sell sleep_hours", "buy dealer_00000000"] {
        assert_eq!(shop.execute(input), Err(UnknownItem));
    }
    assert_eq!(shop.execute("buy dog"), Err(InsufficientFunds));
    assert_eq!(shop.execute("sell dog"), Err(NotOwned));
    assert_eq!(shop.execute("buy cat").unwrap().balance, 0);
    assert_eq!(shop.execute("sell cat").unwrap().balance, 1500);
    assert_eq!(Shop::new(&prices, 0).execute("sell cat"), Err(NotOwned));
}
