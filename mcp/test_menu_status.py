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
