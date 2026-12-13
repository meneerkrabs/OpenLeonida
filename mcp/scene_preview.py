"""Pure preview of the flat Spooner v1 fixture subset and scene undo planning."""

import math
import re
import xml.etree.ElementTree as ET
from collections import Counter
from dataclasses import dataclass
from typing import Optional


MAX_XML_BYTES = 262_144
MAX_ENTRIES = 1_024
MAX_CATALOG_HASHES = 262_144
MAX_U64 = (1 << 64) - 1
_TRANSFORM = ('X', 'Y', 'Z', 'Pitch', 'Roll', 'Yaw')
_FIELDS = ('InitialHandle', 'ModelHash', 'Type', 'HashName', 'Scale', 'FrozenPos',
           'IsVisible', 'PositionRotation', 'Attachment', 'IsCollisionProof')
_DECIMAL = re.compile(r'[0-9]{1,20}')
_HEX = re.compile(r'0[xX][0-9a-fA-F]{1,16}')
_NUMBER = re.compile(r'[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?')


def _positive_u64(value):
    return type(value) is int and 0 < value <= MAX_U64


def _parse_id(text):
    if _DECIMAL.fullmatch(text):
        value = int(text, 10)
        if _positive_u64(value):
            return value
    raise ValueError


def _parse_hash(text):
    if _HEX.fullmatch(text):
        value = int(text, 16)
        if value:
            return value
        raise ValueError
    return _parse_id(text)


def _number(text):
    if len(text) <= 64 and _NUMBER.fullmatch(text):
        value = float(text)
        if math.isfinite(value):
            return value
    raise ValueError


def _scale(text):
    value = _number(text)
    if value <= 0:
        raise ValueError
    return value


def _flag(text):
    if text.lower() not in ('true', 'false'):
        raise ValueError
    return text.lower() == 'true'


def _object_type(text):
    if text != '3':
        raise ValueError
    return text


def _label(text):
    if not 0 < len(text) <= 256:
        raise ValueError
    return text


def _blank(text):
    return not text or not text.strip()


def _children(node, fields):
    groups = {name: [] for name in fields}
    for child in node:
        if child.tag not in groups or not _blank(child.tail):
            raise ValueError
        groups[child.tag].append(child)
    return groups


def _field(groups, name, parse, errors):
    nodes = groups[name]
    if not nodes:
        errors.append(f'missing:{name}')
    elif len(nodes) > 1:
        errors.append(f'duplicate:{name}')
    else:
        try:
            return _scalar(nodes[0], parse)
        except ValueError:
            pass
        errors.append(f'invalid:{name}')
    return None


def _scalar(node, parse):
    if node.attrib or len(node):
        raise ValueError
    return parse((node.text or '').strip())


def _vector(node, fields):
    if node.attrib or not _blank(node.text):
        raise ValueError
    groups = _children(node, fields)
    errors = []
    values = {name: _field(groups, name, _number, errors) for name in fields}
    if errors:
        raise ValueError
    return values


def _entry(index, node):
    errors = []
    groups = {name: [] for name in _FIELDS}
    unexpected = node.attrib or not _blank(node.text)
    for child in node:
        if child.tag in groups:
            groups[child.tag].append(child)
        else:
            unexpected = True
        if not _blank(child.tail):
            unexpected = True
    if unexpected:
        errors.append('invalid:Placement')
    handle = _field(groups, 'InitialHandle', _parse_id, errors)
    claimed_ids = {handle} if handle is not None else set()
    if len(groups['InitialHandle']) > 1:
        for field in groups['InitialHandle']:
            try:
                claimed_ids.add(_scalar(field, _parse_id))
            except ValueError:
                continue
    model = _field(groups, 'ModelHash', _parse_hash, errors)
    _field(groups, 'Type', _object_type, errors)
    label = _field(groups, 'HashName', _label, errors)
    scale = _field(groups, 'Scale', _scale, errors)
    frozen = _field(groups, 'FrozenPos', _flag, errors)
    visible = _field(groups, 'IsVisible', _flag, errors)
    collision = (_field(groups, 'IsCollisionProof', _flag, errors)
                 if groups['IsCollisionProof'] else None)

    transform = None
    transforms = groups['PositionRotation']
    if len(transforms) == 1:
        try:
            transform = _vector(transforms[0], _TRANSFORM)
        except ValueError:
            errors.append('invalid:PositionRotation')
    else:
        errors.append('duplicate:PositionRotation' if transforms else 'missing:PositionRotation')

    attachments = groups['Attachment']
    if len(attachments) == 1:
        attachment = attachments[0]
        if (attachment.attrib != {'isAttached': 'false'} or len(attachment)
                or not _blank(attachment.text)):
            errors.append('invalid:Attachment')
    else:
        errors.append('duplicate:Attachment' if attachments else 'missing:Attachment')

    placement = None
    if not errors and model is not None:
        placement = dict(handle=handle, model=hex(model), label=label, transform=transform,
                         scale=scale, frozen=frozen, visible=visible)
        if collision is not None:
            placement['collision_proof'] = collision
    return {'index': index, 'id': handle, 'errors': errors, 'placement': placement}, model, claimed_ids


def _placements(blob):
    if type(blob) is not bytes or not 0 < len(blob) <= MAX_XML_BYTES:
        raise ValueError('expected bounded nonempty XML bytes')
    try:
        text = blob.decode('utf-8-sig')
    except UnicodeDecodeError as exc:
        raise ValueError('expected UTF-8 XML') from exc
    if '\x00' in text or '<!' in text:
        raise ValueError('unsupported XML markup')
    try:
        root = ET.fromstring(text)
    except ET.ParseError as exc:
        raise ValueError('malformed scene XML') from exc
    if root.tag != 'SpoonerPlacements' or root.get('version') != '1':
        raise ValueError('not Spooner v1')
    if (root.attrib.keys() - {'version', 'name', 'author'} or not _blank(root.text)
            or any(len(value) > 256 for value in root.attrib.values())):
        raise ValueError('invalid scene root')
    placements = []
    seen_reference = False
    for node in root:
        if not _blank(node.tail):
            raise ValueError('unexpected scene content')
        if node.tag == 'Placement':
            if len(placements) == MAX_ENTRIES:
                raise ValueError('too many placements')
            placements.append(node)
        elif node.tag == 'ReferenceCoords' and not seen_reference:
            try:
                _vector(node, _TRANSFORM[:3])
            except ValueError as exc:
                raise ValueError('invalid ReferenceCoords') from exc
            seen_reference = True
        else:
            raise ValueError('unexpected scene content')
    if not placements:
        raise ValueError('empty scene')
    return placements


def preview_scene(blob, model_catalog):
    """Return a JSON-ready diagnostic report for UTF-8 Spooner v1 XML bytes.

    The caller supplies authoritative model membership as a set/frozenset of
    positive uint64 integers. Absence means unknown, not invalid. Invalid XML
    envelopes or catalogs raise ValueError; placement errors remain in order.
    Only a wholly valid, resolved scene has ready=True. No IDs are live handles.
    """
    if (type(model_catalog) not in (set, frozenset) or len(model_catalog) > MAX_CATALOG_HASHES
            or not all(_positive_u64(value) for value in model_catalog)):
        raise ValueError('invalid model catalog')
    entries = []
    claims = []
    counts = Counter()
    unresolved = {}
    for index, node in enumerate(_placements(blob)):
        entry, model, claimed_ids = _entry(index, node)
        unknown = False
        if model is not None and model not in model_catalog:
            unknown = True
            unresolved[hex(model)] = None
        entry['status'] = 'invalid' if entry['errors'] else 'unknown_model' if unknown else 'valid'
        entries.append(entry)
        claims.append(claimed_ids)
        counts.update(claimed_ids)
    for entry, claimed_ids in zip(entries, claims):
        if any(counts[handle] > 1 for handle in claimed_ids):
            entry['status'] = 'invalid'
            entry['errors'].append('duplicate_id')
            entry['placement'] = None
    return {'ready': all(entry['status'] == 'valid' for entry in entries),
            'unresolved_model_hashes': list(unresolved), 'entries': entries}


MAX_CURRENT_HANDLES = 65_536
_TOKEN = re.compile(r'[!-~]{1,128}')


@dataclass(frozen=True)
class EntityIdentity:
    """Authoritative load-instance and entity-incarnation tokens, never model hashes."""

    load_id: str
    entity_id: str


@dataclass(frozen=True)
class OwnedHandle:
    """Load receipt for a live handle; XML InitialHandle is not a receipt."""

    handle: int
    identity: Optional[EntityIdentity]
    confirmed_owned: bool


def _token(value):
    return type(value) is str and _TOKEN.fullmatch(value) is not None


def _identity(value):
    return (type(value) is EntityIdentity and _token(value.load_id)
            and _token(value.entity_id))


def plan_undo(load_id, receipts, current):
    """Plan reverse-load-order undo for confirmed receipts matching a current snapshot.

    Receipts are an ordered list/tuple of OwnedHandle records. The caller must
    supply a trusted dict from live handles to current EntityIdentity records;
    absence is not evidence. Tokens must identify a unique load instance and
    distinguish incarnations of the same handle across reuse. This function
    never acts on a handle. Any consumer must atomically recheck both expected
    tokens before an action; the snapshot cannot rule out subsequent reuse.
    """
    if not _token(load_id):
        raise ValueError('invalid load identity')
    if type(receipts) not in (list, tuple) or len(receipts) > MAX_ENTRIES:
        raise ValueError('invalid load receipts')
    if type(current) is not dict or len(current) > MAX_CURRENT_HANDLES:
        raise ValueError('invalid current snapshot')
    if not all(_positive_u64(handle) and _identity(identity)
               for handle, identity in current.items()):
        raise ValueError('invalid current snapshot')

    counts = Counter()
    for row in receipts:
        if (type(row) is not OwnedHandle or not _positive_u64(row.handle)
                or type(row.confirmed_owned) is not bool
                or (row.identity is not None and not _identity(row.identity))):
            raise ValueError('invalid load receipt')
        counts[row.handle] += 1

    actions = []
    skipped = []
    for row in receipts:
        observed = current.get(row.handle)
        if counts[row.handle] > 1:
            reason = 'duplicate_handle'
        elif row.confirmed_owned is not True:
            reason = 'ownership_unconfirmed'
        elif row.identity is None:
            reason = 'receipt_identity_missing'
        elif row.identity.load_id != load_id:
            reason = 'load_mismatch'
        elif observed is None:
            reason = 'current_identity_missing'
        elif observed != row.identity:
            reason = 'current_identity_mismatch'
        else:
            actions.append({'handle': row.handle, 'expected_load_id': load_id,
                            'expected_entity_id': row.identity.entity_id})
            continue
        skipped.append({'handle': row.handle, 'reason': reason})
    return {'actions': actions[::-1], 'skipped': skipped}
