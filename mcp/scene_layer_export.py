"""Offline layer selection for the flat Spooner v1 XML used by v0.6 maps."""

from xml.parsers import expat

from map_plan import decode
from scene_build_layers import _encode, _layer_names, _snapshot_layers
from scene_preview import preview_scene


def _ready_rows(blob, model_catalog):
    report = preview_scene(blob, model_catalog)
    if not report['ready']:
        entry = next(entry for entry in report['entries'] if entry['status'] != 'valid')
        reason = ', '.join(entry['errors']) or entry['status']
        raise ValueError(f"scene placement {entry['index']} is not ready: {reason}")
    return [entry['placement'] for entry in report['entries']]


def _select_xml(blob, keep):
    """Splice original UTF-8 bytes at direct-child boundaries, not tag text."""
    parser = expat.ParserCreate(encoding='UTF-8', namespace_separator=' ')
    boundaries = []
    depth = 0

    def start(name, _attrs):
        nonlocal depth
        if depth == 1:
            boundaries.append((parser.CurrentByteIndex, name))
        depth += 1

    def end(_name):
        nonlocal depth
        depth -= 1
        if depth == 0:
            boundaries.append((parser.CurrentByteIndex, None))

    def declaration(version, encoding, _standalone):
        if version != '1.0' or (encoding is not None and encoding.lower() != 'utf-8'):
            raise ValueError('expected an XML 1.0 UTF-8 XML declaration')

    def unsupported_markup(*_args):
        raise ValueError('unsupported XML namespace or processing instruction')

    parser.StartElementHandler = start
    parser.EndElementHandler = end
    parser.XmlDeclHandler = declaration
    parser.StartNamespaceDeclHandler = unsupported_markup
    parser.ProcessingInstructionHandler = unsupported_markup
    try:
        parser.Parse(blob, True)
    except expat.ExpatError as exc:
        raise ValueError('cannot locate original XML placements') from exc

    if sum(name == 'Placement' for _, name in boundaries) != len(keep):
        raise ValueError('source XML placement boundaries do not match preview')
    keep = iter(keep)
    parts = [blob[:boundaries[0][0]]]
    for (begin, name), (finish, _) in zip(boundaries, boundaries[1:]):
        if name != 'Placement' or next(keep):
            parts.append(blob[begin:finish])
    parts.append(blob[boundaries[-1][0]:])
    return b''.join(parts)


def _check_map_decoder(blob):
    try:
        decode(blob)
    except ValueError as exc:
        raise ValueError('scene is incompatible with the local map decoder') from exc


def export_scene_layers(source_xml, layers, selected_layers, model_catalog):
    """Return a standalone XML subset, without file or game I/O.

    ``layers`` is a complete grouping of the original preview's placement rows
    (e.g. from ``group_layers``), not a desired edit. ``selected_layers`` is an
    explicit nonempty list/tuple of unique names. At least one placement must
    be selected. Layer order never overrides source XML order. The original
    root metadata, optional absolute ReferenceCoords, and selected objects
    are retained verbatim; source InitialHandles are not live handles.

    Both XML documents must pass ``preview_scene`` using the supplied catalog
    and be readable by the local map decoder.
    Rows differing from the original are rejected even outside the selection:
    no edits, layer tags, or extension fields are synthesized into the XML.
    """
    source_rows = _ready_rows(source_xml, model_catalog)
    groups, layer_rows, membership = _snapshot_layers(layers)
    if type(selected_layers) not in (list, tuple):
        raise ValueError('invalid selected layers')
    _layer_names(selected_layers)
    selected = set(selected_layers)
    if not selected <= groups.keys():
        raise ValueError('unknown selected layer')

    if layer_rows.keys() != {row['handle'] for row in source_rows}:
        raise ValueError('layer placements must match all source placement IDs')
    for row in source_rows:
        handle = row['handle']
        if _encode(layer_rows[handle]) != _encode(row):
            raise ValueError(f'layer placement {handle} does not match source XML')

    keep = [membership[row['handle']] in selected for row in source_rows]
    expected = [row for row, retain in zip(source_rows, keep) if retain]
    if not expected:
        raise ValueError('selected layers contain no placements')
    output = _select_xml(source_xml, keep)
    _check_map_decoder(source_xml)
    if _encode(_ready_rows(output, model_catalog)) != _encode(expected):
        raise ValueError('exported XML does not match selected source placements')
    _check_map_decoder(output)
    return output
