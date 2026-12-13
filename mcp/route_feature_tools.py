"""Bounded, offline route RPC adapters.

Registry contract: append TOOL_SPECS to the server's tools/list and dispatch
HANDLERS[name](arguments) through the existing JSON result envelope. Handlers
accept decoded JSON objects and return JSON objects, not serialized strings.
ValueError means malformed arguments or invalid configuration. Route faults and
preflight failures (ok=false with a reason code) are normal results. The host
still owns its transport size limit; use the schemas for the decoded limits.

route_compare uses one ordered checkpoint definition for both runs. Navigation
waypoints must match those centers; its optional sample_index is a caller claim
linking the stop to a trace sample. Fault checkpoint names describe pending
targets, not locations. No divergence does not establish equivalence.

route_start_verify takes the same preset and baseline as route_start_prepare,
plus an observed readback, reposition_count (explicit zero when none observed),
and optional ordered receipts. All timestamps must use the same monotonic clock.
Neither preflight handler captures observations, authenticates sources, or
performs setup. Only a passing verify emits an evidence start, separate from
setup receipts; this does not prove subsequent traversal.
"""

from __future__ import annotations

from dataclasses import asdict
from math import isfinite
from typing import Any, Callable, Union

from autowalk_plan import Decision
from route_comparison import NavigationEvidence, RouteRun, compare_routes
from route_evidence import Checkpoint, RouteRules, Telemetry
from test_start_replay import (PreflightError, SetupReposition, StartPreset, StartTelemetry,
                               prepare_start, verify_start)

JSONValue = Union[None, bool, int, float, str, list['JSONValue'], dict[str, 'JSONValue']]
JSONObject = dict[str, JSONValue]
Handler = Callable[[object], JSONObject]
Schema = dict[str, Any]

MAX_CHECKPOINTS = 256
MAX_SAMPLES = 4096  # per run
MAX_REPOSITIONS = 256
MAX_LABEL_LENGTH = 256


def _object(required: dict[str, Schema], **optional: Schema) -> Schema:
    return dict(type='object', properties={**required, **optional}, required=list(required),
                additionalProperties=False)


def _array(items: Schema, maximum: int, minimum: int = 0) -> Schema:
    return dict(type='array', items=items, minItems=minimum, maxItems=maximum)


def _nullable(schema: Schema) -> Schema:
    return {**schema, 'type': [schema['type'], 'null']}


def _decode(value: object, schema: Schema, path: str) -> Any:
    """Validate the schema subset below and convert JSON arrays to domain tuples."""
    kind = schema['type']
    if isinstance(kind, list):
        if value is None:
            return None
        kind = kind[0]
    if kind == 'object':
        if type(value) is not dict:
            raise ValueError(f'{path}: expected an object')
        props = schema['properties']
        if len(value) > len(props) or not value.keys() <= props.keys():
            raise ValueError(f'{path}: unexpected fields')
        missing = [key for key in schema['required'] if key not in value]
        if missing:
            raise ValueError(f'{path}: missing required fields: {", ".join(missing)}')
        return {key: _decode(item, props[key], f'{path}.{key}') for key, item in value.items()}
    if kind == 'array':
        lower, upper = schema['minItems'], schema['maxItems']
        if type(value) is not list or not lower <= len(value) <= upper:
            raise ValueError(f'{path}: expected an array with {lower} to {upper} items')
        return tuple(_decode(item, schema['items'], f'{path}[{i}]') for i, item in enumerate(value))
    if kind == 'string' and type(value) is str:
        if 'const' in schema:
            if value == schema['const']:
                return value
        elif 0 < len(value) <= schema['maxLength'] and value.strip():
            return value
    if kind == 'boolean' and type(value) is bool:
        return value
    if kind == 'number' and (type(value) is int or type(value) is float):
        try:
            if isfinite(value):
                return value
        except OverflowError:
            pass
    if kind == 'integer' and type(value) is int and schema['minimum'] <= value <= schema['maximum']:
        return value
    raise ValueError(f'{path}: expected a valid {kind}')


def _json(value: Any) -> Any:
    """Convert tuples in asdict() output to real JSON arrays."""
    if isinstance(value, tuple):
        return [_json(item) for item in value]
    if isinstance(value, dict):
        return {key: _json(item) for key, item in value.items()}
    return value


_NUMBER = dict(type='number')
_LABEL = dict(type='string', minLength=1, maxLength=MAX_LABEL_LENGTH, pattern=r'\S')
_BOOL = dict(type='boolean')
_XYZ = _array(_NUMBER, 3, 3)
_CHECKPOINT = _object(dict(name=_LABEL, xyz=_XYZ, radius=_NUMBER))
_ROUTE_SAMPLE = _nullable(_object({}, timestamp=_nullable(_NUMBER), xyz=_nullable(_XYZ),
                                  authoritative=_nullable(_BOOL), noclip=_nullable(_BOOL),
                                  teleported=_nullable(_BOOL)))
_STOP = _object(dict(kind=dict(type='string', const='stop'), reason=_LABEL,
                     waypoint_index=_nullable(dict(type='integer', minimum=0, maximum=MAX_CHECKPOINTS - 1))))
_NAVIGATION = _object(dict(source=_LABEL, waypoints=_array(_XYZ, MAX_CHECKPOINTS, 1), stop=_STOP),
                      sample_index=_nullable(dict(type='integer', minimum=0, maximum=MAX_SAMPLES - 1)))
_RUN = _object(dict(version=_LABEL, telemetry_source=_LABEL,
                    samples=_nullable(_array(_ROUTE_SAMPLE, MAX_SAMPLES))), navigation=_nullable(_NAVIGATION))
_RULES = _object({}, max_gap=_NUMBER, max_step=_NUMBER, max_speed=_NUMBER,
                 fall_drop=_NUMBER, fall_window=_NUMBER)
_COMPARE = _object(dict(checkpoints=_array(_CHECKPOINT, MAX_CHECKPOINTS, 1), a=_RUN, b=_RUN), rules=_RULES)


def _run(data: dict[str, Any], checkpoints: tuple[Checkpoint, ...]) -> RouteRun:
    samples = data['samples']
    nav = data.get('navigation')
    navigation = (None if nav is None else NavigationEvidence(
        nav['source'], nav['waypoints'], Decision(**nav['stop']), nav.get('sample_index')))
    trace = None if samples is None else tuple(None if s is None else Telemetry(**s) for s in samples)
    return RouteRun(data['version'], data['telemetry_source'], checkpoints, trace, navigation)


def route_compare(arguments: object) -> JSONObject:
    data = _decode(arguments, _COMPARE, 'route_compare')
    checkpoints = tuple(Checkpoint(**item) for item in data['checkpoints'])
    try:
        report = compare_routes(_run(data['a'], checkpoints), _run(data['b'], checkpoints),
                                rules=RouteRules(**data.get('rules', {})))
    except ValueError as exc:
        raise ValueError(f'route_compare: {exc}') from exc
    return _json(asdict(report))


_PRESET = _object(dict(xyz=_XYZ, heading=_NUMBER, scene_version=_LABEL, noclip=_BOOL,
                       version=dict(type='integer', minimum=1, maximum=1)))
_START_FIELDS = dict(timestamp=_nullable(_NUMBER), xyz=_nullable(_XYZ), heading=_nullable(_NUMBER),
                     scene_version=_nullable(_LABEL), noclip=_nullable(_BOOL))
_START_SAMPLE = _nullable(_object({}, **_START_FIELDS))
_START_INPUTS = dict(preset=_PRESET, baseline=_START_SAMPLE)
_PREPARE = _object(_START_INPUTS)
_REPOSITION = _object(dict(timestamp=_NUMBER, xyz=_XYZ, heading=_NUMBER))
_VERIFY = _object(dict(**_START_INPUTS, observed=_START_SAMPLE),
                  reposition_count=_nullable(dict(type='integer', minimum=0, maximum=MAX_REPOSITIONS)),
                  repositions=_array(_REPOSITION, MAX_REPOSITIONS))


def _start_sample(data: dict[str, Any] | None) -> StartTelemetry | None:
    return None if data is None else StartTelemetry(**data)


def _start_preset(data: dict[str, Any], tool: str) -> StartPreset:
    try:
        return StartPreset(**data)
    except ValueError as exc:
        raise ValueError(f'{tool}: preset: {exc}') from exc


def _preflight(ok: bool, **fields: JSONValue) -> JSONObject:
    return dict(ok=ok, provenance='externally_supplied', hardware_proven=False, **fields)


def route_start_prepare(arguments: object) -> JSONObject:
    data = _decode(arguments, _PREPARE, 'route_start_prepare')
    try:
        prepared = prepare_start(_start_preset(data['preset'], 'route_start_prepare'), _start_sample(data['baseline']))
    except PreflightError as exc:
        return _preflight(False, reason=str(exc))
    return _preflight(True, requires_reposition=prepared.requires_reposition)


def route_start_verify(arguments: object) -> JSONObject:
    data = _decode(arguments, _VERIFY, 'route_start_verify')
    try:
        prepared = prepare_start(_start_preset(data['preset'], 'route_start_verify'), _start_sample(data['baseline']))
        receipts = tuple(SetupReposition(**event) for event in data.get('repositions', ()))
        verified = verify_start(prepared, _start_sample(data['observed']),
                                reposition_count=data.get('reposition_count'), repositions=receipts)
    except PreflightError as exc:
        return _preflight(False, reason=str(exc))
    return _preflight(True, **_json(asdict(verified)))


def _tool(name: str, description: str, schema: Schema) -> JSONObject:
    return dict(name=name, description=description, inputSchema=schema,
                annotations=dict(readOnlyHint=True, destructiveHint=False, openWorldHint=False))


TOOL_SPECS = [
    _tool('route_compare', 'Compare inline route traces and report fault markers. '
          'Caller-supplied evidence only; not hardware proof.', _COMPARE),
    _tool('route_start_prepare', 'Check a caller-supplied fixed-start preset against baseline telemetry. '
          'Does not reposition or start evidence.', _PREPARE),
    _tool('route_start_verify', 'Check caller-supplied setup receipts and a fresh fixed-start readback. '
          'Requires an observed reposition count, even when zero. Does not authenticate evidence.', _VERIFY),
]
HANDLERS: dict[str, Handler] = {
    'route_compare': route_compare,
    'route_start_prepare': route_start_prepare,
    'route_start_verify': route_start_verify,
}
