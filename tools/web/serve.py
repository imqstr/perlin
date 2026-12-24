#!/usr/bin/env python3
"""Serves tools/web as a static site and relays sign-in and NetherNet signaling endpoints that answer without CORS headers.

    serve.py [port]
"""
import argparse
import concurrent.futures
import json
import threading
import http.client
import http.server
import ipaddress
import os
import re
import time
import socket
import socketserver
import sys

ROOT = os.path.dirname(os.path.abspath(__file__))

RELAY_HOSTS = ("login.live.com", "account.xbox.com", ".xboxlive.com", ".minecraft.net", ".minecraft-services.net",
               ".playfabapi.com")
HOP_HEADERS = {"host", "origin", "referer", "cookie", "connection", "keep-alive", "transfer-encoding", "te",
               "upgrade", "proxy-authorization", "accept-encoding", "content-length"}

def relay_allowed(host):
    return any(host == h or (h.startswith(".") and (host.endswith(h) or host == h[1:])) for h in RELAY_HOSTS)

SIGNALING_PREFIX = "/__relay-nethernet/"
SIGNALING_PATH = re.compile(r"(https|http)/([A-Za-z0-9.:-]{1,253})/([0-9]{1,5})(/v1/join(?:/[0-9]{1,20})?)\Z")
PRIVATE_NETWORKS = tuple(ipaddress.ip_network(n) for n in ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16", "fc00::/7"))
SIGNALING_REGISTRATION = re.compile(r"version=[0-9]+(?:\.[0-9]+){1,3}&protocol=[0-9]{1,10}&platform=[0-9]{1,2}&id=[0-9]{1,20}\Z")
MAX_OFFER = 128 * 1024
MAX_ANSWER = 1024 * 1024


def signaling_address_allowed(address, tls):
    ip = ipaddress.ip_address(address)
    if isinstance(ip, ipaddress.IPv6Address) and ip.ipv4_mapped:
        ip = ip.ipv4_mapped
    if ip.is_loopback or any(ip in network for network in PRIVATE_NETWORKS):
        return True
    return tls and ip.is_global and not (ip.is_multicast or ip.is_reserved or ip.is_unspecified)


def signaling_connection(host, port, tls, timeout):
    # Resolve once, validate every selected IP, and connect to those numeric IPs.
    # HTTPSConnection still uses the original hostname for SNI/certificate checks.
    addresses = list(dict.fromkeys(entry[4][0] for entry in
                     socket.getaddrinfo(host, port, type=socket.SOCK_STREAM)
                     if signaling_address_allowed(entry[4][0], tls)))
    if not addresses:
        raise PermissionError("public NetherNet signaling requires HTTPS; unsupported destination")
    conn = (http.client.HTTPSConnection if tls else http.client.HTTPConnection)(host, port, timeout=timeout)

    def connect_checked(_address, timeout, source_address=None):
        deadline = time.monotonic() + timeout
        error = None
        for address in addresses:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                break
            try:
                return socket.create_connection((address, port), timeout=remaining, source_address=source_address)
            except OSError as exc:
                error = exc
        raise error or TimeoutError("NetherNet connection timed out")

    conn._create_connection = connect_checked
    return conn


def lan_hosts(subnets):
    hosts = {"127.0.0.1"}
    for value in subnets:
        network = ipaddress.ip_network(value, strict=False)
        if network.version != 4 or network.prefixlen < 24 or not any(
                network.subnet_of(n) for n in PRIVATE_NETWORKS if n.version == 4):
            raise ValueError("LAN subnet must be private IPv4 /24 or smaller")
        hosts.update(str(ip) for ip in network.hosts())
        if len(hosts) > 512:
            raise ValueError("at most 512 LAN addresses")
    return sorted(hosts)


def probe_lan_host(host, port=19132):
    conn = None
    try:
        conn = signaling_connection(host, port, False, 0.6)
        conn.request("GET", "/v1/join", headers={"Accept": "application/json"})
        reply = conn.getresponse()
        if reply.status != 200:
            return False
        data = reply.read(32769)
        if len(data) > 32768:
            return False
        info = json.loads(data)
        return isinstance(info, dict) and isinstance(info.get("protocol"), int) and info["protocol"] > 0
    except (OSError, ValueError, http.client.HTTPException):
        return False
    finally:
        if conn is not None:
            conn.close()


class LanScan:
    def __init__(self, hosts):
        self.hosts = hosts
        self.lock = threading.Lock()
        self.expires = 0
        self.result = []

    def scan(self):
        with self.lock:
            if time.monotonic() >= self.expires:
                with concurrent.futures.ThreadPoolExecutor(max_workers=32) as pool:
                    self.result = [host for host, ok in zip(self.hosts, pool.map(probe_lan_host, self.hosts)) if ok]
                self.expires = time.monotonic() + 5
            return self.result.copy()


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map, ".wasm": "application/wasm", ".js": "text/javascript"}

    def end_headers(self):
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def _relay(self):
        parts = self.path.split("/", 4)
        if len(parts) < 5 or not parts[3].isdigit():
            self.send_error(400)
            return
        host, port, rest = parts[2], int(parts[3]), "/" + parts[4]
        try:
            ip = ipaddress.ip_address(socket.gethostbyname(host))
            if not (ip.is_loopback or ip.is_private):
                self.send_error(403, "relay only reaches local/private addresses")
                return
            length = int(self.headers.get("Content-Length") or 0)
            body = self.rfile.read(length) if length else None
            headers = {}
            if self.headers.get("Content-Type"):
                headers["Content-Type"] = self.headers["Content-Type"]
            conn = http.client.HTTPConnection(host, port, timeout=30)
            conn.request(self.command, rest, body, headers)
            r = conn.getresponse()
            data = r.read()
            self.send_response(r.status)
            self.send_header("Content-Type", r.getheader("Content-Type", "application/octet-stream"))
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            conn.close()
        except Exception as e:
            self.send_error(502, str(e))

    def _local_origin(self):
        port = self.server.server_address[1]
        hosts = {f"localhost:{port}", f"127.0.0.1:{port}"}
        if port == 80:
            hosts.update(("localhost", "127.0.0.1"))
        host = self.headers.get("Host", "").lower()
        origin = self.headers.get("Origin")
        return (host in hosts and (origin is None or origin == "http://" + host)
                and self.headers.get("Sec-Fetch-Site", "none") in ("same-origin", "none"))

    def _relay_signaling(self):
        # This is a loopback-only development relay, not a public HTTP proxy.
        if not self._local_origin():
            self.send_error(403, "NetherNet relay requires the local Perlin origin")
            return
        rest = self.path[len(SIGNALING_PREFIX):]
        if rest == "ping" and self.command == "GET":
            data = b"perlin-nethernet-relay-v1"
            self.send_response(200)
            self.send_header("Content-Type", "text/plain")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            return
        if rest == "lan" and self.command == "GET":
            scan = getattr(self.server, "lan_scan", None)
            if scan is None:
                self.send_error(503, "Enable local LAN discovery in serve.py")
                return
            data = json.dumps(scan.scan()).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            return
        route, sep, query = rest.partition("?")
        match = SIGNALING_PATH.fullmatch(route)
        if not match:
            self.send_error(400, "invalid NetherNet signaling route")
            return
        scheme, host, port, path = match.groups()
        port = int(port)
        post = self.command == "POST"
        if (not 1 <= port <= 65535 or post != path.startswith("/v1/join/")
                or (sep and (post or len(query) > 100 or len(query.split("&", 1)[0]) > 40 or not SIGNALING_REGISTRATION.fullmatch(query)))):
            self.send_error(400, "invalid NetherNet method or port")
            return
        try:
            length = int(self.headers.get("Content-Length", "0"))
        except ValueError:
            self.send_error(400, "invalid content length")
            return
        if (self.headers.get("Transfer-Encoding") or length < 0 or length > MAX_OFFER
                or (post and (not length or self.headers.get_content_type() != "application/sdp"))
                or (not post and length)):
            self.send_error(400, "invalid NetherNet offer body")
            return
        body = self.rfile.read(length) if post else None
        if post and len(body) != length:
            self.send_error(400, "incomplete NetherNet offer")
            return
        conn = None
        try:
            conn = signaling_connection(host, port, scheme == "https", 15 if post else 3)
            headers = {"Accept": "application/sdp, application/json, text/plain", "Accept-Encoding": "identity"}
            if post:
                headers["Content-Type"] = "application/sdp"
            conn.request(self.command, path + ("?" + query if sep else ""), body, headers)
            response = conn.getresponse()
            if 300 <= response.status < 400:
                self.send_error(502, "NetherNet signaling redirects are not supported")
                return
            data = response.read(MAX_ANSWER + 1)
            if len(data) > MAX_ANSWER:
                self.send_error(502, "NetherNet signaling response too large")
                return
            self.send_response(response.status)
            self.send_header("Content-Type", "application/sdp" if post else "application/json")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
        except PermissionError as exc:
            self.send_error(403, str(exc))
        except (OSError, http.client.HTTPException, ValueError) as exc:
            self.send_error(502, str(exc))
        finally:
            if conn is not None:
                conn.close()

    def _relay_https(self):
        rest = self.path[len("/__relay-https/"):]
        if rest == "ping":
            data = b"perlin-relay"
            self.send_response(200)
            self.send_header("Content-Type", "text/plain")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            return
        host, _, path = rest.partition("/")
        if not relay_allowed(host):
            self.send_error(403, "not a sign-in host")
            return
        try:
            length = int(self.headers.get("Content-Length") or 0)
            body = self.rfile.read(length) if length else None
            headers = {k: v for k, v in self.headers.items() if k.lower() not in HOP_HEADERS}
            headers["Accept-Encoding"] = "identity"
            conn = http.client.HTTPSConnection(host, 443, timeout=30)
            conn.request(self.command, "/" + path, body, headers)
            r = conn.getresponse()
            data = r.read()
            self.send_response(r.status)
            for k, v in r.getheaders():
                if k.lower() not in HOP_HEADERS and k.lower() not in ("content-encoding", "set-cookie"):
                    self.send_header(k, v)
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            conn.close()
        except Exception as e:
            self.send_error(502, str(e))

    def do_POST(self):
        if self.path.startswith(SIGNALING_PREFIX):
            self._relay_signaling()
        elif self.path.startswith("/__relay/"):
            self._relay()
        elif self.path.startswith("/__relay-https/"):
            self._relay_https()
        else:
            self.send_error(501)

    def do_GET(self):
        if self.path.startswith(SIGNALING_PREFIX):
            self._relay_signaling()
        elif self.path.startswith("/__relay/"):
            self._relay()
        elif self.path.startswith("/__relay-https/"):
            self._relay_https()
        else:
            super().do_GET()

    def do_PUT(self):
        if self.path.startswith("/__relay-https/"):
            self._relay_https()
        else:
            self.send_error(501)

    def do_DELETE(self):
        if self.path.startswith("/__relay-https/"):
            self._relay_https()
        else:
            self.send_error(501)

    def log(self, *args):
        pass

def main():
    parser = argparse.ArgumentParser(description="Local Perlin web server")
    parser.add_argument("port", nargs="?", type=int, default=8080)
    parser.add_argument("--lan-subnet", action="append", default=[], help="Private IPv4 /24 or smaller to discover NetherNet servers (repeatable)")
    args = parser.parse_args()
    port = args.port
    try:
        hosts = lan_hosts(args.lan_subnet)
    except ValueError as exc:
        parser.error(str(exc))
    os.chdir(ROOT)
    socketserver.ThreadingTCPServer.allow_reuse_address = True
    with socketserver.ThreadingTCPServer(("127.0.0.1", port), Handler) as server:
        server.lan_scan = LanScan(hosts)
        print(f"Perlin web: http://localhost:{port}/")
        print(f"LAN discovery: {len(hosts)} addresses (local NetherNet HTTP servers)")
        server.serve_forever()

if __name__ == "__main__":
    main()
