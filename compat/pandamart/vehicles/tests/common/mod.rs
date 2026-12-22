use pandamart_core::Config;
use pandamart_vehicles::*;
use pandamart_wallet::Wallet;

pub const OWNER: Owner = Owner {
    profile: 77,
    generation: 1,
    actor: [7, 9],
    inventory: 0xc000_0001,
};
pub fn at(ms: u64) -> Frame {
    Frame { owner: OWNER, ms }
}
pub fn guid(low: u32) -> Guid {
    [0x8000_0000, 1, 100, low]
}
pub fn site() -> Site {
    Site {
        property: 17,
        holder: guid(21),
        garage: guid(22),
        capacity: 3,
        blocked: 0,
    }
}
pub fn fleet() -> Garage {
    Garage::new(OWNER, Wallet::new(77), &[site()]).unwrap()
}
pub fn title(_: u32) -> Option<TitlePrice> {
    Some(TitlePrice::Cash(250))
}
pub fn buy(g: &mut Garage, cfg: &Config<'_>, time: u64, n: u32) -> Record {
    let plan = g.plan(at(time), cfg, "bmx", &title).unwrap();
    let item = plan.parked(guid(n), 1);
    g.buy(at(time), cfg, &title, plan.added(guid(n), 1), item)
        .unwrap();
    item
}
