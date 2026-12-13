import json,pathlib,subprocess,tempfile,time,unittest
ROOT=pathlib.Path(__file__).parent
class Native(unittest.TestCase):
 def test_two_sessions(self):
  self.assertTrue((ROOT/'status.c').is_file(), 'native status target missing')
  with tempfile.TemporaryDirectory() as d:
   p=pathlib.Path(d);subprocess.run(['cc','-Wall','-Werror','-DSTATUS_DIR="'+d+'"','-DBUILD_ID="test-build"',str(ROOT/'status.c'),'-o',str(p/'probe')],check=True);sessions=[]
   for seed in ['1','2']:
    nonce=seed*32;(p/'request').write_text(nonce);subprocess.run([str(p/'probe'),'once'],check=True);r=json.loads((p/'response').read_text());self.assertEqual((r['nonce'],r['build'],r['menu_loaded']),(nonce,'test-build',False));sessions.append(r['session'])
   self.assertNotEqual(*sessions)
