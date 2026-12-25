import http.client
import json
import threading
import unittest
from contextlib import closing

from server import BackendServer


class ContractTest(unittest.TestCase):
    def setUp(self):
        self.server = BackendServer(("127.0.0.1", 0))
        self.worker = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.worker.start()

    def tearDown(self):
        self.server.shutdown()
        self.server.server_close()
        self.worker.join()

    def request(self, method="GET", body=None, path="/api/state"):
        with closing(http.client.HTTPConnection(*self.server.server_address, timeout=2)) as conn:
            conn.request(method, path, body)
            response = conn.getresponse()
            return response.status, response.read()

    def test_round_trip_and_idempotence(self):
        status, data = self.request()
        self.assertEqual(status, 200)
        self.assertEqual(json.loads(data), {"value": 23.4, "enabled": False, "revision": 1})
        for _ in range(2):
            status, data = self.request("PUT", '{"enabled":true}')
            self.assertEqual(status, 200)
            self.assertEqual(json.loads(data)["revision"], 2)
        self.assertIs(json.loads(self.request()[1])["enabled"], True)

    def test_reject_bad_commands_without_changing_state(self):
        for body in ("{}", "null", '{"enabled":1}', '{"enabled":true,"extra":0}', "{invalid", " " * 129):
            self.assertEqual(self.request("PUT", body)[0], 400)
        self.assertEqual(json.loads(self.request()[1])["revision"], 1)
        self.assertEqual(self.request(path="/missing")[0], 404)

    def test_fault_modes(self):
        self.server.mode = "invalid-json"
        status, data = self.request()
        self.assertEqual(status, 200)
        with self.assertRaises(ValueError):
            json.loads(data)
        self.server.mode = "oversized"
        self.assertGreater(len(self.request()[1]), 512)
        self.server.mode = "http-error"
        self.assertEqual(self.request()[0], 503)
        self.assertEqual(self.request("PUT", '{"enabled":true}')[0], 503)
        self.assertFalse(self.server.state["enabled"])


if __name__ == "__main__":
    unittest.main()
