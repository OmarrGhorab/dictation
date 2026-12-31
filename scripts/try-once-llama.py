# For one run only: stands in for llama-server. Reads 900 tokens a second and writes 45, which is a guess for a graphics card and
# not a measurement. It remembers where the texts it was given ended, as the real one does.
import sys, json, time, os, tempfile, threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
T0 = float(os.environ.get('TRY_T0', '0'))
log = open(os.path.join(tempfile.gettempdir(), 'standin.log'), 'a', encoding='utf-8')
QUICK = [('seven', ['open "Calculator"']), ('shopping', ['open "Notepad"']), ('panda', ['search "wikipedia" "red panda"', 'click "View history" 1', 'click "Talk" 1'])]
FULL = [
    ('seven', 'goal "Seven times eight"\nnote "The calculator can do it"\nopen "Calculator"\nthen click "7"\nthen click "Multiply"\nthen click "8"\nthen click "Equals"\ndone'),
    ('shopping', 'goal "Write a shopping list"\nnote "Notepad is for that"\nopen "Notepad"\nthen fill "Text Editor" "Shopping:\\nmilk\\neggs"\ndone'),
    ('panda', 'goal "Red panda, its history"\nnote "Wikipedia has it"\nsearch "wikipedia" "red panda"\nthen click "View history"\ndone'),
]
marks = {0: [], 1: [], 2: []}
class H(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(self, *a): pass
    def do_GET(self):
        b = b'{"status":"ok"}'
        self.send_response(200); self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_POST(self):
        q = json.loads(self.rfile.read(int(self.headers['Content-Length'])))
        p = q['prompt'] if isinstance(q['prompt'], str) else q['prompt']['prompt_string']
        kept = [m for m in marks[q['id_slot']] if p.startswith(m)]
        new = (len(p) - max(map(len, kept), default=0)) // 4
        said = p.split('The person said: ')[-1].split('\n')[0].split('<|')[0] if 'The person said: ' in p else ''
        kind = 'reads' if not q['n_predict'] else 'first' if q.get('n_probs') else 'whom' if q['id_slot'] == 1 else 'all'
        log.write('%7.2f ' % (time.time() - T0) + 'local: %s, %d new tokens, %r\n' % (kind, new, said)); log.flush()
        time.sleep(new / 900)
        marks[q['id_slot']] = kept[-3:] + [p]
        a = ''
        if kind == 'first':
            did = len(p.split('Done so far for this:\n')[-1].split('\nThe person said: ')[0].split('\n')) if 'Done so far for this:' in p else 0
            a = next((a[did] for w, a in QUICK if w in said and did < len(a)), 'done' if did else 'think')
        if kind == 'whom': a = 'computer'; log.write('          whom: %r\n' % p.split('Sentence: ')[-1].split('\n')[0]); log.flush()
        if kind == 'all': a = 'goal "Nothing"\nnote "x"\ndone' if 'Done so far' in p else next((a for w, a in FULL if w in said), 'goal "Nothing"\nnote "x"\ndone')
        try:
            if q.get('stream'):
                self.send_response(200); self.send_header('Content-Type', 'text/event-stream'); self.send_header('Transfer-Encoding', 'chunked'); self.end_headers()
                def chunk(d):
                    b = ('data: ' + json.dumps(d, separators=(',', ':')) + '\n\n').encode()
                    self.wfile.write(b'%x\r\n' % len(b) + b + b'\r\n'); self.wfile.flush()
                for i in range(0, len(a), 4): time.sleep(1 / 45); chunk({'index': 0, 'content': a[i:i + 4], 'tokens': [1], 'stop': False, **({'completion_probabilities': [{'id': 1, 'token': a[i:i + 4], 'bytes': [1], 'logprob': -0.02, 'top_logprobs': []}]} if q.get('n_probs') else {})})
                chunk({'index': 0, 'content': '', 'tokens': [], 'stop': True}); self.wfile.write(b'0\r\n\r\n')
            else:
                time.sleep(len(a) / 4 / 45)
                d = {'content': a, 'stop': True}
                if q.get('n_probs'): d['completion_probabilities'] = [{'id': 1, 'token': a[i:i + 4], 'bytes': [1], 'logprob': -0.02, 'top_logprobs': []} for i in range(0, len(a), 4)]
                b = json.dumps(d).encode()
                self.send_response(200); self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b)
        except OSError: log.write('%7.2f ' % (time.time() - T0) + 'local: called off\n'); log.flush()
ThreadingHTTPServer(('127.0.0.1', int(sys.argv[1])), H).serve_forever()
