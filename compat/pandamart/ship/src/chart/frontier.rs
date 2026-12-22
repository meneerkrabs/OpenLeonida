//! One indexed min-heap for the entire search. Cell IDs are always chart
//! indices, never page offsets, including in the tie breaker and parents.
use super::{BLOCKED, COUNT, HEIGHT, WIDTH, cost, reachable_step};
use crate::Error;

const SIDE: usize = 8;
const PAGE: usize = SIDE * SIDE;
const PAGES: usize = 32;
const ACROSS: usize = WIDTH.div_ceil(SIDE);
const TILES: usize = ACROSS * HEIGHT.div_ceil(SIDE);
pub(super) const CELLS: usize = PAGES * PAGE;
const NONE: u16 = u16::MAX;
const _: () = {
    assert!(COUNT < NONE as usize);
    assert!(CELLS < NONE as usize);
    assert!(PAGES < u8::MAX as usize);
};

pub(super) struct Frontier {
    pages: [u8; TILES],
    used: usize,
    best: [u32; CELLS],
    parent: [u16; CELLS],
    position: [u16; CELLS],
    heap: [u16; CELLS],
    len: usize,
    goal: usize,
}

impl Default for Frontier {
    fn default() -> Self {
        Self {
            pages: [u8::MAX; TILES],
            used: 0,
            best: [0; CELLS],
            parent: [0; CELLS],
            position: [0; CELLS],
            heap: [0; CELLS],
            len: 0,
            goal: 0,
        }
    }
}

impl Frontier {
    pub(super) fn reset(&mut self) {
        self.pages.fill(u8::MAX);
        self.used = 0;
        self.len = 0;
    }

    pub(super) fn tiles(&self) -> usize {
        self.used
    }

    fn tile(id: usize) -> usize {
        (id / WIDTH / SIDE) * ACROSS + (id % WIDTH / SIDE)
    }

    // Only called on mapped cells. Storing global IDs needs no inverse map.
    fn slot(&self, id: usize) -> usize {
        let page = self.pages[Self::tile(id)];
        debug_assert_ne!(page, u8::MAX);
        page as usize * PAGE + (id / WIDTH % SIDE) * SIDE + id % WIDTH % SIDE
    }

    pub(super) fn parent(&self, id: usize) -> usize {
        self.parent[self.slot(id)] as usize
    }

    fn key(&self, i: usize) -> (u64, u32, usize) {
        let id = self.heap[i] as usize;
        let g = self.best[self.slot(id)];
        // Widen before adding the estimate; g itself is checked in expand.
        (u64::from(g) + u64::from(cost(id, self.goal)), g, id)
    }

    fn set(&mut self, i: usize, id: usize) {
        self.heap[i] = id as u16;
        let slot = self.slot(id);
        self.position[slot] = i as u16;
    }

    fn swap(&mut self, i: usize, j: usize) {
        let a = self.heap[i];
        self.set(i, self.heap[j] as usize);
        self.set(j, a as usize);
    }

    fn relax(&mut self, id: usize, parent: usize, g: u32) -> Result<(), Error> {
        let tile = Self::tile(id);
        if self.pages[tile] == u8::MAX {
            if self.used == PAGES {
                return Err(Error::PlannerCapacity);
            }
            self.pages[tile] = self.used as u8;
            let base = self.used * PAGE;
            self.best[base..base + PAGE].fill(u32::MAX);
            self.used += 1;
        }
        let slot = self.slot(id);
        if g >= self.best[slot] {
            return Ok(());
        }
        let mut i = if self.best[slot] == u32::MAX {
            // Exactly one queue slot per discovered cell. No stale entries.
            let i = self.len;
            if i == CELLS {
                return Err(Error::PlannerCapacity);
            }
            self.set(i, id);
            self.len += 1;
            i
        } else {
            // Octile is consistent: a popped cell can never improve.
            debug_assert_ne!(self.position[slot], NONE);
            self.position[slot] as usize
        };
        self.best[slot] = g;
        self.parent[slot] = parent as u16;
        while i > 0 {
            let up = (i - 1) / 2;
            if self.key(up) <= self.key(i) {
                break;
            }
            self.swap(up, i);
            i = up;
        }
        Ok(())
    }

    fn pop(&mut self) -> Result<usize, Error> {
        if self.len == 0 {
            return Err(Error::Waypoint(BLOCKED));
        }
        let id = self.heap[0] as usize;
        let slot = self.slot(id);
        self.position[slot] = NONE;
        self.len -= 1;
        if self.len > 0 {
            self.set(0, self.heap[self.len] as usize);
            let mut i = 0;
            while 2 * i + 1 < self.len {
                let mut child = 2 * i + 1;
                if child + 1 < self.len && self.key(child + 1) < self.key(child) {
                    child += 1;
                }
                if self.key(i) <= self.key(child) {
                    break;
                }
                self.swap(i, child);
                i = child;
            }
        }
        Ok(id)
    }

    pub(super) fn start(&mut self, start: usize, goal: usize) -> Result<(), Error> {
        self.goal = goal;
        self.relax(start, start, 0)
    }

    /// One pop and at most eight neighbours, including on ragged edge tiles.
    pub(super) fn expand(&mut self) -> Result<bool, Error> {
        let at = self.pop()?;
        if at == self.goal {
            return Ok(true);
        }
        let spent = self.best[self.slot(at)];
        let (x, y) = (at % WIDTH, at / WIDTH);
        for row in y.saturating_sub(1)..=(y + 1).min(HEIGHT - 1) {
            for col in x.saturating_sub(1)..=(x + 1).min(WIDTH - 1) {
                let next = row * WIDTH + col;
                if next != at && reachable_step(at, next) {
                    let g = spent
                        .checked_add(cost(at, next))
                        .ok_or(Error::PlannerCapacity)?;
                    self.relax(next, at, g)?;
                }
            }
        }
        Ok(false)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn full_heap_decreases_in_place_and_orders_by_global_id() {
        let mut queue = Frontier::default();
        // 16 x 2 complete pages, assigned backwards. Test the queue alone,
        // independently of which cells the survey permits for navigation.
        let mut expected = Vec::new();
        for row in (0..16).rev() {
            for col in (0..128).rev() {
                let id = row * WIDTH + col;
                queue.relax(id, 0, 5000).unwrap();
                let g = (id % 17) as u32;
                expected.push((g + cost(id, 0), g, id));
            }
        }
        assert_eq!(queue.len, 2048);
        assert_eq!(queue.tiles(), 32);
        assert_eq!(queue.relax(128, 0, 1), Err(Error::PlannerCapacity));
        for &(_, g, id) in &expected {
            queue.relax(id, 1, g).unwrap();
            queue.relax(id, 2, g).unwrap(); // ties must not replace the parent
            assert_eq!(queue.parent(id), 1);
        }
        assert_eq!(queue.len, 2048);
        expected.sort_unstable();
        for (_, _, id) in expected {
            assert_eq!(queue.pop(), Ok(id));
        }
        assert_eq!(queue.pop(), Err(Error::Waypoint(BLOCKED)));
    }
}
