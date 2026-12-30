# For one run only: stands in for "codex app-server".
import sys, json, time, re, threading, os
SEEN = os.environ['TRY_DIR']
log = open(os.path.join(SEEN, 'codex.txt'), 'a', encoding='utf-8')
lock = threading.Lock()
def out(d):
    with lock: sys.stdout.write(json.dumps(d) + '\n'); sys.stdout.flush()
n = [0]
NOTE = 'Hi Mia,\n\nthank you so much for your help this week. It made everything easier.\n\nSee you soon'
def answer(x):
    said = x.split('The person said:')[-1]
    if 'thank you' in said: return 'goal "Write a thank you note"\nnote "The cursor is in the text"\ninsert\n' + NOTE
    if 'print' in said:
        m = re.search(r'^(\d+) (menu item|button) (File)$', x, re.M)
        return 'goal "Show how to print"\nnote "It is in the File menu"\nshow "File" %s "Open this first"\nanswer\nOpen File, then choose Print.' % (m.group(1) if m else 0)
    if 'polite' in said: return 'goal "Make it more polite"\nnote "x"\ninsert\nCould you please send the report today?'
    if 'tall' in said: return 'goal "Say how tall it is"\nnote "x"\nanswer\nThe Eiffel Tower is about 330 metres tall, with its antennas.'
    return 'goal "x"\nnote "x"\nsay "what?"'
def turn(p, u):
    t, x = p['threadId'], p['input'][-1]['text']
    a = 'computer' if x.startswith('Sentence:') else answer(x)
    log.write('asked %r\nanswered %r\n' % (x[-900:], a)); log.flush()
    time.sleep(1)
    for i in range(0, len(a), 4):
        out({'method': 'item/agentMessage/delta', 'params': {'threadId': t, 'turnId': u, 'itemId': 'm' + u, 'delta': a[i:i + 4]}}); time.sleep(.06)
    out({'method': 'item/completed', 'params': {'threadId': t, 'turnId': u, 'item': {'type': 'agentMessage', 'id': 'm' + u, 'text': a, 'phase': None}}})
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
