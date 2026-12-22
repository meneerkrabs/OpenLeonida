//! One verified owner. No native implementation, callbacks or global state.
use crate::{Error, Funds};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Session {
    pub profile: u64,
    pub generation: u64,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Snapshot {
    pub session: Session,
    pub funds: Funds,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum WriteError {
    /// Known not to have changed anything.
    Refused,
    /// A mutation may have happened. Never retry or blindly compensate.
    Uncertain,
}

/// The provider must pin the payer and generation, compare the pre-image,
/// and return an independently verified post-image. A missing outcome after
/// dispatch is Uncertain. A ped-money probe alone cannot meet this contract.
pub trait MuutatieAdapter {
    fn read(&mut self) -> Result<Snapshot, Error>;
    fn compare_write(&mut self, expected: Snapshot, target: Funds) -> Result<Snapshot, WriteError>;
}

pub struct TestFunds(pub(super) Snapshot);
impl MuutatieAdapter for TestFunds {
    fn read(&mut self) -> Result<Snapshot, Error> {
        Ok(self.0)
    }
    fn compare_write(&mut self, expected: Snapshot, target: Funds) -> Result<Snapshot, WriteError> {
        if self.0 != expected {
            return Err(WriteError::Refused);
        }
        self.0.funds = target;
        Ok(self.0)
    }
}
