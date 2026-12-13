from pathlib import Path
import unittest,sys,subprocess,tempfile
class Hold(unittest.TestCase):
 def test_no_dispatch_during_hold(self):
  import os
  with tempfile.TemporaryDirectory() as h:
   p=Path(h)/'.config/openleonida/maintenance-hold';p.parent.mkdir(parents=True);p.touch()
   script=Path(__file__).with_name('deploy_menu.py');src=script.read_text().split('    a = ap.parse_args()')[1].split('    c = a.console')[0]
   self.assertIn('maintenance-hold',src)
   res=subprocess.run([sys.executable,str(script),'--apply'],capture_output=True,env=dict(os.environ,HOME=h),text=True,timeout=4)
   self.assertEqual(res.returncode,2);self.assertIn('maintenance-hold',res.stderr)
if __name__=='__main__':unittest.main()
