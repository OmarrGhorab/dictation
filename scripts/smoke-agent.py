#!/usr/bin/env python3
"""Usage: scripts/smoke-agent.py HARNESS. Passes if the agent's program works a page the way the app starts it, and ends with it."""
import http.server, json, queue, subprocess, sys, tempfile, threading

PAGE = b"<!doctype html><title>Smoke</title><h1>Bread</h1><button onclick=\"this.textContent='It is in the oven'\">Bake it</button>"


class Page(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.end_headers()
        self.wfile.write(PAGE)

    def log_message(self, *args):
        pass


def main():
    site = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Page)
    threading.Thread(target=site.serve_forever, daemon=True).start()
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as folder:
        args = [sys.argv[1], "--folder", folder, "--site", "*", "--limit", "60", "--stop", folder + "/agent-stop", "--no-bar"]
        agent = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        lines = queue.Queue()
        threading.Thread(target=lambda: [lines.put(line) for line in agent.stdout] and lines.put(b""), daemon=True).start()

        def call(n, method, params):
            agent.stdin.write(json.dumps({"jsonrpc": "2.0", "id": n, "method": method, "params": params}).encode() + b"\n")
            agent.stdin.flush()
            return json.loads(lines.get(timeout=90))["result"]

        call(0, "initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "smoke", "version": "1"}})
        script = f"await open('http://127.0.0.1:{site.server_port}/'); await press('Bake it'); return await text()"
        said = call(1, "tools/call", {"name": "run", "arguments": {"script": script}})
        print(said["content"][0]["text"])
        if said.get("isError") or "It is in the oven" not in said["content"][0]["text"]:
            sys.exit("The agent's program didn't do its steps")
        agent.stdin.close()
        agent.wait(20)
    print("The agent's program did its steps and ended")


main()
