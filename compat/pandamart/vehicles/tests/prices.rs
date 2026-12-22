use pandamart_core::{Catalog, Config};
use pandamart_vehicles::*;

#[test]
fn no_price_guess_for_unknown_title_records() {
    let cat = Catalog::bundled();
    let mut cfg = Config::new(&cat);
    let missing = |_: u32| None;
    for key in ["jet", "buzzard", "ambulance", "firetruk"] {
        assert_eq!(quote(&cfg, key, &missing).map(|q| q.price), Ok(5400));
    }
    assert_eq!(quote(&cfg, "banshee", &missing), Err(Error::NoPrice));
    assert_eq!(quote(&cfg, "cat", &missing), Err(Error::Unknown));
    assert_eq!(
        quote(&cfg, "submersible", &missing).unwrap().price,
        5_250_000
    );
    assert_eq!(quote(&cfg, "dibnah", &missing).unwrap().price, 6_000_000);
    let game = |id: u32| (id == 0x7a06_8821).then_some(TitlePrice::Cash(67_000));
    let q = quote(&cfg, "FuRiA", &game).unwrap();
    assert_eq!(
        (q.spec, q.model, q.price),
        (0x7a06_8821, 0x53a3_f4ae_497e_0c3b, 67_000)
    );
    // The page doesn't identify a model. Only an explicit provider may do so.
    let identified = |_: u32| Some(TitlePrice::GreenSportsCar);
    assert_eq!(quote(&cfg, "banshee", &identified).unwrap().price, 34_750);
    cfg.parse(
        "[vehicles]\nunsold_vehicle=8000\nfuria=0\njet=7",
        &mut |_| {},
    );
    assert_eq!(quote(&cfg, "FURIA", &game).unwrap().price, 0);
    assert_eq!(quote(&cfg, "towtruck", &missing).unwrap().price, 8000);
    assert_eq!(quote(&cfg, "jet", &missing).unwrap().price, 7);
}
