import unittest
from unittest.mock import patch
import teleport


class Teleport(unittest.TestCase):
    @patch.object(teleport, '_rpc', return_value={'result': {}})
    def test_invalid_never_sent(self, rpc):
        for v in (float('nan'), float('inf'), -float('inf'), 50000.01, -50001, 10**400, True, '1'):
            for axis in range(3):
                xyz = [1, 2, 3]
                xyz[axis] = v
                with self.assertRaisesRegex(ValueError, 'x,y,z'):
                    teleport.teleport(*xyz)
        with self.assertRaisesRegex(ValueError, 'x,y,z'):
            teleport.teleport(1, 2, 49999.01)
        rpc.assert_not_called()

    @patch.object(teleport, '_rpc', return_value={'result': {}})
    def test_limits(self, rpc):
        self.assertTrue(teleport.teleport(-50000, 50000, 49999)['queued'])
        rpc.assert_called_once_with('tools/call', {'name': 'teleport', 'arguments':
                                    {'x': -50000.0, 'y': 50000.0, 'z': 49999.0}})


if __name__ == '__main__':
    unittest.main()
