// The two records of v7: the mod state lines (matched to the save's cash) and the lot file.
use crate::*;
use std::fmt::Write;

/// The largest lot file read: 100 parked and no more.
const MAX_TEXT: usize = 256 * 1024;

// Accidental damage only, not authentication.
fn checksum(body: &str) -> u32 {
    body.bytes().fold(0x811c_9dc5, |h, b| {
        (h ^ u32::from(b)).wrapping_mul(0x0100_0193)
    })
}

impl Lot {
    /// v7's state line. Empty while the lot is not owned.
    pub fn state_line(&self) -> String {
        if self.bays == 0 {
            String::new()
        } else {
            format!("l lot {}\n", self.bays)
        }
    }

    /// The car records, including one still being parked. A lot that is not owned writes no
    /// cars, so overwriting a slot cannot revive an old lot's cars.
    pub fn cars_text(&self) -> String {
        self.text(self.park.as_ref())
    }

    /// The same records for the slot the title just saved, without a car still being parked
    /// (v7 `saved`): until it is in its bay it is a street car the save does not hold.
    pub fn slot_text(&self) -> String {
        self.text(None)
    }

    fn text(&self, parking: Option<&lot::Park>) -> String {
        let mut body = format!("{} {}\n", self.owner.profile, self.slot);
        if self.bays > 0 {
            for c in self.cars.iter().chain(&self.reserved) {
                c.look.write_line(c.bay, &mut body);
            }
            if let Some(p) = parking {
                p.look.write_line(p.bay, &mut body);
            }
        }
        let mut out = String::new();
        writeln!(out, "PML1 {:08x}", checksum(&body)).unwrap();
        out + &body
    }

    /// The read-back check after `Persist`.
    pub fn verify(&self, read_back: &str) -> bool {
        read_back == self.cars_text()
    }

    /// A load of `slot`. `state` is that save's mod state (other owners' lines are skipped);
    /// `cars` is its lot file, `None` if there is none. As v7 (`restore_cars`), a state that
    /// owns the lot without its file is an empty lot: v7 writes the file at every save of the
    /// title, so this is a lot that never got one, not a lost one. A file that is there but
    /// torn or altered is `Damaged`. An error builds nothing, so a file is never overwritten
    /// from a partial read. The caller gives every load a fresh generation; handles are never
    /// restored.
    pub fn restore(owner: Owner, slot: u64, state: &str, cars: Option<&str>) -> Result<Lot, Error> {
        let mut lot = Lot::new(owner);
        lot.slot = slot;
        let mut rows = state
            .lines()
            .filter(|l| l.split(' ').take(2).eq(["l", "lot"]));
        if let Some(row) = rows.next() {
            // v7 appends a `#` comment with the parked count.
            lot.bays = match row.split('#').next().unwrap_or("").trim_end() {
                "l lot 50" => FIRST_BAYS,
                "l lot 100" => MOST_BAYS,
                _ => return Err(Error::Damaged),
            };
        }
        if rows.next().is_some() {
            return Err(Error::Damaged);
        }
        let Some(text) = cars.filter(|_| lot.bays > 0) else {
            return Ok(lot);
        };
        if text.starts_with("larp-lot ") {
            return Err(Error::Legacy);
        }
        if text.len() > MAX_TEXT {
            return Err(Error::Damaged);
        }
        let (header, body) = text.split_once('\n').ok_or(Error::Damaged)?;
        if header != format!("PML1 {:08x}", checksum(body)) || !body.ends_with('\n') {
            return Err(Error::Damaged);
        }
        let mut lines = body.split_inclusive('\n');
        if lines.next() != Some(format!("{} {slot}\n", owner.profile).as_str()) {
            return Err(Error::Stale);
        }
        let mut used = [false; MOST_BAYS];
        let mut again = String::new();
        for line in lines {
            let (bay, look) = Look::read_line(line).ok_or(Error::Damaged)?;
            again.clear();
            look.write_line(bay, &mut again);
            if again != line
                || !look.finite()
                || look.model == 0
                || bay >= MOST_BAYS
                || std::mem::replace(&mut used[bay], true)
            {
                return Err(Error::Damaged);
            }
            let car = lot::Car {
                bay,
                look,
                made: None,
                loose: false,
            };
            if bay < lot.bays {
                lot.cars.push(car);
            } else {
                lot.reserved.push(car);
            }
        }
        Ok(lot)
    }
}
