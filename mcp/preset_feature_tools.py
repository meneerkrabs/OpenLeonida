"""Offline JSON adapters. The server may extend its tools with TOOL_SPECS and
route names in TOOL_HANDLERS through invoke(name, arguments). Invalid calls raise
ValueError. Results describe caller data or local catalog evidence, not live state.
"""

from __future__ import annotations

from dataclasses import asdict, is_dataclass
from math import sqrt
from typing import Any

if __package__:
    from . import photo_presets as photo
    from .dancer_entourage import load_dancer_inventory
    from .menu_index import KINDS, Favorites, load_menu_index
else:
    import photo_presets as photo
    from dancer_entourage import load_dancer_inventory
    from menu_index import KINDS, Favorites, load_menu_index


def _object(value, required, optional=()):
    if (type(value) is not dict or len(value) > len(required) + len(optional)
            or not value.keys() >= set(required) or value.keys() - (set(required) | set(optional))):
        raise ValueError(f'expected an object with required keys {tuple(required)} and optional keys {tuple(optional)}')
    return value


def _object_schema(properties, required=()):
    return {'type': 'object', 'properties': properties, 'required': list(required),
            'additionalProperties': False}


def _range(type_name, low, high):
    return {'type': type_name, 'minimum': low, 'maximum': high}


_POSITION_SPEC = {axis: _range('number', -photo.POSITION_LIMIT, photo.POSITION_LIMIT) for axis in 'xyz'}
_CAMERA_SPEC = {field: _range('number', -limit, limit)
                for field, limit in (('pitch', 90), ('yaw', 180), ('roll', 180))}
_TIME_SPEC = {field: _range('integer', 0, limit)
              for field, limit in (('hour', 23), ('minute', 59), ('second', 59))}
_STATE_SPEC = {
    'position': _object_schema(_POSITION_SPEC, _POSITION_SPEC),
    'camera': _object_schema(_CAMERA_SPEC, _CAMERA_SPEC),
    'time': _object_schema(_TIME_SPEC, _TIME_SPEC),
    'weather': {'type': 'string', 'minLength': 1, 'maxLength': 64,
                'pattern': '^[A-Za-z0-9][A-Za-z0-9_-]*$'},
}
_PRESET_SPEC = {**_STATE_SPEC, 'version': {'type': 'integer', 'const': photo.SCHEMA_VERSION}}
_FIELD_NAMES = tuple(field.value for field in photo.PresetField)
_CAPABILITY_SPEC = {'type': 'array', 'maxItems': len(_FIELD_NAMES), 'uniqueItems': True,
                    'items': {'type': 'string', 'enum': list(_FIELD_NAMES)}}
_PLAN_SPEC = {'preset': _object_schema(_PRESET_SPEC, _PRESET_SPEC),
              'readable': _CAPABILITY_SPEC, 'writable': _CAPABILITY_SPEC}
_COMPARE_REQUIRED = {**_PLAN_SPEC, 'readback': _object_schema({
    field: {'anyOf': [spec, {'type': 'null'}]} for field, spec in _STATE_SPEC.items()
})}
_TOLERANCE_SPEC = {
    'position': _range('number', 0, 2 * photo.POSITION_LIMIT * sqrt(3)),
    'orientation': _range('number', 0, 180),
    'time': _range('number', 0, 43_200),
}
_STATE_TYPES = {'position': photo.Position, 'camera': photo.CameraOrientation, 'time': photo.TimeOfDay}


def _state_values(obj) -> dict[str, Any]:
    return {
        field: _STATE_TYPES[field](**_object(value, _STATE_SPEC[field]['properties']))
        if field in _STATE_TYPES and value is not None else value
        for field, value in obj.items()
    }


def _capability_set(value):
    if (type(value) is not list or len(value) > len(_FIELD_NAMES)
            or any(type(field) is not str or field not in _FIELD_NAMES for field in value)
            or len(set(value)) != len(value)):
        raise ValueError('capabilities must be arrays of distinct preset field names')
    return frozenset(photo.PresetField(field) for field in value)


def _plan(arguments):
    preset = photo.PhotoPreset(**_state_values(_object(arguments['preset'], _PRESET_SPEC)))
    caps = photo.Capabilities(writable=_capability_set(arguments['writable']),
                             readable=_capability_set(arguments['readable']))
    return photo.build_apply_plan(preset, caps)


def photo_preset_plan(arguments):
    plan = _plan(_object(arguments, _PLAN_SPEC))
    return {
        'mode': 'plan_only',
        'applied': False,
        'capability_source': 'caller_provided',
        'preset': asdict(plan.preset),
        'steps': [{'field': step.field.value,
                   'target': asdict(step.target) if is_dataclass(step.target) else step.target}
                  for step in plan.steps],
        'unsupported_writes': [field.value for field in plan.unsupported_writes],
        'unverifiable': [field.value for field in plan.unverifiable],
    }


def photo_preset_compare(arguments):
    arguments = _object(arguments, _COMPARE_REQUIRED, ('tolerances',))
    plan = _plan(arguments)
    observed = photo.PhotoReadback(**_state_values(_object(arguments['readback'], (), _STATE_SPEC)))
    tolerances = photo.ReadbackTolerances(**_object(arguments.get('tolerances', {}), (), _TOLERANCE_SPEC))
    report = photo.compare_readback(plan, observed, tolerances=tolerances)
    return {
        'mode': 'comparison_only',
        'applied': False,
        'capability_source': 'caller_provided',
        'readback_source': 'caller_provided',
        'full_match': report.full_match,
        'checks': [{'field': check.field.value, 'status': check.status.value} for check in report.checks],
        'unsupported_writes': [field.value for field in report.unsupported_writes],
    }


MAX_FAVORITES = 256
MAX_FAVORITE_ID_LENGTH = 128
_FAVORITE_ID_SPEC = {'type': 'string', 'pattern': f'^(?:{"|".join(KINDS)}):[A-Za-z0-9_.-]+$',
                     'maxLength': MAX_FAVORITE_ID_LENGTH}
_FAVORITES_DOC_SPEC = {
    'version': {'type': 'integer', 'const': 1},
    'ids': {'type': 'array', 'maxItems': MAX_FAVORITES, 'uniqueItems': True,
            'items': _FAVORITE_ID_SPEC},
}
_FAVORITES_RESOLVE_SPEC = {'favorites': _object_schema(_FAVORITES_DOC_SPEC, _FAVORITES_DOC_SPEC)}
_FAVORITES_EDIT_SPEC = {**_FAVORITES_RESOLVE_SPEC, 'id': _FAVORITE_ID_SPEC}


def _bounded_id(value):
    if type(value) is not str or not 1 <= len(value) <= MAX_FAVORITE_ID_LENGTH:
        raise ValueError(f'favorite ID must be a string of 1–{MAX_FAVORITE_ID_LENGTH} characters')
    return value


def _favorites(document):
    document = _object(document, _FAVORITES_DOC_SPEC)
    version, ids = document['version'], document['ids']
    if type(version) is not int or version != 1 or type(ids) is not list:
        raise ValueError('expected a version 1 favorites document with an ids array')
    if len(ids) > MAX_FAVORITES:
        raise ValueError(f'favorites limited to {MAX_FAVORITES} IDs')
    return Favorites(tuple(_bounded_id(entry_id) for entry_id in ids))


def _favorites_document(snapshot):
    return {'version': 1, 'ids': list(snapshot.ids)}


def favorites_resolve(arguments):
    snapshot = _favorites(_object(arguments, _FAVORITES_RESOLVE_SPEC)['favorites'])
    entries = snapshot.resolve(load_menu_index()) if snapshot.ids else ()
    return {
        'source': 'compiled_in_menu_tables',
        'favorites': _favorites_document(snapshot),
        'matches': [
            {'id': entry_id, 'entry': None if entry is None else
             {'kind': entry.kind, 'label': entry.label, 'path': list(entry.path)}}
            for entry_id, entry in zip(snapshot.ids, entries)
        ],
    }


def _edit_favorites(arguments, *, add):
    arguments = _object(arguments, _FAVORITES_EDIT_SPEC)
    snapshot = _favorites(arguments['favorites'])
    entry_id = Favorites((_bounded_id(arguments['id']),)).ids[0]
    updated = snapshot.add(entry_id) if add else snapshot.remove(entry_id)
    if len(updated.ids) > MAX_FAVORITES:
        raise ValueError(f'favorites limited to {MAX_FAVORITES} IDs')
    return {'favorites': _favorites_document(updated), 'changed': updated != snapshot, 'persisted': False}


def favorites_add(arguments):
    return _edit_favorites(arguments, add=True)


def favorites_remove(arguments):
    return _edit_favorites(arguments, add=False)


def dancer_inventory(arguments):
    _object(arguments, ())
    inventory = load_dancer_inventory()
    return {
        'mode': 'offline_inventory',
        'source': inventory.source,
        'complete': inventory.complete,
        'runtime_verified': False,
        'coverage_note': inventory.coverage_note,
        'confirmed': [asdict(variant) for variant in inventory.confirmed],
    }


def _tool(name, description, properties, required):
    return {
        'name': name,
        'description': description,
        'inputSchema': _object_schema(properties, required),
        'annotations': {'readOnlyHint': True, 'openWorldHint': False},
    }


_REGISTRY = (
    (photo_preset_plan, 'Plan a v1 photo preset using caller-supplied capabilities; never applies it.',
     _PLAN_SPEC, _PLAN_SPEC),
    (photo_preset_compare,
     'Compare a caller-supplied snapshot with a v1 preset; does not observe or apply live state.',
     {**_COMPARE_REQUIRED, 'tolerances': _object_schema(_TOLERANCE_SPEC)}, _COMPARE_REQUIRED),
    (favorites_resolve, 'Resolve portable menu favorites offline, keeping unresolved IDs in order.',
     _FAVORITES_RESOLVE_SPEC, _FAVORITES_RESOLVE_SPEC),
    (favorites_add, 'Return an updated favorites document with one ID added; does not store it.',
     _FAVORITES_EDIT_SPEC, _FAVORITES_EDIT_SPEC),
    (favorites_remove, 'Return an updated favorites document with one ID removed; does not store it.',
     _FAVORITES_EDIT_SPEC, _FAVORITES_EDIT_SPEC),
    (dancer_inventory, 'List reviewed dancer roles in local source tables; no live inventory or NPC actions.',
     {}, ()),
)
TOOL_SPECS = tuple(_tool(handler.__name__, description, properties, required)
                   for handler, description, properties, required in _REGISTRY)
TOOL_HANDLERS = {handler.__name__: handler for handler, *_ in _REGISTRY}


def invoke(name, arguments):
    if type(name) is not str or name not in TOOL_HANDLERS:
        raise ValueError('unknown preset feature tool')
    try:
        return TOOL_HANDLERS[name](arguments)
    except ValueError as exc:
        raise ValueError(f'{name}: {exc}') from exc
