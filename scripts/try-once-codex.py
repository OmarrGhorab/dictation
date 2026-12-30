# For one run only: stands in for "codex app-server". It keeps the pictures it gets, and answers what the check needs.
import sys, json, time, re, threading, os, base64
SEEN = os.environ['SEEN']
log = open(os.path.join(SEEN, 'log.txt'), 'a', encoding='utf-8')
lock = threading.Lock()
def out(d):
    with lock: sys.stdout.write(json.dumps(d) + '\n'); sys.stdout.flush()
n = [0]
def answer(x, picture):
    said = x.split('The person said:')[1]
    if 'hidden' in said: return 'goal "Find it"\nsay "Now I see it"' if picture else 'goal "Find it"\nsay "I can\'t find that"'
    if 'leftmost' in said:
        m = re.search(r'(\d+) by (\d+) pixels', x); px, py, w, h = map(int, open(os.path.join(SEEN, 'spot.txt')).read().split())
        return 'goal "Open Start"\npoint "the Start button" %d %d\ndone' % (px * int(m.group(1)) // w, py * int(m.group(2)) // h) if m else 'goal "Open Start"\nsee'
    m = re.search(r'^(\d+) taskbar (.*Notepad.*)$', x, re.M)
    return 'goal "Switch to Notepad"\nclick "%s" %s\ndone' % (m.group(2), m.group(1)) if m else 'goal "x"\nsay "no Notepad there"'
def turn(p, u):
    t, x = p['threadId'], p['input'][-1]['text']
    pictures = [i for i in p['input'] if i['type'] == 'image']
    for one in pictures:
        b = base64.b64decode(one['url'].split(',')[1]); open(os.path.join(SEEN, u + '.jpg'), 'wb').write(b)
        log.write('got a picture of %d KB as %s.jpg: %s\n' % (len(b) // 1024, u, x.split('\n')[0]))
    a = 'computer' if x.startswith('Sentence:') else answer(x, pictures)
    if 'On the taskbar' in x: log.write('taskbar: ' + ' / '.join(x.split('On the taskbar, below every window:\n')[1].split('\n\n')[0].split('\n')) + '\n')
    if 'Just before' in x: log.write('before: ' + x.split('Just before this:\n')[1].split('\n\n')[0].replace('\n', ' / ') + '\n')
    log.write('answered %r\n' % a); log.flush()
    time.sleep(.5)
    out({'method': 'item/completed', 'params': {'threadId': t, 'turnId': u, 'item': {'type': 'agentMessage', 'id': 'm', 'text': a, 'phase': None}}})
    out({'method': 'turn/completed', 'params': {'threadId': t, 'turn': {'id': u, 'status': 'completed', 'error': None}}})
sys.stdin.reconfigure(encoding='utf-8')
for l in sys.stdin:
    d = json.loads(l); m, i, p, r = d.get('method'), d.get('id'), d.get('params') or {}, {}
    if m == 'account/read': r = {'account': {'type': 'chatgpt', 'email': 'x@example.com', 'planType': 'plus'}, 'requiresOpenaiAuth': True}
    if m == 'model/list': r = {'data': [{'id': 'gpt-6.1-terra', 'displayName': 'GPT-6.1 Terra', 'supportedReasoningEfforts': [{'reasoningEffort': 'low'}], 'defaultReasoningEffort': 'low', 'isDefault': True, 'inputModalities': ['text', 'image']}]}
    if m == 'thread/start': n[0] += 1; r = {'thread': {'id': 'T%d' % n[0]}}
    if m == 'turn/start': n[0] += 1; r = {'turn': {'id': 'U%d' % n[0], 'status': 'inProgress'}}
    if i is not None: out({'id': i, 'result': r})
    if m == 'turn/start': threading.Thread(target=turn, args=(p, 'U%d' % n[0]), daemon=True).start()
