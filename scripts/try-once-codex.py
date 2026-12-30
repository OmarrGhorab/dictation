# For one run only: stands in for "codex app-server", about 1.35 s to the first word without thinking and 1.85 s with a little,
# and 77 words' parts a second, as published for OpenAI's Terra.
import sys, json, time, threading, os, tempfile, subprocess
told = []
log = open(os.path.join(tempfile.gettempdir(), 'standin.log'), 'a', encoding='utf-8')
lock = threading.Lock()
def out(d):
    with lock: sys.stdout.write(json.dumps(d) + '\n'); sys.stdout.flush()
n = [0]
def turn(p, u):
    t, x, e = p['threadId'], p['input'][-1]['text'], p.get('effort') or 'low'
    said = x.split('The person said:')[-1]
    a = 'computer' if x.startswith('Sentence:') else 'goal "Seven times eight"\nopen "Calculator"\nthen click "7"\nthen click "Multiply"\nthen click "8"\nthen click "Equals"\ndone' if 'seven' in said else 'goal "Write a shopping list"\nopen "Notepad"\nthen fill "Text Editor" "Shopping:\\nmilk\\neggs"\ndone' if 'shopping' in said else 'goal "Nothing"\ndone'
    time.sleep((1.35 if e == 'none' else 1.85) + len(a) / 4 / 77)
    if 'calculator says' in said:
        ps = "Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes; $c = New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::AutomationIdProperty, 'CalculatorResults'); $r = [System.Windows.Automation.AutomationElement]::RootElement.FindFirst('Descendants', $c); if ($r) { $r.Current.Name } else { 'no display found' }"
        r = subprocess.run(['powershell', '-NoProfile', '-Command', ps], capture_output=True, text=True, stdin=subprocess.DEVNULL)
        log.write('   the calculator itself says: %s %s\n' % (r.stdout.strip(), r.stderr.strip()[:200]))
        if not told: told.append(1); log.write('   the question: %r\n' % x[:3000])
    log.write('stand-in: effort %s, picture %s, %r\n' % (e, any(i['type'] == 'image' for i in p['input']), a)); log.flush()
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
