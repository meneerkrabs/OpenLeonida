import json,unittest
from unittest.mock import patch
import menu_status as m
class LostAck(unittest.TestCase):
 def call(self,exc,mode):
  self.calls=[]
  def fs(op,**kw):
   self.calls.append(op)
   if op=='files_list':return {}
   if op=='files_write':
    self.q=json.loads(kw['text'])
    if exc:raise exc
    return {}
   if mode=='down':raise ValueError('HTTP 502 connection lost')
   nonce=self.q['params']['arguments']['nonce'] if mode!='stale' else 'X'*32
   text=f"menu_ready=true nonce={nonce} session={'b'*32} tick=99"
   if mode=='partial' and self.calls.count('files_read')==1:return {'text':'{'}
   return {'text':json.dumps({'id':self.q['id'],'result':{'content':[{'type':'text','text':text}]}})}
  with patch.object(m,'fs',fs):return m.check(tries=3,delay=0)
 def test_ack_lost(self):
  for exc in (ValueError('FS_WRITE_BYTES HTTP 502 connection closed'),TimeoutError(),ConnectionResetError()):
   self.assertEqual(self.call(exc,'partial')['tick'],99);self.assertEqual(self.calls.count('files_write'),1)
 def test_stale(self):
  with self.assertRaisesRegex(ValueError,'502'):self.call(ValueError('HTTP 502'),'stale')
  self.assertEqual(self.calls.count('files_read'),3);self.assertEqual(self.calls.count('files_write'),1)
 def test_denied(self):
  with self.assertRaisesRegex(ValueError,'denied'):self.call(ValueError('permission denied'),'ok')
  self.assertNotIn('files_read',self.calls)
 def test_failed_reads(self):
  with self.assertRaisesRegex(ValueError,'502'):self.call(None,'down')
  self.assertEqual(self.calls.count('files_write'),1)
 def test_regular(self):self.assertEqual(self.call(None,'ok')['tick'],99)
