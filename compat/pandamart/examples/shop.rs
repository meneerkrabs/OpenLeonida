//! Host stdin/stdout adapter only. No save files or game calls.
use pandamart_core::{Catalog, Config, Shop};
use std::io;

fn main() -> io::Result<()> {
    let catalog = Catalog::bundled();
    let config = Config::new(&catalog);
    let mut shop = Shop::new(&config, 3000);
    println!(
        "Test balance: ${}. Try: price cat, buy cat, sell cat, quit",
        shop.balance()
    );
    for line in io::stdin().lines() {
        let line = line?;
        if line.trim() == "quit" {
            break;
        }
        match shop.execute(&line) {
            Ok(r) => println!(
                "price=${} owned={} balance=${}",
                r.price, r.owned, r.balance
            ),
            Err(e) => println!("{e:?} balance=${}", shop.balance()),
        }
    }
    Ok(())
}
