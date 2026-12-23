//! Single-writer host sidecars. No loader callbacks or title filesystem access.
use crate::{Funds, Kind, Wallet};
use std::{
    fmt::Write as _,
    fs,
    io::{self, ErrorKind, Read, Write},
    path::{Path, PathBuf},
};
mod decode;

const KEEP: usize = 40;
const WINDOW_MS: u64 = 60_000;
const MAX_BYTES: u64 = 2 * 1024 * 1024;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Loaded {
    New,
    Current,
    Earlier,
    Unmatched,
}

pub(super) struct Point {
    ms: u64,
    total: u64,
    text: String,
}

fn total(f: Funds) -> u64 {
    u64::from(f.cash) + u64::from(f.buckme)
}

// FNV-1a for accidental file damage, not authentication.
fn checksum(text: &str) -> u32 {
    text.bytes().fold(0x811c9dc5, |h, b| {
        (h ^ u32::from(b)).wrapping_mul(0x01000193)
    })
}

impl Wallet {
    pub fn path(dir: &Path, profile: u64) -> PathBuf {
        dir.join(format!("wallet-{profile:016x}.pmw"))
    }

    fn encode(&self) -> String {
        let mut text = format!(
            "state {} {} {} {}\n",
            self.funds.cash,
            self.funds.buckme,
            self.orders.len(),
            self.log.len()
        );
        for o in &self.orders {
            writeln!(
                text,
                "order {} {} {} {} {}",
                o.key.name(),
                o.paid.cash,
                o.paid.buckme,
                o.last,
                o.unpaid
            )
            .unwrap();
        }
        for t in &self.log {
            let amount;
            let (action, name) = match &t.kind {
                Kind::Buy(k) => ("buy", k.name()),
                Kind::Sell(k) => ("sell", k.name()),
                Kind::Retire(k, copy, paid) => {
                    writeln!(
                        text,
                        "tx {} retire {} {copy} {} {} {} {} {} {}",
                        t.number,
                        k.name(),
                        paid.cash,
                        paid.buckme,
                        t.before.cash,
                        t.before.buckme,
                        t.after.cash,
                        t.after.buckme
                    )
                    .unwrap();
                    continue;
                }
                Kind::Charge(k) => ("charge", k.name()),
                Kind::Withdraw(n) => {
                    amount = n.to_string();
                    ("withdraw", amount.as_str())
                }
                Kind::Deposit => ("deposit", "-"),
                Kind::Payday => ("payday", "-"),
                Kind::Income => ("income", "-"),
            };
            writeln!(
                text,
                "tx {} {action} {name} {} {} {} {}",
                t.number, t.before.cash, t.before.buckme, t.after.cash, t.after.buckme
            )
            .unwrap();
        }
        text
    }

    /// Explicit idle checkpoint. Times are monotonic milliseconds, not game time.
    pub fn sample(&mut self, ms: u64) -> io::Result<()> {
        self.check_time(ms)?;
        let total = total(self.funds);
        self.samples
            .retain(|p| p.total != total && ms - p.ms <= WINDOW_MS);
        // One extra in case a sample matches the eventual current state.
        if self.samples.len() > KEEP {
            self.samples.pop_back();
        }
        self.samples.push_front(Point {
            ms,
            total,
            text: self.encode(),
        });
        Ok(())
    }

    fn check_time(&self, ms: u64) -> io::Result<()> {
        if self.samples.front().is_some_and(|p| p.ms > ms) {
            return Err(ErrorKind::InvalidInput.into());
        }
        Ok(())
    }

    /// Only the test adapter has file I/O. Never write into a story save directory.
    pub fn save(&self, dir: &Path, ms: u64) -> io::Result<()> {
        self.check_time(ms)?;
        let profile = self.profile();
        let mut body = format!("{profile}\n{}", self.encode());
        for p in self
            .samples
            .iter()
            .filter(|p| ms - p.ms <= WINDOW_MS && p.total != total(self.funds))
            .take(KEEP)
        {
            body.push_str(&p.text);
        }
        let file = format!("PMW1 {:08x}\n{body}", checksum(&body));
        // Never replace an unreadable, wrong-profile or future-version file.
        decode::read(&file, profile, None)?;
        Self::load(dir, profile, None)?;
        let path = Self::path(dir, profile);
        let tmp = path.with_extension("tmp");
        let mut f = fs::File::create_new(&tmp)?;
        let result = (|| {
            f.write_all(file.as_bytes())?;
            f.sync_all()?;
            drop(f);
            fs::rename(&tmp, path)
        })();
        if result.is_err() {
            let _ = fs::remove_file(tmp);
        }
        result
    }

    pub fn load(dir: &Path, profile: u64, observed: Option<u64>) -> io::Result<(Self, Loaded)> {
        let file = match fs::File::open(Self::path(dir, profile)) {
            Err(e) if e.kind() == ErrorKind::NotFound => {
                return Ok((Self::new(profile), Loaded::New));
            }
            other => other?,
        };
        let mut text = String::new();
        file.take(MAX_BYTES + 1).read_to_string(&mut text)?;
        decode::read(&text, profile, observed)
    }

    /// Explicit opt-in only. Keep the damaged original without overwriting a
    /// previous quarantine; never reset an unknown schema or a transport error.
    pub fn recover(dir: &Path, profile: u64) -> io::Result<Self> {
        match Self::load(dir, profile, None) {
            Err(e) if e.kind() == ErrorKind::InvalidData => (),
            Err(e) => return Err(e),
            Ok(_) => return Err(ErrorKind::InvalidInput.into()),
        }
        let path = Self::path(dir, profile);
        fs::hard_link(&path, path.with_extension("bad"))?;
        fs::remove_file(path)?;
        Ok(Self::new(profile))
    }
}
