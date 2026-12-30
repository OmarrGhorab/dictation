# For one run only: stands in for "codex app-server", 1.35 s to the first word without thinking and 1.85 s with a little, and
# then 91 tokens a second, as published for OpenAI's Terra. What it writes comes in bits, as from Codex.
import sys, json, time, threading, os, tempfile
log = open(os.path.join(tempfile.gettempdir(), 'standin.log'), 'a', encoding='utf-8')
lock = threading.Lock()
def out(d):
    with lock: sys.stdout.write(json.dumps(d) + '\n'); sys.stdout.flush()
n = [0]
ANSWERS = [
    ('seven', 'goal "Seven times eight"\nopen "Calculator"\nthen click "7"\nthen click "Multiply"\nthen click "8"\nthen click "Equals"\ndone'),
    ('shopping', 'goal "Write a shopping list"\nopen "Notepad"\nthen fill "Text Editor" "Shopping:\\nmilk\\neggs"\ndone'),
    ('panda', 'goal "Red panda, its history and talk"\nsearch "wikipedia" "red panda"\nthen click "View history"\nthen click "Talk"\ndone'),
    ('long', 'goal "Press many"\n' + ''.join('then click "%s"\n' % d for d in ['1','2','Plus','3','4','Plus','5','6','Plus','7','8','Plus','9','1','Plus','2','3','Plus','4','5','Equals']) + 'done'),
]
def turn(p, u):
    t, x, e = p['threadId'], p['input'][-1]['text'], p.get('effort') or 'low'
    said = x.split('The person said:')[-1]
    a = 'computer' if x.startswith('Sentence:') else next((a for w, a in ANSWERS if w in said), 'goal "Nothing"\ndone')
    if 'Done so far' in x: a = 'goal "Nothing"\ndone'
    log.write('asked: effort %s, picture %s, %r, screen %r, so far %r\n' % (e, any(i['type'] == 'image' for i in p['input']), said, x.split('\n')[0][:80], x.split('Done so far')[-1][:300] if 'Done so far' in x else '')); log.flush()
    time.sleep(1.35 if e == 'none' else 1.85)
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
