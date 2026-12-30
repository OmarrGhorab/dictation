# For one run only: stands in for "codex app-server", and is as fast as published for OpenAI's Terra: about 1.35 s to the first
# word without thinking and 1.85 s with a little, 77 words' parts a second, and a quarter of a second for a new connection.
import sys, json, time, re, threading, os, tempfile
log = open(os.path.join(tempfile.gettempdir(), 'standin.log'), 'a', encoding='utf-8')
lock = threading.Lock()
def out(d):
    with lock: sys.stdout.write(json.dumps(d) + '\n'); sys.stdout.flush()
made, asked, n = {}, set(), [0]
def number(text, name):
    m = re.search(r'^(\d+) [a-z ]+? ' + name, text, re.M); return m.group(1) if m else '1'
def answer(x, new):
    front = re.search(r'^In front: (.*)$', x, re.M).group(1)
    if 'subscribe' in x.split('The person said:')[1]: return 'goal "Subscribe"\nclick %s "Subscribe"\ndone' % number(x, 'Subscribe')
    if front.startswith('Stories'): return 'goal "Play the northern whales story"\nfill %s "whales"\nkey enter\nlook' % number(x, 'Search stories')
    if front.startswith('Results'): return 'goal "Play the northern whales story"\nclick %s "Whales of the north"\n%s' % (number(x, 'Whales of the north'), 'then click "Play"\ndone' if new else 'look')
    return 'goal "Play the northern whales story"\nclick %s "Play"\ndone' % number(x, 'Play')
def turn(p, u):
    t, x, e = p['threadId'], p['input'][-1]['text'], p.get('effort') or 'low'
    wait = 1.35 if e == 'none' else 1.85
    if t not in asked: wait += max(0, .25 - (time.time() - made.get(t, 0)))
    asked.add(t)
    a = 'computer' if x.startswith('Sentence:') else answer(x, e == 'none')
    time.sleep(wait + len(a) / 4 / 77)
    log.write('     | stand-in: effort %s, %d ms, %r\n' % (e, wait * 1000, a)); log.flush()
    out({'method': 'item/completed', 'params': {'threadId': t, 'turnId': u, 'item': {'type': 'agentMessage', 'id': 'm', 'text': a, 'phase': None}}})
    out({'method': 'turn/completed', 'params': {'threadId': t, 'turn': {'id': u, 'status': 'completed', 'error': None}}})
sys.stdin.reconfigure(encoding='utf-8')
for l in sys.stdin:
    d = json.loads(l); m, i, p, r = d.get('method'), d.get('id'), d.get('params') or {}, {}
    if m == 'account/read': r = {'account': {'type': 'chatgpt', 'email': 'x@example.com', 'planType': 'plus'}, 'requiresOpenaiAuth': True}
    if m == 'model/list': r = {'data': [{'id': 'gpt-6.1-terra', 'displayName': 'GPT-6.1 Terra', 'supportedReasoningEfforts': [{'reasoningEffort': 'low'}], 'defaultReasoningEffort': 'low', 'isDefault': True, 'inputModalities': ['text', 'image']}]}
    if m == 'thread/start': n[0] += 1; r = {'thread': {'id': 'T%d' % n[0]}}; made['T%d' % n[0]] = time.time()
    if m == 'turn/start': n[0] += 1; r = {'turn': {'id': 'U%d' % n[0], 'status': 'inProgress'}}
    if i is not None: out({'id': i, 'result': r})
    if m == 'turn/start': threading.Thread(target=turn, args=(p, 'U%d' % n[0]), daemon=True).start()
