"""Standalone offline MCP adapter; no server or console integration.

Arguments are decoded JSON. Each run supplies its own raw setup evidence and
uses one clock for setup and trace timestamps. Binding checks consistency,
not authenticity or live freshness. Setup receipts are not traversal samples.
Invalid setup raises ValueError; traversal faults remain comparison results.
"""

from __future__ import annotations

from dataclasses import asdict
from typing import Any

from route_evidence import Checkpoint, RouteRules
from route_feature_tools import (
    MAX_REPOSITIONS, Handler, JSONObject, _COMPARE, _LABEL, _PRESET, _REPOSITION,
    _START_SAMPLE, _array, _decode, _json, _nullable, _object, _run,
    _start_preset, _start_sample, _tool,
)
from route_start_binding import StartEvidence, compare_routes_from_start
from test_start_replay import SetupReposition

_NAME = 'route_compare_bound'
_START = _object(dict(version=_LABEL, telemetry_source=_LABEL, baseline=_START_SAMPLE,
                      observed=_START_SAMPLE, reposition_count=_nullable(
                          dict(type='integer', minimum=0, maximum=MAX_REPOSITIONS))),
                 repositions=_array(_REPOSITION, MAX_REPOSITIONS))
_INPUT = _object({**{key: _COMPARE['properties'][key] for key in _COMPARE['required']},
                  'preset': _PRESET, 'start_a': _START, 'start_b': _START},
                 rules=_COMPARE['properties']['rules'])


def _start(data: dict[str, Any]) -> StartEvidence:
    return StartEvidence(version=data['version'], telemetry_source=data['telemetry_source'],
                         baseline=_start_sample(data['baseline']), observed=_start_sample(data['observed']),
                         reposition_count=data['reposition_count'],
                         repositions=tuple(SetupReposition(**row) for row in data.get('repositions', ())))


def route_compare_bound(arguments: object) -> JSONObject:
    """Return the bound report, or raise ValueError for invalid input or setup."""
    data = _decode(arguments, _INPUT, _NAME)
    preset = _start_preset(data['preset'], _NAME)
    checkpoints = tuple(Checkpoint(**item) for item in data['checkpoints'])
    try:
        report = compare_routes_from_start(
            preset, _run(data['a'], checkpoints), _run(data['b'], checkpoints),
            start_a=_start(data['start_a']), start_b=_start(data['start_b']),
            rules=RouteRules(**data.get('rules', {})),
        )
    except ValueError as exc:
        raise ValueError(f'{_NAME}: {exc}') from exc
    return _json(asdict(report))


TOOL_SPECS = [_tool(_NAME, 'Compare two inline route traces bound to start readbacks from one shared preset. '
                    'Caller-supplied evidence only; not live or hardware proof.', _INPUT)]
HANDLERS: dict[str, Handler] = {_NAME: route_compare_bound}
