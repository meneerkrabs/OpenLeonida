// Adapted from PandaMart v7 (c) 2026 Leering, MIT. See ../../LICENSE-PandaMart-MIT.txt.
use crate::{Chip, Group, Item, Tab};
use core::fmt::{self, Display, Formatter};
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Photo {
    pub folder: &'static str,
    pub key: u32,
    pub inside: bool,
}
impl Display for Photo {
    fn fmt(&self, f: &mut Formatter<'_>) -> fmt::Result {
        write!(
            f,
            "{}/{:08x}{}.png",
            self.folder,
            self.key,
            if self.inside { "-inside" } else { "" }
        )
    }
}
impl Display for Chip {
    fn fmt(&self, f: &mut Formatter<'_>) -> fmt::Result {
        match *self {
            Self::Dollars(v) => {
                let mut step = 1;
                while v / step >= 1000 {
                    step *= 1000;
                }
                write!(f, "${}", v / step)?;
                while step > 1 {
                    step /= 1000;
                    write!(f, ",{:03}", v / step % 1000)?;
                }
                Ok(())
            }
            Self::Free => f.write_str("Free"),
            Self::NoCharge => f.write_str("No charge"),
            Self::Checkout => f.write_str("Price at checkout"),
            Self::Yours => f.write_str("Yours"),
            Self::State(s) => f.write_str(s),
            Self::Count(n, total) => write!(f, "{n} of {total}"),
        }
    }
}
impl Group {
    pub fn count_line(self, n: usize) -> impl Display {
        let clause = match self.name() {
            "Private transport" => "Your driver is discreet.",
            "Cars" => "Clean papers, unclear history.",
            "Motorcycles & bicycles" => "Light, quick, forgettable.",
            "Trucks, vans & service" => "Nobody looks twice at a van.",
            "Boats" => "The sea keeps no records.",
            "Helicopters" => "Airspace by arrangement.",
            "Planes" => "Flight plans are optional.",
            "Garages" => "Roller doors. No questions.",
            "Homes" => "The neighbours do not ask questions.",
            "Businesses" => "Every one of them legitimate.",
            "Empire" => "The less said, the better.",
            "Bodyguards" => "They do not discuss their work.",
            "Medical cover" => "We make house calls. In reverse.",
            "Arms dealer" => "Dress to kill.",
            "Bribes" => "Strictly donations.",
            "Predators" => "Upper homes. House-trained.",
            "Cats" => "Any home. Ask the cat.",
            "Dogs" => "Any home. Loyalty included.",
            "Birds" => "Upper homes. Mind the gossip.",
            "Reptiles" => "Upper homes. Cold-blooded.",
            "Exotics" => "Upper homes. Unusual guests.",
            _ => "Available on request.",
        };
        core::fmt::from_fn(move |f| write!(f, "{n} listed. {clause}"))
    }
}
impl Tab {
    pub fn hint(&self) -> Option<&'static str> {
        match self.name {
            "Pets" => Some(
                "Cats and dogs for every home. Other pets need an upper or luxury home. Choose a pet, then choose its home.",
            ),
            "Homes" => Some(
                "Find the airfield under Garages. Hold Y at the door of a home you own to go in.",
            ),
            "Businesses" => Some(
                "Own a business to open the Drugs tab. BuckMe pays daily. Hold Y at a storefront to collect early, or buy PandaMart itself.",
            ),
            "Drugs" => Some(
                "Operations make stock as game time passes. Load it at the door and sell it to a buyer.",
            ),
            "Bribes" => Some(
                "Arrangements with the police, paid by the job. Some prices depend on your wanted level or the distance to your map marker.",
            ),
            "Guards" => Some("Hire up to three bodyguards for your personal protection."),
            "Services" => Some(
                "Book a chauffeur or helicopter, get PandaMed Platinum cover, or call the arms dealer for weapons and luxury clothing.",
            ),
            _ => None,
        }
    }
}
impl Item {
    pub fn pitch(&self) -> Option<&'static str> {
        match self.key {
            0x01c6_75fb => {
                Some("A penthouse with a view of everything and a lift that sees nothing.")
            }
            0x16aa_abe0 => Some("The rate is weekly. The guest book is blank."),
            0x242f_09fb => {
                Some("A sea view, thin walls and neighbours who have learned not to listen.")
            }
            0x2bfc_1c7d => {
                Some("Waterfront adjacent. The neighbours do not ask questions. Neither do we.")
            }
            0x504d_4801 => Some("The pool is private. The flamingo stays."),
            0x504d_4802 => Some("The neighbours already have a story for you."),
            0x504d_4803 => Some("No check-out time. No forwarding address."),
            0x504d_4805 => Some("Pool out back. Ocean just beyond it."),
            0x504d_4806 => Some("Upstairs in Little Cuba. The previous tenant left the computer."),
            0x504d_4804 => Some("The bar stays. The regulars have other plans."),
            0x398a_64a7 => Some("A quiet street. It stays quiet."),
            0x3bbf_01dd => Some("Modest, private, and a long way from anyone who might ask."),
            0x5c9c_70e7 => {
                Some("A doorman, a concierge, and a shared understanding that you were never here.")
            }
            0x85e7_36e9 => Some("The motel's best room. The management remembers nothing."),
            0xcb30_8c9e => Some("Sand at the door and nobody within shouting distance."),
            0x4d4a_6161 => Some("A steady trade and very tidy books."),
            0xea17_bc53 => Some("Cars come out clean. So does everything else."),
            0x58b6_a980 => Some("By the water. The regulars have short memories."),
            0xd77b_c105 => Some("Out in the Keys, where nobody gives their real name."),
            0x58e5_6bff => Some("Loyal customers and no paperwork worth reading."),
            0x9d02_47d1 => Some("The cash is counted in the back room, twice."),
            0x23c5_7523 => Some("Entertainment for adults. Discretion for the owner."),
            0xe3e0_0000 => Some("A trailer with excellent ventilation and no visitors."),
            0xe3e0_0010 => Some("Agriculture, broadly speaking."),
            0xe3e0_0020 => Some("Storage and distribution. The inventory is not itemised."),
            0xe3e0_0030 => Some("Chemistry, practised a long way from town."),
            0xe3e0_0040 => Some("Imports arrive by sea. Customs are not involved."),
            0xe3e0_0050 => Some("The night shift keeps its own books."),
            0xe3e0_0060 => Some("On paper, the mill deals exclusively in timber."),
            0xe3e0_fff0 => Some("Your interests at a glance. Keep this page to yourself."),
            0x4252_0001 => {
                Some("A donation to the right people. Your record is tidied accordingly.")
            }
            0x4252_0002 => Some("A period of quiet, arranged in advance."),
            0x4252_0003 => {
                Some("The road is cleared for you, as it would be for any visiting dignitary.")
            }
            0x4247_0001 => Some("Large, polite and very hard to get past."),
            0x4247_0002 => Some("A professional detail. They never ask why."),
            0x4247_0003 => Some("Former employers unnamed. References unavailable."),
            0x4352_5553 => Some("Beta No Refunds."),
            0x20be_ddd0 => Some("Larger, quieter, and moored wherever you prefer."),
            0xd7be_a08e => Some("For the client who finds dry land a little crowded."),
            0x504c_00ff => Some("Security is visible. The paperwork is not."),
            0xfac1_0001 => None,
            _ => match self.group {
                Group::Garages => {
                    Some("No curious neighbours. What you keep inside is your business.")
                }
                Group::Cars => Some("Low mileage. Any earlier mileage is not discussed."),
                Group::Bikes => Some("Light, quick, and easy to lose in traffic."),
                Group::Trucks => {
                    Some("Nobody looks twice at a working vehicle. That is rather the point.")
                }
                Group::Boats => Some("Moored where you like. Logged nowhere."),
                _ => None,
            },
        }
    }
    pub fn photo(&self) -> Option<Photo> {
        use Group::*;
        let folder = match self.group {
            Vehicles | Other => return None,
            Empire if self.key == 0xe3e0_fff0 => return None,
            Homes | Garages | Businesses | Empire => "buildings",
            Guards => "guards",
            Bribes => "bribes",
            Medical => "insurance",
            Transport => "rides",
            Predators | Cats | Dogs | Birds | Reptiles | Exotics => "pets",
            _ => "vehicles",
        };
        Some(Photo {
            folder,
            key: if self.group == Dealer {
                0x3c1d_32da
            } else {
                self.key
            },
            inside: false,
        })
    }
    pub fn fallback(&self) -> Option<Photo> {
        let key = match self.key {
            0x5254_0001 => 0x85d6_6b73,
            0x5254_0002 => 0x1573_4375,
            _ => return None,
        };
        Some(Photo {
            key,
            folder: "vehicles",
            inside: false,
        })
    }
    pub fn interior(&self) -> Option<Photo> {
        let mut photo = self.photo()?;
        if photo.folder != "buildings" {
            return None;
        }
        if self.key == 0x504d_4901 {
            photo.key = 0x504d_4903;
        } else {
            photo.inside = true;
        }
        Some(photo)
    }
}
use crate::{App, Focus, Order, Page, Shop, TABS};
impl App {
    /// A gated tab has an explanation, not a selectable placeholder.
    pub fn hint(&self, s: &Shop) -> Option<&'static str> {
        if self.page() != Page::Home {
            return None;
        }
        let tab = &TABS[self.tab()];
        match s.groups(self.tab()).count() {
            0 if tab.name == "Drugs" => Some(
                "These are offered to business owners only. Buy a business first, and the operations show here.",
            ),
            0 => Some("Nothing on offer here at present."),
            1 | 2 => tab.hint(),
            _ if tab.name == "Services" => tab.hint(),
            _ => None,
        }
    }
    /// Raw label of the selected control. The row carries its quote separately.
    pub fn label<'a>(&'a self, s: &'a Shop) -> Option<&'a str> {
        Some(match self.selected()? {
            Focus::Group(g, _) => g.name(),
            Focus::Price => "Price",
            Focus::FullList => "The full list",
            Focus::Sort => "Sort",
            Focus::Listing(key) => s.title(key)?,
            Focus::Button(b)
                if self.page() == Page::Item(crate::detail::AIRFIELD)
                    && b.target == crate::Target::Open =>
            {
                s.title(b.key)?
            }
            Focus::Button(b) => b.label,
            Focus::Order(_) => "Sort by",
            Focus::Search(..) if self.query().is_empty() => "Search",
            Focus::Search(..) => self.query(),
            Focus::Bay(id) => s.cars()?.iter().find(|c| c.id() == id)?.name,
        })
    }
    /// Value of a settings row; never substitute it for a live item price.
    pub fn value(&self) -> Option<&'static str> {
        Some(match self.selected()? {
            Focus::Sort => {
                if self.by_price() {
                    "By price"
                } else {
                    "A to Z"
                }
            }
            Focus::Price => {
                if self.free() {
                    "Free"
                } else {
                    "Game's price"
                }
            }
            Focus::Order(Order::Bay) => "Bay",
            Focus::Order(Order::Model) => "Model",
            Focus::Order(Order::Plate) => "Plate",
            _ => return None,
        })
    }
}
impl Shop<'_> {
    /// Candidate paths only. No filesystem reads; a missing thumbnail is not a missing item.
    pub fn photos(&self, key: u32) -> impl Iterator<Item = Photo> {
        let candidates = if let Some(i) = self.item(key) {
            [i.photo(), i.fallback().or_else(|| i.interior()), None]
        } else if let Some(owner) = self
            .detail(key, false)
            .and_then(|d| d.parent)
            .and_then(|id| self.item(id))
        {
            let dedicated = |folder| {
                Some(Photo {
                    folder,
                    key,
                    inside: false,
                })
            };
            if owner.group == Group::Boats {
                [dedicated("vehicles"), None, None]
            } else {
                [dedicated("buildings"), owner.interior(), owner.photo()]
            }
        } else {
            [None; 3]
        };
        candidates.into_iter().flatten()
    }
    pub fn pitch(&self, key: u32) -> Option<&'static str> {
        if let Some(i) = self.item(key) {
            return i.pitch();
        }
        match self.detail(key, false)?.name {
            "Crew" => Some("Discreet crew. They saw nothing, on every voyage."),
            "Deck" => Some("Furniture for the decks, delivered without a manifest."),
            "Customize" => Some("Improvements, fitted without a planning application."),
            _ => None,
        }
    }
}
impl crate::Detail {
    /// A repeatable listing keeps its price. Do not duplicate an ownership chip.
    pub fn ownership(&self) -> Option<impl Display> {
        let count = self.count;
        (count > 0 && self.chip != Chip::Yours).then_some(fmt::from_fn(move |f| {
            f.write_str("Yours")?;
            if count > 1 {
                write!(f, " x{count}")?;
            }
            Ok(())
        }))
    }
}
impl Display for crate::Row {
    fn fmt(&self, f: &mut Formatter<'_>) -> fmt::Result {
        f.write_str(self.label)?;
        if matches!(self.key, 0x4252_0001..=0x4252_0003 | 0xe3e0_fff0)
            && self.target == crate::Target::Ask
            && let Some(v) = self.price
        {
            write!(f, " {}", Chip::Dollars(v))?;
        }
        Ok(())
    }
}
