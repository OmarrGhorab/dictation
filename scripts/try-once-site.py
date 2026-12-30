# For one run only: a small site whose pages take 300 ms to come, with a clock that never stands still.
import http.server, time, urllib.parse
CLOCK = "<p id=t></p><script>let k=0;setInterval(()=>{k++;t.textContent='0:'+k},250)</script>"
def page(title, body): return ('<!doctype html><meta charset=utf-8><title>%s</title><body style="font:20px sans-serif">%s%s' % (title, body, CLOCK)).encode()
class Site(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        path = self.path.split('?')[0]
        links = ''.join('<p><a href="/story">%s</a></p>' % n for n in ['Red pandas at home', 'A day with otters', 'Green turtles', 'How bees talk', 'The last wolf', 'Owls at night', 'Deep sea fish', 'City foxes'])
        if path == '/': b = page('Stories', '<form action=/find><input name=q aria-label="Search stories"></form><button onclick="document.title=\'Stories subscribed\'">Subscribe</button>' + links)
        elif path == '/find': b = page('Results for whales', '<p><a href="/story">Whales of the south</a></p><p><a href="/story">Whales of the north</a></p>' + links)
        else: b = page('Whales of the north', '<button onclick="document.title=\'Playing\'">Play</button><button>Like</button>' + links)
        time.sleep(.3)
        self.send_response(200); self.send_header('Content-Type', 'text/html; charset=utf-8'); self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b)
http.server.ThreadingHTTPServer(('127.0.0.1', 8123), Site).serve_forever()
