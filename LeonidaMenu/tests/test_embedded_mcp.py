import ctypes,json,pathlib,struct,subprocess,tempfile,unittest
M=pathlib.Path(__file__).resolve().parents[1]
class Embedded(unittest.TestCase):
 def test_protocol(self):
  src=M/'src/mcp_protocol.c'; self.assertTrue(src.exists(),'no embedded MCP handler')
  with tempfile.TemporaryDirectory() as t:
   so=pathlib.Path(t)/'test.so'
   subprocess.run(['cc','-shared','-fPIC','-I'+str(M/'src'),str(src),str(M/'src/menu_lifecycle.c'),str(M/'tests/mcp_host_stub.c'),str(M/'src/savedloc.c'),str(M/'src/osk.c'),str(M/'src/mcp_savedloc.c'),str(M/'tests/fs_client_stub.c'),'-o',str(so)],check=True)
   lib=ctypes.CDLL(str(so));lib.ol_mcp_dispatch.argtypes=[ctypes.c_char_p,ctypes.c_char_p,ctypes.c_uint];buf=ctypes.create_string_buffer(4096)
   def run(obj):
    n=lib.ol_mcp_dispatch(json.dumps(obj).encode(),buf,len(buf));return json.loads(buf.value) if n>0 else None
   def req(method,params):return run(dict(jsonrpc='2.0',id=7,method=method,params=params))
   self.assertEqual(req('initialize',{})['result']['serverInfo']['name'],'OpenLeonidaMenu')
   self.assertIsNone(run(dict(jsonrpc='2.0',method='notifications/initialized')))
   reply=req('tools/list',{})
   assert reply is not None
   listed=reply['result']['tools']
   tools=[x['name'] for x in listed]
   native=next(t for t in listed if t['name']=='native_call')
   self.assertEqual(native['inputSchema']['properties']['args']['maxItems'],16)
   self.assertEqual(tools,['menu_status','teleport','native_call','scratch_write','spooner_spawn','spooner_spawn_status','map_load','map_status','scratch_read','call_fn','saved_locations','save_location','menu_page','menu_set','menu_run','menu_state'])
   p={'name':'menu_status','arguments':{'nonce':'a'*32}}
   self.assertTrue(req('tools/call',p)['result']['isError'])
   lib.ol_menu_tick_completed()
   r=req('tools/call',p);self.assertEqual(r['id'],7);self.assertIn('a'*32,r['result']['content'][0]['text'])
   tp=req('tools/call',{'name':'teleport','arguments':{'x':219.32,'y':-256.91,'z':30.86}})
   self.assertNotIn('isError',tp['result']);self.assertIn('x=219.32 y=-256.91 z=30.86',tp['result']['content'][0]['text'])
   self.assertEqual(int(ctypes.c_int.in_dll(lib,'ol_host_tp_calls').value),1)
   xs=(ctypes.c_float*3).in_dll(lib,'ol_host_tp');self.assertAlmostEqual(xs[0],219.32,places=2);self.assertAlmostEqual(xs[1],-256.91,places=2)
   self.assertTrue(req('tools/call',{'name':'teleport','arguments':{'x':'nan','y':0,'z':0}})['result']['isError'])
   for value in ('50000.0001','-50001','1e39','1e309','0e309','1e4294967296','NaN','Infinity','-Infinity'):
    raw=json.dumps(dict(jsonrpc='2.0',id=7,method='tools/call',params={'name':'teleport','arguments':{'x':'VALUE','y':2,'z':3}})).replace('"VALUE"',value)
    self.assertGreater(lib.ol_mcp_dispatch(raw.encode(),buf,len(buf)),0)
    self.assertTrue(json.loads(buf.value)['result'].get('isError'),value)
   self.assertTrue(req('tools/call',{'name':'teleport','arguments':{'x':1,'y':2,'z':49999.001}})['result']['isError'])
   self.assertEqual(ctypes.c_int.in_dll(lib,'ol_host_tp_calls').value,1)
   self.assertTrue(req('tools/call',{'name':'save_location','arguments':{'name':'Bad','x':0,'y':1e39,'z':1}})['result']['isError'])
   walk=req('tools/call',{'name':'teleport','arguments':{'x':1,'y':2,'z':50000,'walk':True}})
   self.assertEqual(walk['result']['content'][0]['text'],'walk queued')
   # native_call: handler + mixed hex/decimal/float slots reach the menu action, lanes come back
   nc=req('tools/call',{'name':'native_call','arguments':{'handler':'0x70d1e10','args':['0x6C0DA6B3A572B265']}})
   self.assertNotIn('isError',nc['result'])
   self.assertIn('handler=0x070d1e10',nc['result']['content'][0]['text'])
   self.assertEqual(int(ctypes.c_uint64.in_dll(lib,'ol_host_native_handler').value),0x70d1e10)
   self.assertEqual(int(ctypes.c_int.in_dll(lib,'ol_host_native_slots').value),1)
   self.assertEqual(int((ctypes.c_uint64*16).in_dll(lib,'ol_host_native_args')[0]),0x6C0DA6B3A572B265)
   fl=req('tools/call',{'name':'native_call','arguments':{'handler':'0x701e120','args':['0x6C0DA6B3A572B265','f:219.32','f:-256.91','f:31','0']}})
   self.assertNotIn('isError',fl['result'])
   slots=(ctypes.c_uint64*16).in_dll(lib,'ol_host_native_args')
   fbits=lambda i: struct.unpack('<f',struct.pack('<I',int(slots[i])&0xffffffff))[0]
   self.assertAlmostEqual(fbits(1),219.32,places=4); self.assertAlmostEqual(fbits(2),-256.91,places=4); self.assertAlmostEqual(fbits(3),31.0,places=4)
   self.assertEqual(int(ctypes.c_int.in_dll(lib,'ol_host_native_slots').value),5)
   self.assertTrue(req('tools/call',{'name':'native_call','arguments':{'handler':'nope'}})['result']['isError'])
   # scratch round trip + call_fn with @offset pointers
   sw=req('tools/call',{'name':'scratch_write','arguments':{'offset':16,'hex':'0d0a2f646174612f78'}})
   self.assertNotIn('isError',sw['result'])
   sr=req('tools/call',{'name':'scratch_read','arguments':{'offset':16,'len':9}})
   self.assertEqual(sr['result']['content'][0]['text'],'hex=0d0a2f646174612f78')
   self.assertTrue(req('tools/call',{'name':'scratch_write','arguments':{'offset':0,'hex':'abc'}})['result']['isError'])
   cf=req('tools/call',{'name':'call_fn','arguments':{'handler':'0x71dd370','args':['@0','@0x60','@0x100']}})
   self.assertEqual(cf['result']['content'][0]['text'],'rax=deadbeefcafe1234')
   self.assertEqual(int(ctypes.c_uint64.in_dll(lib,'ol_host_call_fn_addr').value),0x71dd370)
   self.assertEqual(int(ctypes.c_int.in_dll(lib,'ol_host_call_fn_n').value),3)
   base=ctypes.addressof((ctypes.c_uint8*0x400).in_dll(lib,'ol_scratch'))
   got=(ctypes.c_uint64*6).in_dll(lib,'ol_host_call_fn_args')
   self.assertEqual(int(got[0]),base); self.assertEqual(int(got[1]),base+0x60); self.assertEqual(int(got[2]),base+0x100)
   self.assertTrue(req('tools/call',{'name':'scratch_read','arguments':{'offset':1020,'len':8}})['result']['isError'])
   # Spooner object creator: the tool only queues (the script tick drives it); a busy module refuses.
   ctypes.c_int.in_dll(lib,'ol_host_spooner_accept').value=1
   sp=req('tools/call',{'name':'spooner_spawn','arguments':{'model':'0x6C0DA6B3A572B265'}})
   self.assertEqual(sp['result']['content'][0]['text'],'queued=1');self.assertNotIn('isError',sp['result'])
   self.assertEqual(int(ctypes.c_uint64.in_dll(lib,'ol_host_spooner_model').value),0x6C0DA6B3A572B265)
   ctypes.c_int.in_dll(lib,'ol_host_spooner_accept').value=0;ctypes.c_int.in_dll(lib,'ol_host_spooner_state').value=3
   sp2=req('tools/call',{'name':'spooner_spawn','arguments':{'model':'0x1'}})
   self.assertTrue(sp2['result']['isError']);self.assertEqual(sp2['result']['content'][0]['text'],'queued=0')
   self.assertTrue(req('tools/call',{'name':'spooner_spawn','arguments':{'model':'nope'}})['result']['isError'])
   self.assertTrue(req('tools/call',{'name':'spooner_spawn','arguments':{}})['result']['isError'])
   st=req('tools/call',{'name':'spooner_spawn_status','arguments':{}})
   self.assertTrue(st['result']['content'][0]['text'].startswith('state=3 last_status=0 handle=0000000000000000,0000000000000000'),st['result']['content'][0]['text'])
   self.assertIn('error',req('wrong',{}))
   self.assertIn('error',req('tools/call',{'name':'bad','arguments':{}}))
   # Load a real fixture through the saved-location parser, not a row-index stub.
   from unittest.mock import patch
   folder=pathlib.Path(t)/'data/leonida/xml/teleports'; folder.mkdir(parents=True)
   (folder/'pier.xml').write_text('<Teleports version="2"><Location name="Pier" x="1.25" y="-2.50" z="3.75" /></Teleports>')
   with patch.dict('os.environ',{'OL_FS_ROOT':t}):
    p={'name':'saved_locations','arguments':{}}
    response=req('tools/call',p)
    assert response is not None
    if response['result']['content'][0]['text']=='listing': response=req('tools/call',p)
    assert response is not None
    self.assertEqual(response['result']['content'][0]['text'],'count=1 last_save=none\nPier|1.25|-2.50|3.75')

    # Polling an active deferred listing must not schedule another scan.
    ctypes.c_int.in_dll(lib,'fs_stub_defer').value=1
    p['arguments']={'reload':True}
    self.assertEqual(req('tools/call',p)['result']['content'][0]['text'],'listing')
    p['arguments']={}
    self.assertEqual(req('tools/call',p)['result']['content'][0]['text'],'listing')
    lib.fs_stub_deliver()
    lib.fs_stub_deliver()
    self.assertIn('Pier|1.25',req('tools/call',p)['result']['content'][0]['text'])
