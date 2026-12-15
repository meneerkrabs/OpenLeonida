import json,unittest,menu_status as m
def reply(rid,text):return json.dumps({'jsonrpc':'2.0','id':rid,'result':{'content':[{'type':'text','text':text}]}})
class Parse(unittest.TestCase):
    def test_only_own_fresh_answer(self):
        a,b='a'*32,'b'*32
        self.assertEqual(m.parse(reply(7,f'menu_ready=true nonce={a} session={b} tick=12'),a,7),{'component':'openleonida-menu','menu_ready':True,'nonce':a,'session':b,'tick':12,'request_id':7})
        self.assertIsNone(m.parse(reply(7,f'menu_ready=true nonce={b} session={b} tick=12'),a,7))
        self.assertIsNone(m.parse(reply(8,f'menu_ready=true nonce={a} session={b} tick=12'),a,7))
        self.assertIsNone(m.parse(reply(7,f'menu_ready=true nonce={a} tick=12'),a,7))
        self.assertIsNone(m.parse('{"protocol":1,"component":"openleonida-status-only"}',a,7))
        self.assertIsNone(m.parse('garbage',a,7))

    def test_relay_error_for_own_id_is_a_named_failure(self):
        a='a'*32
        err=json.dumps({'jsonrpc':'2.0','id':7,'error':{'code':-32001,'message':'menu did not answer within 5 s (mailbox PENDING: the menu tick is not taking requests)'}})
        with self.assertRaises(ValueError) as c:m.parse(err,a,7)
        self.assertIn('menu did not answer',str(c.exception))
        self.assertIsNone(m.parse(err,a,8))   # an error answer for another request is somebody else's, never ours
