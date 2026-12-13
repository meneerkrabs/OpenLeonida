import json,pathlib,subprocess,tempfile,unittest,secrets
M=pathlib.Path(__file__).resolve().parents[1]
class TickRPC(unittest.TestCase):
 def test_two_then_closed(self):
  with tempfile.TemporaryDirectory() as t:
   exe=pathlib.Path(t)/'worker';src=M/'tests/tick_worker.c';self.assertTrue(src.exists(),'no tick-driven worker')
   subprocess.run(['cc','-DOL_TICK_RPC','-I'+str(M/'src'),str(src),str(M/'tests/mcp_host_stub.c'),*[str(M/'src'/f) for f in ('menu_lifecycle.c','mcp_protocol.c','tick_rpc.c')],'-o',str(exe)],check=True)
   w=subprocess.Popen([str(exe)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True);answers=[];session=None
   try:
    for i in [1,2]:
     n=secrets.token_hex(16);w.stdin.write(json.dumps({'jsonrpc':'2.0','id':i,'method':'tools/call','params':{'name':'menu_status','arguments':{'nonce':n}}})+'\n');w.stdin.flush();r=json.loads(w.stdout.readline());self.assertEqual(r['id'],i);self.assertIn(n,r['result']['content'][0]['text']);answers.append(int(r['result']['content'][0]['text'].split('tick=')[1]))
     if session is None:session=n
     self.assertIn('session='+session+' ',r['result']['content'][0]['text'])
    self.assertLess(*answers);w.stdin.close();self.assertEqual(w.wait(timeout=2),0);self.assertEqual(w.stdout.read(),'');w.stdout.close()
   finally:
    if w.poll() is None:w.kill();w.wait()