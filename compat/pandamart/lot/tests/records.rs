mod common;
use common::*;
use pandamart_core::{Catalog, Config};
use pandamart_lot::*;
use pandamart_wallet::Prices;

fn resum(text: &str, from: &str, to: &str) -> String {
    let body = text.split_once('\n').unwrap().1.replace(from, to);
    let sum = body.bytes().fold(0x811c_9dc5u32, |h, b| {
        (h ^ u32::from(b)).wrapping_mul(0x0100_0193)
    });
    format!("PML1 {sum:08x}\n{body}")
}

fn saved() -> (String, String) {
    let mut lot = owned(5);
    let mut out = Vec::new();
    park(&mut lot, 1, CAR, &look(), &mut out);
    (lot.state_line(), lot.cars_text())
}

#[test]
fn damaged_stale_and_legacy_files_build_nothing() {
    let (state, text) = saved();
    let load = |slot, state: &str, cars: &str| Lot::restore(OWNER, slot, state, Some(cars)).err();
    assert_eq!(load(5, &state, &text), None);
    for bad in [
        String::new(),
        text[..text.len() - 1].to_string(),
        text[..text.len() / 2].to_string(),
        text.replace("tint -1", "tint -2"),
        resum(&text, "tint -1", "tint x"),
        resum(&text, "items 3", "items 4"),
        resum(&text, "items 3", "items 999"),
        resum(&text, "bay0 ", "bay100 "),
        resum(&text, "bay0 ", "bay00 "),
        resum(&text, "dirt 3f0ccccd", "dirt 7fc00000"),
        resum(&text, "\n", "\nextra\n"),
        " ".repeat(300 * 1024),
    ] {
        assert_eq!(load(5, &state, &bad), Some(Error::Damaged), "{bad:.80}");
    }
    let twice = resum(&text, "lot-rt", "lot-rt");
    let row = twice.lines().last().unwrap().to_string() + "\n";
    assert_eq!(
        load(5, &state, &resum(&twice, &row, &(row.clone() + &row))),
        Some(Error::Damaged)
    );
    assert_eq!(load(6, &state, &text), Some(Error::Stale), "another slot");
    let other = Owner {
        profile: 1,
        ..OWNER
    };
    assert_eq!(
        Lot::restore(other, 5, &state, Some(&text)).err(),
        Some(Error::Stale)
    );
    assert_eq!(
        load(5, &state, "larp-lot 1\ncontainer a\nbays 50\n"),
        Some(Error::Legacy)
    );
    for bad in ["l lot 60\n", "l lot\n", "l lot 50\nl lot 50\n"] {
        assert_eq!(load(5, bad, &text), Some(Error::Damaged));
    }
}

#[test]
fn a_car_without_parts_round_trips() {
    let mut lot = owned(5);
    let mut out = Vec::new();
    let bare = Look {
        items: Items::default(),
        ..look()
    };
    park(&mut lot, 1, CAR, &bare, &mut out);
    let back = Lot::restore(OWNER, 5, &lot.state_line(), Some(&lot.cars_text())).unwrap();
    assert_eq!(back.parked().next().unwrap().1, &bare);
}

#[test]
fn other_state_lines_and_an_unowned_lot() {
    let (_, text) = saved();
    let v7 = "a fac10001 0\nl lot 50 # parking lot, 1 cars parked\n";
    assert_eq!(
        Lot::restore(OWNER, 5, v7, Some(&text))
            .unwrap()
            .parked()
            .len(),
        1
    );
    // Overwriting a slot without a lot drops the old cars for good.
    let mut none = Lot::restore(OWNER, 5, "", Some(&text)).unwrap();
    assert_eq!((none.bays(), none.parked().len()), (0, 0));
    assert!(!none.cars_text().contains("lot-rt"));
    let catalog = Catalog::bundled();
    none.buy(
        at(0),
        LOT_ROW,
        &Config::new(&catalog),
        &mut wallet(),
        Prices::Free,
    )
    .unwrap();
    assert_eq!(none.parked().len(), 0);
}

#[test]
fn cars_beyond_the_paid_capacity_wait_for_the_expansion() {
    let (_, text) = saved();
    let far = resum(&text, "bay0 ", "bay99 ");
    let mut lot = Lot::restore(OWNER, 5, "l lot 50\n", Some(&far)).unwrap();
    assert_eq!(lot.parked().len(), 0);
    assert_eq!(lot.cars_text(), far);
    let catalog = Catalog::bundled();
    lot.buy(
        at(0),
        MORE_ROW,
        &Config::new(&catalog),
        &mut wallet(),
        Prices::Free,
    )
    .unwrap();
    assert_eq!(lot.parked().next().unwrap().0, 99);
}

#[test]
fn an_owned_lot_without_its_file_is_an_empty_lot_as_in_v7() {
    // v7 writes the file at every save of the title, so a state with bays and no file is a
    // lot that never got one. It loads empty and usable, never as an error that would leave
    // the player without the lot he bought.
    let empty = Lot::restore(OWNER, 5, "l lot 50\n", None).unwrap();
    assert_eq!((empty.bays(), empty.parked().len()), (50, 0));
    assert!(Lot::restore(OWNER, 5, "", None).is_ok());
}
