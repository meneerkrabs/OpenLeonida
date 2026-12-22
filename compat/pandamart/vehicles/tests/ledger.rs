use pandamart_core::{Catalog, Config};
use pandamart_wallet::{Error, Loaded, Wallet};

#[test]
fn permanent_removal_of_the_older_copy_cannot_refund_or_reprice_its_sibling() {
    let cat = Catalog::bundled();
    let cfg = Config::new(&cat);
    let mut wallet = Wallet::new(31);
    assert_eq!(wallet.buy_vehicle(&cfg, "cat", 50), Err(Error::Unknown));
    wallet.buy_vehicle(&cfg, "bmx", 55).unwrap();
    wallet.buy_vehicle(&cfg, "banshee", 1700).unwrap();
    wallet.buy_vehicle(&cfg, "bmx", 100).unwrap();
    let paid = wallet.funds();
    assert_eq!(paid.cash, 1145);
    assert_eq!(wallet.retire_vehicle("bmx", 2), Err(Error::NotOwned));
    wallet.retire_vehicle("bmx", 0).unwrap();
    assert_eq!(wallet.funds(), paid);
    assert_eq!(wallet.count("bmx"), 1);
    let dir = std::env::temp_dir().join(format!("pm4a-ledger-{}", std::process::id()));
    std::fs::create_dir(&dir).unwrap();
    let loaded = wallet
        .save(&dir, 0)
        .and_then(|_| Wallet::load(&dir, 31, None));
    std::fs::remove_dir_all(&dir).unwrap();
    let (mut restored, source) = loaded.unwrap();
    assert_eq!(source, Loaded::Current);
    assert_eq!(restored.funds(), paid);
    assert_eq!(restored.sell("bmx").unwrap().after.cash, 1245);
    assert_eq!(restored.sell("bmx"), Err(Error::NotOwned));
}
