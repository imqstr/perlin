#!/usr/bin/env python3
"""Exercise the local signaling relay against a real HTTP listener, without internet access."""
import contextlib
import http.client
import http.server
import importlib.util
import pathlib
import socket
import ssl
import threading
import unittest
from unittest import mock

spec = importlib.util.spec_from_file_location("perlin_serve", pathlib.Path(__file__).resolve().parents[2] / "tools/web/serve.py")
serve = importlib.util.module_from_spec(spec)
spec.loader.exec_module(serve)


class Upstream(http.server.BaseHTTPRequestHandler):
    requests = []
    status = 200
    payload = b'{"name":"test server"}'

    def log_message(self, *args):
        pass

    def do_GET(self):
        self.handle_request()

    def do_POST(self):
        self.handle_request()

    def handle_request(self):
        body = self.rfile.read(int(self.headers.get("Content-Length", "0")))
        self.requests.append((self.command, self.path, body, dict(self.headers)))
        self.send_response(self.status)
        self.send_header("Content-Length", str(len(self.payload)))
        if self.status == 302:
            self.send_header("Location", "https://example.com/")
        self.end_headers()
        self.wfile.write(self.payload)


@contextlib.contextmanager
def running(handler):
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler) as server:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            yield server.server_port
        finally:
            server.shutdown()
            thread.join()


class QuietHandler(serve.Handler):
    def log_message(self, *args):
        pass


class RelayTests(unittest.TestCase):
    def test_relay(self):
        Upstream.requests.clear()
        Upstream.status = 200
        Upstream.payload = b'{"name":"test server"}'
        with running(Upstream) as upstream, running(QuietHandler) as relay:
            base = f"/__relay-nethernet/http/127.0.0.1/{upstream}"
            origin = f"http://127.0.0.1:{relay}"

            def request(path, method="GET", body=None, headers=None):
                conn = http.client.HTTPConnection("127.0.0.1", relay, timeout=5)
                try:
                    conn.request(method, path, body, headers or {})
                    r = conn.getresponse()
                    return r.status, r.read(), dict(r.getheaders())
                finally:
                    conn.close()

            self.assertEqual(request("/__relay-nethernet/ping")[:2], (200, b"perlin-nethernet-relay-v1"))
            self.assertEqual(request(base + "/v1/join")[:2], (200, Upstream.payload))
            self.assertEqual(Upstream.requests[-1][:3], ("GET", "/v1/join", b""))
            registration = "/v1/join?version=1.26.60&protocol=2225&platform=1&id=123"
            self.assertEqual(request(base + registration)[:2], (200, Upstream.payload))
            self.assertEqual(Upstream.requests[-1][:3], ("GET", registration, b""))
            Upstream.payload = b"v=0\r\ns=-\r\n"
            offer = b"v=0\r\ns=offer\r\n"
            result = request(base + "/v1/join/123", "POST", offer,
                             {"Content-Type": "application/sdp", "Origin": origin, "Sec-Fetch-Site": "same-origin",
                              "Authorization": "must-not-forward", "Cookie": "must-not-forward"})
            self.assertEqual(result[:2], (200, Upstream.payload))
            self.assertEqual(Upstream.requests[-1][:3], ("POST", "/v1/join/123", offer))
            self.assertEqual(Upstream.requests[-1][3]["Content-Type"], "application/sdp")
            self.assertNotIn("Authorization", Upstream.requests[-1][3])
            self.assertNotIn("Cookie", Upstream.requests[-1][3])
            self.assertEqual(result[2]["Cross-Origin-Embedder-Policy"], "require-corp")
            count = len(Upstream.requests)
            self.assertEqual(request(base + "/v1/join", headers={"Origin": "https://evil.example"})[0], 403)
            self.assertEqual(request(base + "/v1/join", headers={"Host": "evil.example"})[0], 403)
            self.assertEqual(request(base + "/v1/join", headers={"Sec-Fetch-Site": "cross-site"})[0], 403)
            self.assertEqual(request(base + "/v1/join?x=1")[0], 400)
            self.assertEqual(request(base + registration + "&extra=1")[0], 400)
            self.assertEqual(request(base + registration.replace("platform=1", "platform=x"))[0], 400)
            self.assertEqual(request(base + registration, "POST", offer, {"Content-Type": "application/sdp"})[0], 400)
            self.assertEqual(request(base + "/unrelated")[0], 400)
            self.assertEqual(request(base + "/v1/join/123")[0], 400)
            self.assertEqual(request(base + "/v1/join/123", "POST", offer, {"Content-Type": "text/plain"})[0], 400)
            self.assertEqual(request(base + "/v1/join/123", "POST", b"x" * (serve.MAX_OFFER + 1), {"Content-Type": "application/sdp"})[0], 400)
            self.assertEqual(len(Upstream.requests), count)
            Upstream.status = 302
            self.assertEqual(request(base + "/v1/join")[0], 502)
            Upstream.status = 400
            Upstream.payload = b"Bad request"
            self.assertEqual(request(base + "/v1/join")[:2], (400, b"Bad request"))
            self.assertEqual(request("/__relay-nethernet/http/8.8.8.8/80/v1/join")[0], 403)

    def test_lan_discovery(self):
        self.assertEqual(serve.lan_hosts([]), ["127.0.0.1"])
        self.assertEqual(set(serve.lan_hosts(["192.168.10.0/30"])), {"127.0.0.1", "192.168.10.1", "192.168.10.2"})
        for invalid in ("8.8.8.0/24", "192.168.0.0/16", "169.254.0.0/24"):
            with self.assertRaises(ValueError):
                serve.lan_hosts([invalid])
        Upstream.status = 200
        Upstream.payload = b'{"name":"test","protocol":2225}'
        with running(Upstream) as port:
            self.assertTrue(serve.probe_lan_host("127.0.0.1", port))
            Upstream.payload = b'{"name":"unrelated HTTP server"}'
            self.assertFalse(serve.probe_lan_host("127.0.0.1", port))
        scan = serve.LanScan(["127.0.0.1", "192.168.10.1"])
        with mock.patch.object(serve, "probe_lan_host", side_effect=[True, False]) as probe:
            self.assertEqual(scan.scan(), ["127.0.0.1"])
            self.assertEqual(scan.scan(), ["127.0.0.1"])
            self.assertEqual(probe.call_count, 2)
        class LanHandler(QuietHandler):
            def do_GET(self):
                self.server.lan_scan = scan
                super().do_GET()
        with running(LanHandler) as port:
            conn = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
            conn.request("GET", "/__relay-nethernet/lan")
            response=conn.getresponse()
            self.assertEqual((response.status, response.read()), (200, b'["127.0.0.1"]'))
            conn.close()
            conn = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
            conn.request("GET", "/__relay-nethernet/lan", headers={"Origin":"https://evil.example"})
            self.assertEqual(conn.getresponse().status, 403)
            conn.close()

    def test_tls_validation_and_pinned_resolution(self):
        addr = (socket.AF_INET, socket.SOCK_STREAM, 6, "", ("8.8.8.8", 19132))
        with mock.patch.object(socket, "getaddrinfo", return_value=[addr]) as resolve:
            conn = serve.signaling_connection("example.com", 19132, True, 3)
            self.assertEqual(conn.host, "example.com")
            self.assertEqual(conn.port, 19132)
            self.assertEqual(conn._context.verify_mode, ssl.CERT_REQUIRED)
            self.assertTrue(conn._context.check_hostname)
            with mock.patch.object(socket, "create_connection", return_value=mock.sentinel.sock) as dial:
                self.assertIs(conn._create_connection(("example.com", 19132), 3), mock.sentinel.sock)
                self.assertEqual(dial.call_args.args[0], ("8.8.8.8", 19132))
            resolve.assert_called_once()
            conn.close()
        for address in ("169.254.169.254", "224.0.0.1", "0.0.0.0", "192.0.2.1"):
            self.assertFalse(serve.signaling_address_allowed(address, True))
        self.assertTrue(serve.signaling_address_allowed("192.168.1.5", False))
        self.assertTrue(serve.signaling_address_allowed("::1", False))
        self.assertFalse(serve.signaling_address_allowed("8.8.8.8", False))
        self.assertTrue(serve.signaling_address_allowed("8.8.8.8", True))


if __name__ == "__main__":
    unittest.main()
