"""Bounded, offline construction plans for flat Spooner placements."""

import hashlib
import json
import math
import re
from typing import Any

from scene_preview import MAX_ENTRIES, MAX_U64

_TRANSFORM = ('X', 'Y', 'Z', 'Pitch', 'Roll', 'Yaw')
_MODEL = re.compile(r'0x[1-9a-f][0-9a-f]{0,15}')
_REVISION = re.compile(r'[0-9a-f]{64}')
_SURROGATE = re.compile(r'[\ud800-\udfff]')
_REQUIRED = {'handle', 'model', 'label', 'transform', 'scale', 'frozen', 'visible'}
MAX_LAYERS = 128


def _handle(value):
    return type(value) is int and 0 < value <= MAX_U64


def _number(value):
    return ((type(value) is int and -MAX_U64 <= value <= MAX_U64)
            or (type(value) is float and math.isfinite(value)))


def _object_key(value):
    return type(value) is str and 0 < len(value) <= 128


def _snapshot_row(row):
    """Validate and copy a placement, retaining bounded JSON extension fields."""
    remaining_nodes = 128
    remaining_text = 4_096

    def bounded(value, depth=0) -> Any:
        nonlocal remaining_nodes, remaining_text
        remaining_nodes -= 1
        if remaining_nodes < 0 or depth > 8:
            raise ValueError('placement metadata exceeds limits')
        if type(value) is str:
            remaining_text -= len(value)
            if remaining_text >= 0 and not _SURROGATE.search(value):
                return value
        elif value is None or type(value) is bool or _number(value):
            return value
        elif type(value) is list and len(value) <= remaining_nodes:
            return [bounded(item, depth + 1) for item in value]
        elif type(value) is dict and len(value) <= remaining_nodes:
            result = {}
            for key, item in value.items():
                if not _object_key(key):
                    raise ValueError('invalid placement field name')
                bounded(key, depth + 1)
                result[key] = bounded(item, depth + 1)
            return result
        raise ValueError('invalid or oversized placement value')

    if type(row) is not dict:
        raise ValueError('invalid placement')
    row = bounded(row)
    if not _REQUIRED <= row.keys() or not _handle(row['handle']):
        raise ValueError('invalid placement fields or handle')
    model, label, vector = row['model'], row['label'], row['transform']
    if (type(model) is not str or not _MODEL.fullmatch(model)
            or type(label) is not str or not 0 < len(label) <= 256
            or type(vector) is not dict or vector.keys() != set(_TRANSFORM)
            or not all(_number(value) for value in vector.values())
            or not _number(row['scale']) or row['scale'] <= 0
            or any(type(row[key]) is not bool for key in ('frozen', 'visible'))
            or ('collision_proof' in row and type(row['collision_proof']) is not bool)):
        raise ValueError('invalid placement fields')
    return row


def _index(rows, *, existing=None):
    if type(rows) not in (list, tuple) or len(rows) > MAX_ENTRIES:
        raise ValueError('invalid or oversized placement list')
    index = {} if existing is None else existing
    if len(index) + len(rows) > MAX_ENTRIES:
        raise ValueError('too many placements')
    for row in rows:
        copy = _snapshot_row(row)
        handle = copy['handle']
        if handle in index:
            raise ValueError(f'duplicate placement ID: {handle}')
        index[handle] = copy
    return index


def _encode(value):
    return json.dumps(value, sort_keys=True, separators=(',', ':'), allow_nan=False).encode('ascii')


def _diff(before, after, *, layers=None):
    diff = {name: [] for name in ('added', 'removed', 'moved', 'changed')}
    for handle in sorted(before.keys() | after.keys()):
        old, new = before.get(handle), after.get(handle)
        old_layer, new_layer = (None, None) if layers is None else (
            layers[0].get(handle), layers[1].get(handle))
        reclassified = old_layer != new_layer
        if old is None:
            kind, fields = 'added', []
        elif new is None:
            kind, fields = 'removed', []
        else:
            fields = sorted(key for key in old.keys() | new.keys()
                            if key not in old or key not in new
                            or _encode(old[key]) != _encode(new[key]))
            if not fields and not reclassified:
                continue
            kind = 'moved' if fields == ['transform'] and not reclassified else 'changed'
        entry = {'handle': handle, 'before': old, 'after': new, 'fields': fields}
        if layers is not None:
            entry.update(before_layer=old_layer, after_layer=new_layer)
        diff[kind].append(entry)
    return diff


def diff_scenes(before, after):
    """Diff placement lists by source handle, with each bucket sorted by handle.

    A transform-only edit is moved; any other edit is changed, with all edited
    fields reported. List reordering is not a placement edit. No ID is live.
    """
    return _diff(_index(before), _index(after))


def _layer_names(names):
    if not 0 < len(names) <= MAX_LAYERS:
        raise ValueError('invalid number of layers')
    if not all(_object_key(name) and name.isprintable() and name == name.strip()
               for name in names):
        raise ValueError('invalid layer name')
    if len(set(names)) != len(names):
        raise ValueError('duplicate layer name')


def group_layers(placements, layer_by_handle, layers):
    """Group placement copies into explicitly declared layers, including empty layers.

    Every source handle must have exactly one assignment; no layer is inferred.
    Preserve the placement order within each layer.
    """
    if type(layers) not in (list, tuple):
        raise ValueError('invalid layer declarations')
    _layer_names(layers)
    rows = _index(placements)
    if (type(layer_by_handle) is not dict or len(layer_by_handle) != len(rows)
            or not all(_handle(handle) for handle in layer_by_handle)
            or layer_by_handle.keys() != rows.keys()):
        raise ValueError('layer assignments must match placement IDs')
    groups = {name: [] for name in layers}
    for handle, row in rows.items():
        name = layer_by_handle[handle]
        if not _object_key(name) or name not in groups:
            raise ValueError('unknown placement layer')
        groups[name].append(row)
    return groups


def _snapshot_layers(scene):
    if type(scene) is not dict:
        raise ValueError('invalid scene layers')
    _layer_names(scene.keys())
    groups, rows, membership = {}, {}, {}
    for name, placements in scene.items():
        _index(placements, existing=rows)
        handles = [row['handle'] for row in placements]
        groups[name] = [rows[handle] for handle in handles]
        membership.update(dict.fromkeys(handles, name))
    return groups, rows, membership


def _revision(groups):
    return hashlib.sha256(b'scene-build-layers/v1\0' + _encode(groups)).hexdigest()


def scene_revision(scene):
    """Return a content revision for the entire validated, explicitly grouped scene.

    Mapping key order is immaterial; layer membership, placement order within
    layers, and all placement fields (including extensions) affect the revision.
    """
    groups, _, _ = _snapshot_layers(scene)
    return _revision(groups)


def plan_layer_reload(base, desired, selected_layers, *, expected_base_revision):
    """Plan replacing only selected layers between two complete scene snapshots.

    Both snapshots must declare the same layers, including empty ones. Require
    the exact revision of the whole base, not only the selected content. IDs
    transferred across the selection boundary are ambiguous and rejected. A
    transfer wholly within the selection is a change, with source/destination
    layer names and any edited placement fields reported separately.

    Return JSON-ready data only. A future executor must verify the base
    revision again before applying a plan; source IDs are not live handles.
    """
    if (type(expected_base_revision) is not str
            or not _REVISION.fullmatch(expected_base_revision)):
        raise ValueError('invalid expected base revision')
    before, old_rows, old_membership = _snapshot_layers(base)
    base_revision = _revision(before)
    if base_revision != expected_base_revision:
        raise ValueError('stale base revision')
    if type(selected_layers) not in (list, tuple):
        raise ValueError('invalid selected layers')
    _layer_names(selected_layers)
    selected = set(selected_layers)
    if not selected <= before.keys():
        raise ValueError('unknown selected layer')

    after, new_rows, new_membership = _snapshot_layers(desired)
    if before.keys() != after.keys():
        raise ValueError('desired scene must declare the same layers as the base')
    for handle in old_rows.keys() & new_rows.keys():
        if (old_membership[handle] in selected) != (new_membership[handle] in selected):
            raise ValueError(f'placement {handle} crosses the selection boundary')
    result = {name: after[name] if name in selected else rows for name, rows in before.items()}
    if sum(map(len, result.values())) > MAX_ENTRIES:
        raise ValueError('too many placements in reload result')
    diff = _diff({handle: row for handle, row in old_rows.items()
                  if old_membership[handle] in selected},
                 {handle: row for handle, row in new_rows.items()
                  if new_membership[handle] in selected},
                 layers=(old_membership, new_membership))
    return {'base_revision': base_revision, 'result_revision': _revision(result),
            'selected_layers': list(selected_layers), 'diff': diff, 'result_layers': result}
