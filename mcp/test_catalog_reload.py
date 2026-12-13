import json, shutil, subprocess, sys, tempfile, unittest
from pathlib import Path

class Reload(unittest.TestCase):
 def test_stdio(self):
  src=Path(__file__).resolve().parent
  with tempfile.TemporaryDirectory() as tmp:
   root=Path(tmp); m=root/'mcp'; m.mkdir(); tables=root/'LeonidaMenu/src/tables'; tables.mkdir(parents=True)
   for f in src.glob('*.py'): shutil.copyfile(f,m/f.name)
   for f in ('menu_pages.c','decoded.c','menu_settings.c'): shutil.copyfile(src.parent/'LeonidaMenu/src/tables'/f,tables/f)
   p=subprocess.Popen([sys.executable,'-B',str(m/'server.py')],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True,cwd=m)
   stdin, stdout = p.stdin, p.stdout
   assert stdin is not None and stdout is not None
   try:
    def rpc(method,**params):
     print(json.dumps(dict(jsonrpc='2.0',id=1,method=method,params=params)),file=stdin,flush=True)
     return json.loads(stdout.readline())['result']
    def call(name,error=False,**args):
     r=rpc('tools/call',name=name,arguments=args);self.assertEqual(r.get('isError',False),error,r if r.get('isError') else name)
     return {} if error else json.loads(r['content'][0]['text'])
    names={x['name'] for x in rpc('tools/list')['tools']}
    self.assertFalse({'menu_version','menu_validate','menu_reload','menu_health','menu_rollback'}-names)
    old=call('menu_version')['revision'];call('menu_rollback',True,expected_revision=old)
    f=tables/'menu_settings.c';f.write_text(f.read_text().replace('Save settings','HarborTrial'))
    new=call('menu_validate')['revision'];self.assertNotEqual(new,old)
    def matches():return call('menu_search',query='HarborTrial')['matches']
    self.assertFalse(matches());call('menu_reload',True,expected_revision=old)
    self.assertTrue(call('menu_reload',expected_revision=new)['changed']);self.assertTrue(matches())
    self.assertFalse(call('menu_reload',expected_revision=new)['changed'])
    f.write_text('broken');call('menu_reload',True,expected_revision=new);self.assertTrue(matches())
    self.assertFalse(call('menu_health')['disk_valid']);call('menu_rollback',True,expected_revision=old)
    self.assertEqual(call('menu_rollback',expected_revision=new)['revision'],old);self.assertFalse(matches())
    call('menu_reload',True,path='x');call('menu_version',True,target='ps5')
   finally:
    stdin.close();p.wait(timeout=5);stdout.close()
