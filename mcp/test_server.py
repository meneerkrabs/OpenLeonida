import json, pathlib, subprocess, sys, unittest
ROOT=pathlib.Path(__file__).parent
class Test(unittest.TestCase):
 def test_place(self):
  self.assertTrue((ROOT/'server.py').exists(),'MCP entry point missing')
  msgs=[('initialize',{}),('tools/list',{}),('tools/call',{'name':'destination','arguments':{'table':'places','index':0}}),('tools/call',{'name':'destination','arguments':{'table':'places','index':-1}})]
  inp=''.join(json.dumps(dict(jsonrpc='2.0',id=i,method=m,params=p))+'\n' for i,(m,p) in enumerate(msgs));p=subprocess.run([sys.executable,str(ROOT/'server.py')],input=inp,text=True,capture_output=True,check=True);rows=[json.loads(l)['result'] for l in p.stdout.splitlines()];self.assertEqual(rows[1]['tools'][0]['name'],'destination');self.assertFalse(rows[2].get('isError'), rows[2]);self.assertEqual(json.loads(rows[2]['content'][0]['text'])['name'],'Delights Cabaret');self.assertTrue(rows[3]['isError'])

 def test_refreshed_catalog_preserves_order_and_utf8(self):
  from server import catalog
  places = catalog('places')
  self.assertEqual(len(places), 1563)
  self.assertEqual(places[13]['name'], 'Benson Rentals')
  self.assertTrue(any(row['name'] == 'Salon Pérez' for row in places))
  self.assertEqual(len(catalog('secrets')), 566)
if __name__=='__main__':unittest.main()
