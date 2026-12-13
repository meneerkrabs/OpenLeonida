"""OpenLeonidaLoader project MCP: source-derived destinations and v0.6 XML export."""
import ast, functools, json, pathlib, re, sys, xml.etree.ElementTree as ET
from dataclasses import asdict
SOURCE=pathlib.Path(__file__).resolve().parents[1]/'LeonidaMenu/src/tables/decoded.c'
@functools.lru_cache(maxsize=2)
def catalog(table):
    arr,blob={'places':('kPlaces','kPlaceText'),'secrets':('kSecrets','kSecretText')}[table]
    src = SOURCE.read_text(encoding='utf-8')
    # Match the generated C string tokens, not the first semicolon: a name
    # can contain semicolons or escaped quotes, and span two literals.
    token = r'"(?:\\[^\n]|[^"\\\n])*"'
    initializer = re.search(rf'^const char {blob}\[\d+\][^\n=]*=\s*((?:{token}\s*)+);', src, re.MULTILINE)
    if initializer is None:
        raise ValueError(f'Cannot read destination name table {blob}')
    data = b''.join(ast.literal_eval('b' + s) for s in re.findall(token, initializer[1]))
    rows = src.split('const PlaceRow ' + arr + '[', 1)[1].split('= {', 1)[1].split('};', 1)[0]
    out = []
    for i,rec in enumerate(re.findall(r'\{([^{}]+)\}',rows)):
        fields=[s.strip() for s in rec.split(',')];idx=int(fields[4].rstrip('u'),0);name=data[idx:data.index(b'\0',idx)].decode('utf-8',errors='replace');out.append(dict(table=table,index=i,name=name,xyz=[float.fromhex(v.rstrip('f')) for v in fields[:3]]))
    return out
schema={'table':{'type':'string','enum':['places','secrets']},'index':{'type':'integer','minimum':0}}
def tool(name,desc,props):return dict(name=name,description=desc,inputSchema=dict(type='object',properties=props,required=list(props),additionalProperties=False))
tools: list[dict] = [tool('destination','Read a destination from the compiled-in menu source tables.',schema),tool('search','Find up to 30 matching destinations; no console needed.',{'query':{'type':'string','minLength':1}}),tool('teleport_xml','Generate Saved Locations XML for Leonida v0.6; does not execute a teleport.',schema)]
tools.append(tool('load_map','Load a map once via the English Saved maps (XML) page on the paired PS5. Verifies the new console log; may spawn duplicate objects if used twice.',{'name':{'type':'string'}}))
tools.append(tool('status','Challenge the OpenLeonida native status-only test build. Does not launch anything or attest game/menu state.',{}))
tools.append(tool('teleport','Teleport the player to world x,y,z (metres, Z up) via the OpenLeonida menu over the file bridge. No Remote Play.',{'x':{'type':'number'},'y':{'type':'number'},'z':{'type':'number'}}))
tools.append(tool('native_call','Call one game native by handler address with raw 64-bit slots over the menu bridge. Slots: "0x..." hex, decimal, or "f:1.5" for a float slot. Returns four result lanes.',{'handler':{'type':'string'},'args':{'type':'array','items':{'type':'string'}}}).copy())
tools.append(tool('saved_locations','List the saved teleport locations shown in the running OpenLeonida menu (Teleport > Saved locations), read from /data/leonida/xml/teleports on the PS5.',{}))
tools.append(tool('save_location','Write a saved teleport location (Leonida v0.6 XML) into /data/leonida/xml/teleports on the PS5 via the running OpenLeonida menu; it appears in Teleport > Saved locations. The name comes from here (no PS5 keyboard).',{'name':{'type':'string'},'x':{'type':'number'},'y':{'type':'number'},'z':{'type':'number'}}))
tools.append(tool('menu_status','Challenge the menu file transport; requires an active menu build with accessible mailbox. Not the standalone probe.',{}))
tools.append(tool('menu_page','List every row of a page of the running OpenLeonida menu over the menu bridge: row, type, action, arg, current value and label. No controller, no screen.',{'page':{'type':'integer'}}))
tools.append(tool('menu_set','Set a toggle, slider or choice row of the running OpenLeonida menu to a value over the menu bridge; the menu clamps to the row range and the reply carries the stored value.',{'page':{'type':'integer'},'row':{'type':'integer'},'value':{'type':'integer'}}))
tools.append(tool('menu_run','Run an action row of the running OpenLeonida menu over the menu bridge, as an OK press on that row would. Does not open or close the menu. Sent once.',{'page':{'type':'integer'},'row':{'type':'integer'}}))
tools.append(tool('menu_state','Read the running OpenLeonida menu state over the menu bridge: open flag, current page, selected row and submenu depth.',{}))

tools.append(tool('flatdeck_helm','Flatdeck-only helm request via menu page 124 row 1 toggle "Flatdeck helm" (exact row, type and label are verified live before menu_set and read back after). action: status, activate or stop. Refuses with the missing contract if the row is absent. active is a request, not proof of movement.',{'action':{'type':'string','enum':['status','activate','stop']}}))

if __package__:
    from .build_geometry import Anchor, measure_between, projected_clear_width
    from .menu_index import KINDS, load_menu_index
    from .scene_preview import MAX_CATALOG_HASHES, MAX_ENTRIES, MAX_U64, MAX_XML_BYTES, preview_scene
    # scene_build_layers currently imports its sibling scene_preview by script name.
    # Make the fixed local directory available only while importing that host API.
    sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
    try:
        from .scene_build_layers import MAX_LAYERS, diff_scenes, plan_layer_reload, scene_revision
        from .scene_layer_export import export_scene_layers
    finally:
        sys.path.pop(0)
else:
    from build_geometry import Anchor, measure_between, projected_clear_width
    from menu_index import KINDS, load_menu_index
    from scene_build_layers import MAX_LAYERS, diff_scenes, plan_layer_reload, scene_revision
    from scene_layer_export import export_scene_layers
    from scene_preview import MAX_CATALOG_HASHES, MAX_ENTRIES, MAX_U64, MAX_XML_BYTES, preview_scene

MENU_QUERY_MAX = 256
MENU_LIMIT_DEFAULT = 20
MENU_LIMIT_MAX = 50


def offline_tool(name, description, properties, required) -> dict:
    spec = tool(name, description, properties)
    spec['inputSchema']['required'] = required
    spec['annotations'] = {'readOnlyHint': True, 'openWorldHint': False}
    return spec


tools.append(offline_tool(
    'menu_search',
    'Search compiled-in menu labels and paths offline; does not inspect the live menu. '
    'Returns stable source IDs, paths, and dataset availability.',
    {
        'query': {'type': 'string', 'minLength': 1, 'maxLength': MENU_QUERY_MAX},
        'kind': {'type': 'string', 'enum': list(KINDS)},
        'limit': {'type': 'integer', 'minimum': 1, 'maximum': MENU_LIMIT_MAX,
                  'default': MENU_LIMIT_DEFAULT},
    }, ['query'],
))
tools.append(offline_tool(
    'scene_preview',
    'Validate inline Spooner v1 XML offline; does not load or spawn anything. '
    'Model membership is unknown without a caller-provided authoritative catalog. '
    'Ready means offline validation passed, not that any live scene was checked.',
    {
        'xml': {'type': 'string', 'minLength': 1, 'maxLength': MAX_XML_BYTES,
                'description': f'Inline XML, at most {MAX_XML_BYTES} UTF-8 bytes; no file paths.'},
        'model_catalog': {'type': 'array', 'maxItems': MAX_CATALOG_HASHES,
                          'items': {'type': 'integer', 'minimum': 1, 'maximum': MAX_U64},
                          'description': 'Authoritative model hashes supplied by the caller.'},
    }, ['xml'],
))


BUILD_TOOLS = {}
XYZ = {'type': 'array', 'minItems': 3, 'maxItems': 3, 'items': {'type': 'number'}}
MAX_BOUNDARY_SAMPLES = 1024
BOUNDARY = {'type': 'array', 'minItems': 1, 'maxItems': MAX_BOUNDARY_SAMPLES, 'items': XYZ}
TRANSFORM_OPERATIONS = ('local_to_world', 'world_to_local', 'snap_local', 'snap_world')
NO_GRID_STEP = object()


def build_tool(name, description, properties, required, handler):
    spec = offline_tool(name, description, properties, required)
    tools.append(spec)
    BUILD_TOOLS[name] = (spec['inputSchema'], handler)


def invoke_build_tool(name, arguments):
    schema, handler = BUILD_TOOLS[name]
    if (not isinstance(arguments, dict) or set(arguments) - schema['properties'].keys()
            or not set(schema['required']) <= arguments.keys()):
        raise ValueError(f'{name}: expected an argument object matching the input schema')
    try:
        return handler(**arguments)
    except (ValueError, OverflowError) as exc:
        raise ValueError(f'{name}: {exc}') from exc


build_tool('build_measure',
           'Measure signed XYZ offset, 3D distance and horizontal XY distance offline. '
           'Supply points in the same frame and units; no collision or game-state check.',
           {'start': XYZ, 'end': XYZ}, ['start', 'end'],
           lambda start, end: asdict(measure_between(start, end)))


def build_projected_width(start_boundary, end_boundary, axis):
    for boundary in (start_boundary, end_boundary):
        if not isinstance(boundary, list) or not 1 <= len(boundary) <= MAX_BOUNDARY_SAMPLES:
            raise ValueError(f'each boundary must be an array of 1–{MAX_BOUNDARY_SAMPLES} points')
    return {'projected_width': projected_clear_width(start_boundary, end_boundary, axis)}


def build_transform(operation, origin, point, yaw_degrees=0, grid_step=NO_GRID_STEP):
    if operation not in TRANSFORM_OPERATIONS:
        raise ValueError('unknown transform operation')
    snapping = operation in ('snap_local', 'snap_world')
    if snapping != (grid_step is not NO_GRID_STEP):
        raise ValueError('grid_step is required for snapping and not accepted for conversion')
    anchor = Anchor(origin, yaw_degrees)
    transform = getattr(anchor, operation)  # Only the four literal operations above.
    return {'point': transform(point, grid_step) if snapping else transform(point)}


build_tool('build_projected_width',
           'Measure the projected gap between supplied boundary samples along a nonzero XYZ axis '
           'pointing from start to end. Not a collision, passage, or clearance check.',
           {'start_boundary': BOUNDARY, 'end_boundary': BOUNDARY, 'axis': XYZ},
           ['start_boundary', 'end_boundary', 'axis'], build_projected_width)
build_tool('build_transform',
           'Convert or grid-snap XYZ points offline using a translated, yaw-only Cartesian anchor. '
           'Positive yaw rotates +X toward +Y; this is not a game-heading conversion. '
           'Supply grid_step only for snap_local or snap_world; they return the same frame as the input.',
           {'operation': {'type': 'string', 'enum': list(TRANSFORM_OPERATIONS)},
            'origin': XYZ, 'point': XYZ, 'yaw_degrees': {'type': 'number', 'default': 0},
            'grid_step': {'type': 'number', 'exclusiveMinimum': 0}},
           ['operation', 'origin', 'point'], build_transform)


def placement_array_schema():
    axes = ('X', 'Y', 'Z', 'Pitch', 'Roll', 'Yaw')
    placement = {
        'handle': {'type': 'integer', 'minimum': 1, 'maximum': MAX_U64,
                   'description': 'Stable source ID, not a live game handle.'},
        'model': {'type': 'string', 'pattern': '^0x[1-9a-f][0-9a-f]{0,15}$'},
        'label': {'type': 'string', 'minLength': 1, 'maxLength': 256},
        'transform': {'type': 'object', 'properties': {key: {'type': 'number'} for key in axes},
                      'required': list(axes), 'additionalProperties': False},
        'scale': {'type': 'number', 'exclusiveMinimum': 0},
        'frozen': {'type': 'boolean'},
        'visible': {'type': 'boolean'},
    }
    return {'type': 'array', 'maxItems': MAX_ENTRIES,
            'items': {'type': 'object', 'required': list(placement),
                      'properties': {**placement, 'collision_proof': {'type': 'boolean'}},
                      'additionalProperties': True}}


PLACEMENTS = placement_array_schema()
LAYER_NAME = {'type': 'string', 'minLength': 1, 'maxLength': 128}
LAYERED_SCENE = {'type': 'object', 'minProperties': 1, 'maxProperties': MAX_LAYERS,
                 'propertyNames': LAYER_NAME, 'additionalProperties': PLACEMENTS,
                 'description': f'Layer names mapped to inline placement arrays. Include empty layers. '
                                f'At most {MAX_ENTRIES} placements total per scene.'}


def build_layer_export(xml, layers, selected_layers, model_catalog):
    if not isinstance(xml, str) or not 1 <= len(xml) <= MAX_XML_BYTES:
        raise ValueError(f'expected nonempty inline XML within {MAX_XML_BYTES} UTF-8 bytes')
    if (not isinstance(model_catalog, list) or not 1 <= len(model_catalog) <= MAX_CATALOG_HASHES
            or not all(type(model) is int and 1 <= model <= MAX_U64 for model in model_catalog)):
        raise ValueError(f'model_catalog must contain 1–{MAX_CATALOG_HASHES} positive unsigned 64-bit integers')
    output = export_scene_layers(xml.encode('utf-8'), layers, selected_layers, set(model_catalog))
    return {'xml': output.decode('utf-8')}


build_tool('scene_layer_export',
           'Return standalone Spooner XML for explicitly selected layers, offline. Supply the '
           'original inline XML, its complete preview placements grouped by layer, and an '
           'authoritative model catalog. Preserves source IDs and reference coordinates; '
           'does not read or write files or load anything into GTA.',
           {'xml': {'type': 'string', 'minLength': 1, 'maxLength': MAX_XML_BYTES},
            'layers': LAYERED_SCENE,
            'selected_layers': {'type': 'array', 'minItems': 1, 'maxItems': MAX_LAYERS,
                                'uniqueItems': True, 'items': LAYER_NAME},
            'model_catalog': {'type': 'array', 'minItems': 1, 'maxItems': MAX_CATALOG_HASHES,
                              'items': {'type': 'integer', 'minimum': 1, 'maximum': MAX_U64}}},
           ['xml', 'layers', 'selected_layers', 'model_catalog'], build_layer_export)

build_tool('scene_diff',
           'Compare two inline placement snapshots offline by stable source handle. '
           'Returns added, removed, moved (transform only), and changed placements.',
           {'before': PLACEMENTS, 'after': PLACEMENTS}, ['before', 'after'], diff_scenes)
build_tool('scene_revision',
           'Compute the content revision of a complete inline layered scene offline. '
           'Pass this revision as expected_base_revision when planning selected-layer replacement.',
           {'scene': LAYERED_SCENE}, ['scene'], lambda scene: {'revision': scene_revision(scene)})
build_tool('scene_layer_plan',
           'Plan replacement of only the selected layers offline. Supply complete base and desired '
           'snapshots declaring the same layers and a revision of the whole base. Boundaries between '
           'selected and unselected layers may not be crossed by an existing source ID. This is data '
           'only; nothing is loaded, written, spawned, or applied.',
           {'base': LAYERED_SCENE, 'desired': LAYERED_SCENE,
            'selected_layers': {'type': 'array', 'minItems': 1, 'maxItems': MAX_LAYERS,
                                'uniqueItems': True, 'items': LAYER_NAME},
            'expected_base_revision': {'type': 'string', 'minLength': 64, 'maxLength': 64,
                                       'pattern': '^[0-9a-f]{64}$'}},
           ['base', 'desired', 'selected_layers', 'expected_base_revision'], plan_layer_reload)


def menu_search(arguments):
    if not isinstance(arguments, dict) or set(arguments) - {'query', 'kind', 'limit'}:
        raise ValueError('menu_search: expected only query, kind, and limit')
    query = arguments.get('query')
    kind = arguments.get('kind')
    limit = arguments.get('limit', MENU_LIMIT_DEFAULT)
    if not isinstance(query, str) or len(query) > MENU_QUERY_MAX or not query.strip():
        raise ValueError(f'menu_search: query must be nonblank and at most {MENU_QUERY_MAX} characters')
    if 'kind' in arguments and kind not in KINDS:
        raise ValueError('menu_search: kind must be location, vehicle, outfit, or setting')
    if type(limit) is not int or not 1 <= limit <= MENU_LIMIT_MAX:
        raise ValueError(f'menu_search: limit must be an integer from 1 to {MENU_LIMIT_MAX}')

    index = _catalog.index(load_menu_index)
    return {
        'source': 'compiled_in_menu_tables',
        'datasets': {name: {'count': status.count, 'reason': status.reason}
                     for name, status in index.datasets.items()},
        'matches': [{'id': entry.id, 'kind': entry.kind, 'label': entry.label, 'path': entry.path}
                    for entry in index.search(query, kind=kind, limit=limit)],
    }


def scene_preview(arguments):
    if not isinstance(arguments, dict) or set(arguments) - {'xml', 'model_catalog'}:
        raise ValueError('scene_preview: expected only xml and optional model_catalog')
    xml = arguments.get('xml')
    if not isinstance(xml, str) or not 1 <= len(xml) <= MAX_XML_BYTES:
        raise ValueError(f'scene_preview: expected nonempty inline XML within {MAX_XML_BYTES} UTF-8 bytes')
    models = arguments.get('model_catalog', [])
    if (not isinstance(models, list) or len(models) > MAX_CATALOG_HASHES
            or not all(type(model) is int and 1 <= model <= MAX_U64 for model in models)):
        raise ValueError(f'scene_preview: model_catalog must be an array of at most '
                         f'{MAX_CATALOG_HASHES} positive unsigned 64-bit integers')
    try:
        blob = xml.encode('utf-8')
    except UnicodeEncodeError as exc:
        raise ValueError('scene_preview: expected UTF-8 XML') from exc
    try:
        report = preview_scene(blob, set(models))
    except ValueError as exc:
        raise ValueError(f'scene_preview: {exc}') from exc
    report['model_catalog_source'] = 'caller_provided' if 'model_catalog' in arguments else 'not_provided'
    return report


from route_feature_tools import HANDLERS as ROUTE_HANDLERS, TOOL_SPECS as ROUTE_TOOL_SPECS
from bound_route_feature_tool import HANDLERS as BOUND_ROUTE_HANDLERS, TOOL_SPECS as BOUND_ROUTE_TOOL_SPECS
from preset_feature_tools import TOOL_HANDLERS as PRESET_HANDLERS, TOOL_SPECS as PRESET_TOOL_SPECS, invoke as invoke_preset_tool

tools.extend(ROUTE_TOOL_SPECS)
tools.extend(BOUND_ROUTE_TOOL_SPECS)
tools.extend(PRESET_TOOL_SPECS)

if __package__:
    from .catalog_reload import Catalog, DESCRIPTIONS as CATALOG_TOOLS, MUTATIONS as CATALOG_WRITES
else:
    from catalog_reload import Catalog, DESCRIPTIONS as CATALOG_TOOLS, MUTATIONS as CATALOG_WRITES

_catalog = Catalog()
for _name, _description in CATALOG_TOOLS.items():
    _props = {'expected_revision': {'type': 'string', 'pattern': '^[a-f0-9]{64}$'}} if _name in CATALOG_WRITES else {}
    tools.append(tool(_name, 'Host catalog only, not the PS5 menu. ' + _description, _props))

def invoke(n,a):
    if isinstance(n, str) and n in CATALOG_TOOLS:
        return _catalog.invoke(n, a, load_menu_index)
    if isinstance(n, str) and n in ROUTE_HANDLERS:return ROUTE_HANDLERS[n](a)
    if isinstance(n, str) and n in BOUND_ROUTE_HANDLERS:return BOUND_ROUTE_HANDLERS[n](a)
    if isinstance(n, str) and n in PRESET_HANDLERS:return invoke_preset_tool(n,a)
    if n=='menu_search':return menu_search(a)
    if n=='scene_preview':return scene_preview(a)
    if isinstance(n, str) and n in BUILD_TOOLS:return invoke_build_tool(n,a)
    if n=='teleport' and set(a)=={'x','y','z'}:
        from teleport import teleport
        try:return teleport(a['x'],a['y'],a['z'])
        except Exception as e:raise ValueError(str(e)) from e
    if n=='native_call' and set(a)<= {'handler','args'} and isinstance(a.get('handler'),str):
        from teleport import _rpc
        args=a.get('args') or []
        if not isinstance(args,list) or not all(isinstance(x,str) for x in args):raise ValueError('args must be a list of strings')
        try:
            r=_rpc('tools/call',{'name':'native_call','arguments':{'handler':a['handler'],'args':args}},tries=60)
        except Exception as e:raise ValueError(str(e)) from e
        res=r.get('result') or {}
        if res.get('isError'):raise ValueError(res['content'][0]['text'])
        return res['content'][0]['text']
    if n=='saved_locations' and not a:
        from saved_locations import list_locations
        try:return list_locations()
        except Exception as e:raise ValueError(str(e)) from e
    if n=='save_location' and set(a)=={'name','x','y','z'}:
        from saved_locations import save
        try:return save(a['name'],a['x'],a['y'],a['z'])
        except Exception as e:raise ValueError(str(e)) from e
    if n in ('menu_page','menu_set','menu_run','menu_state'):
        import menu_rows
        want={'menu_page':('page',),'menu_set':('page','row','value'),'menu_run':('page','row'),'menu_state':()}[n]
        if not isinstance(a,dict) or set(a)!=set(want):raise ValueError(n+' expects exactly: '+(', '.join(want) or 'no arguments'))
        return getattr(menu_rows,n)(*(a[k] for k in want))
    if n=='flatdeck_helm':
        if not isinstance(a,dict) or set(a)!={'action'}:raise ValueError('flatdeck_helm expects exactly: action')
        import flatdeck_helm
        return flatdeck_helm.run(a['action'])
    if n=='menu_status' and not a:
        from menu_status import check
        try:return check()
        except Exception as e:raise ValueError('Menu status unknown: '+str(e)) from e
    if n=='status' and not a:
        from status_probe import check
        try:return check()
        except Exception as e:raise ValueError(str(e)) from e
    if n=='load_map' and set(a)=={'name'}:
        from load_map import load
        try:return load(a['name'])
        except Exception as e:raise ValueError(str(e)) from e
    if n=='search' and set(a)=={'query'} and isinstance(a['query'],str) and a['query'].strip():return [r for t in ('places','secrets') for r in catalog(t) if a['query'].strip().casefold() in r['name'].casefold()][:30]
    if n not in ('destination','teleport_xml') or set(a)!=set(schema) or a['table'] not in ('places','secrets') or type(a['index'])!=int or not 0<=a['index']<len(catalog(a['table'])):raise ValueError('Invalid tool or destination')
    r=catalog(a['table'])[a['index']];
    if n=='destination':return r
    root=ET.Element('Teleports',version='2');ET.SubElement(root,'Location',{'name':r['name'],'author':'OpenLeonidaLoader',**dict(zip('xyz',map(str,r['xyz'])))});return ET.tostring(root,encoding='unicode')
def main():
    for line in sys.stdin:
        try:q=json.loads(line)
        except RecursionError:
            print(json.dumps({'jsonrpc': '2.0', 'id': None, 'error': {
                'code': -32700, 'message': 'JSON nesting exceeds the parser limit',
            }}), flush=True)
            continue
        except ValueError:continue
        if not isinstance(q,dict) or 'id' not in q:continue
        reply={'jsonrpc':'2.0','id':q['id']};m=q.get('method');p=q.get('params',{});res={}
        if m=='initialize':res=dict(protocolVersion='2025-06-18',capabilities={'tools':{}},serverInfo={'name':'openleonida','version':'0.1'})
        elif m=='ping':res={}
        elif m=='tools/list':res={'tools':tools}
        elif m=='tools/call':
            try:res={'content':[{'type':'text','text':json.dumps(invoke(p['name'],p.get('arguments',{})),ensure_ascii=False,allow_nan=False)}]}
            except (ValueError,KeyError,TypeError) as e:res={'isError':True,'content':[{'type':'text','text':str(e)}]}
        else:reply['error']={'code':-32601,'message':'Unsupported method'}
        if 'error' not in reply:reply['result']=res
        print(json.dumps(reply),flush=True)
if __name__=='__main__':main()
