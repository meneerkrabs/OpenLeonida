import json,pathlib,subprocess,tempfile,unittest,secrets
M=pathlib.Path(__file__).resolve().parents[1];L=M.parent/'LeonidaLoader'
def call(i,n):return json.dumps({'jsonrpc':'2.0','id':i,'method':'tools/call','params':{'name':'menu_status','arguments':{'nonce':n}}})
class Bridge(unittest.TestCase):
 def test_file_to_tick_and_back(self):
  src=L/'source/bridge.c';self.assertTrue(src.exists(),'no loader bridge')
  with tempfile.TemporaryDirectory() as t:
   d=pathlib.Path(t);exe=d/'w'
   subprocess.run(['cc','-Wall','-Werror','-DOL_TICK_RPC','-I'+str(M/'src'),'-I'+str(L/'source'),str(M/'tests/bridge_worker.c'),str(M/'tests/mcp_host_stub.c'),str(src),*[str(M/'src'/f) for f in ('menu_lifecycle.c','mcp_protocol.c','tick_rpc.c')],'-o',str(exe)],check=True)
   w=subprocess.Popen([str(exe),t],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True)
   def do(c):w.stdin.write(c+'\n');w.stdin.flush();return w.stdout.readline().strip()
   def text():return json.loads((d/'response').read_text())['result']['content'][0]['text']
   try:
    a,b,c=(secrets.token_hex(16) for _ in range(3))
    self.assertEqual(do('step'),'0')                      # no request file
    (d/'request').write_text(call(1,a));self.assertEqual(do('step'),'1')   # delivered
    self.assertEqual(do('step'),'0');self.assertFalse((d/'response').exists())  # no tick: no answer
    do('tick');self.assertEqual(do('step'),'2');self.assertIn('nonce='+a+' session='+a+' tick=',text())
    self.assertEqual(do('step'),'0')                      # same request is not replayed
    (d/'request').write_text(call(2,b));do('step');do('tick');do('tick');self.assertEqual(do('step'),'2')
    self.assertIn('nonce='+b+' session='+a+' tick=',text())
    (d/'response').unlink();(d/'request').write_text(call(3,c));do('gone')
    self.assertEqual(do('step'),'-1');self.assertFalse((d/'response').exists())  # game gone: bridge alone never answers
    do('back');do('badmagic');self.assertEqual(do('step'),'-2');self.assertFalse((d/'response').exists())
   finally:
    w.kill();w.wait();w.stdin.close();w.stdout.close()