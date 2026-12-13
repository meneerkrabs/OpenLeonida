"""Per-process, data-only snapshots for menu_search. No executable loading or console I/O."""
from dataclasses import asdict, dataclass
import hashlib
import json
from threading import RLock
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from menu_index import MenuIndex

DESCRIPTIONS = {
    'menu_version': 'Show the active menu_search catalog revision and rollback availability.',
    'menu_validate': 'Parse disk tables without activating them. Use revision with menu_reload.',
    'menu_reload': 'Activate validated disk tables for menu_search. Pass the candidate revision from menu_validate.',
    'menu_health': 'Check whether the disk catalog is valid and matches the active catalog.',
    'menu_rollback': 'Restore the previous menu_search catalog once. Pass the active revision from menu_version.',
}
MUTATIONS = {'menu_reload', 'menu_rollback'}
REQUIRED = ('places','secrets','vehicle_spawn','outfit_names','settings')

@dataclass(frozen=True)
class Snapshot:
    index: 'MenuIndex'
    revision: str
    entries: int

    @classmethod
    def parse(cls, loader):
        index = loader()
        bad = [k for k in REQUIRED if k not in index.datasets or not index.datasets[k].count]
        if bad:
            raise ValueError('Missing or invalid catalog sections: ' + ', '.join(bad))
        rows = [asdict(item) for item in index.search()]
        raw = json.dumps(rows, sort_keys=True, separators=(',', ':')).encode()
        return cls(index, hashlib.sha256(raw).hexdigest(), len(rows))

class Catalog:
    def __init__(self):
        self.lock = RLock()
        self.active = self.previous = None

    def index(self, loader):
        with self.lock:
            if self.active is None:
                self.active = Snapshot.parse(loader)
            return self.active.index

    def invoke(self, name, args, loader):
        required = {'expected_revision'} if name in MUTATIONS else set()
        if not isinstance(args, dict) or set(args) != required:
            raise ValueError('Expected only: ' + ', '.join(sorted(required)))
        scope = dict(scope='host.menu_search', lifetime='server_process', ps5_changed=False, ps5_version=None)
        with self.lock:
            if name == 'menu_validate':
                candidate = Snapshot.parse(loader)
                return dict(scope, revision=candidate.revision, entries=candidate.entries, activated=False)
            if name == 'menu_health':
                try:
                    disk = Snapshot.parse(loader)
                except ValueError as exc:
                    return dict(scope, disk_valid=False, error=str(exc), active_available=self.active is not None)
                return dict(scope, disk_valid=True, disk_revision=disk.revision,
                            active_available=self.active is not None, matches_active=None if self.active is None else disk.revision == self.active.revision)
            changed = False
            if name == 'menu_reload':
                candidate = Snapshot.parse(loader)
                if candidate.revision != args['expected_revision']:
                    raise ValueError('Disk revision mismatch; validate again')
                if self.active is None or self.active.revision != candidate.revision:
                    self.previous, self.active = self.active, candidate
                    changed = True
            elif name == 'menu_rollback':
                if not self.previous or self.active is None or self.active.revision != args['expected_revision']:
                    raise ValueError('No previous snapshot or active revision mismatch')
                self.active, self.previous = self.previous, None
                changed = True
            else:
                self.index(loader)
            assert self.active is not None
            return dict(scope, revision=self.active.revision, entries=self.active.entries,
                        previous_revision=self.previous.revision if self.previous else None, changed=changed)
