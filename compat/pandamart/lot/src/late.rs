/// Creation jobs that were given up while still running. Only their late result is deleted,
/// once: a repeated result of an accepted creation is never a reason to delete a car.
#[derive(Clone, Copy, Default)]
pub(crate) struct Late([u64; 4]);

impl Late {
    pub(crate) fn drop_job(&mut self, job: u64) {
        self.0.rotate_right(1);
        self.0[0] = job;
    }
    /// Job numbers start at 1.
    pub(crate) fn take(&mut self, job: u64) -> bool {
        let found = self.0.iter_mut().find(|j| job != 0 && **j == job);
        found.map(|j| *j = 0).is_some()
    }
}
