# For one run only: stands in for "codex app-server", 1.35 s to the first word without thinking and 1.85 s with a little, and
# then 91 tokens a second, as published for OpenAI's Terra. What it writes comes in bits, as from Codex.
import sys, json, time, threading, os, tempfile
T0 = float(os.environ.get('TRY_T0', '0'))
log = open(os.path.join(tempfile.gettempdir(), 'standin.log'), 'a', encoding='utf-8')
lock = threading.Lock()
def out(d):
    with lock: sys.stdout.write(json.dumps(d) + '\n'); sys.stdout.flush()
n = [0]
import re
def number(x, name):
    m = re.search(r'^(\d+) \S+ ' + re.escape(name), x, re.M); return m.group(1) if m else '1'
def answer(x):
    if x.startswith('Sentence:'): return 'computer'
    said = x.split('The person said:')[-1].split('Work toward')[0].lower()
    done = x.split('Done so far')[-1].split('The person said:')[0] if 'Done so far' in x else ''
    if 'list' in said and 'old' in said: return 'goal "Delete the old list"\nclick "Delete old list" %s\ndone' % number(x, 'Delete old list') if 'Delete old list' in x.split('Done so far')[0] else 'goal "Delete the old list"\ndone'
    if 'result' in said or 'play' in said: return 'goal "Play it"\ndone'
    if 'bought' in said or 'newest' in said:
        if 'Office chair' in done: return 'goal "Open the newest order"\ndone'
        if 'In front: My orders' in x: return 'goal "Open the newest order"\nclick "Office chair" %s\ndone' % number(x, 'Office chair') if 'newest' in said else 'goal "Open the orders"\ndone'
        if 'newest' in said: return 'goal "Open the newest order"\nclick "My orders" %s\nthen click "Office chair"\ndone' % number(x, 'My orders')
        return 'goal "Open the orders"\nclick "My orders" %s\ndone' % number(x, 'My orders')
    if 'answered' in done or 'type “Dear' in done or 'write “Dear' in done or 'insert' in done: return 'goal "Finished"\ndone'
    if 'cake' in said or 'thank' in said: return 'goal "Write a thank-you note"\ninsert\nDear Sara,\n\nThank you so much for the birthday cake. It was delicious, and it made my day!'
    if 'arrive' in said or 'chair' in said: return 'goal "Say when it arrives"\nanswer\nMonday, 4 January.' if 'Arrives Monday' in x else 'goal "Say when it arrives"\nanswer\nThe date is not on the screen.'
    return 'goal "Finished"\ndone'
def turn(p, u):
    t, x, e = p['threadId'], p['input'][-1]['text'], p.get('effort') or 'low'
    a = answer(x); began = time.time()
    log.write('%.3f asked (%s, %d inputs): %r -> %r\n' % (began, e, len(p['input']), x.split('The person said:')[-1][:160], a[:120])); log.write('    screen %r\n' % x[:500]); log.flush()
    time.sleep(1.35 if e == 'none' else 1.85)
    log.write('%.3f begins to answer the one from %.3f\n' % (time.time(), began)); log.flush()
    for i in range(0, len(a), 4):
        out({'method': 'item/agentMessage/delta', 'params': {'threadId': t, 'turnId': u, 'itemId': 'm' + u, 'delta': a[i:i + 4]}})
        time.sleep(1 / 91)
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
