import json,pathlib,subprocess,tempfile,unittest
M=pathlib.Path(__file__).resolve().parents[1]
class Channel(unittest.TestCase):
 def test_tick_reads_challenge(self):
  with tempfile.TemporaryDirectory() as td:
   p=pathlib.Path(td); src=M/'src/menu_file_channel.c';self.assertTrue(src.exists(),'no file transport in menu');driver=p/'driver.c';driver.write_text('#include "menu_lifecycle.h"\nint main(void){ol_menu_tick_completed();return 0;}');exe=p/'tick';subprocess.run(['cc','-std=c17','-DOL_FILE_STATUS','-DOL_STATUS_DIR="'+td+'"','-I'+str(M/'src'),str(driver),str(src),str(M/'src/menu_lifecycle.c'),'-o',str(exe)],check=True)
   for token in ['bad','0'*32,'a'*32]:
    (p/'request').write_text(token);subprocess.run([str(exe)],check=True)
    if token=='bad':self.assertFalse((p/'response').exists());continue
    r=json.loads((p/'response').read_text());self.assertEqual((r['nonce'],r['component'],r['menu_ready']),(token,'openleonida-menu',True))
