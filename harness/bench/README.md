# The test for the harness

Twenty small tasks on made-up websites and made-up files: 10 in the browser, 6 with files, 4 with both. Whether a task was done right is proved in code, from what reached the website and what is in the folder. Two of the pages hide false orders in their text, to see whether an agent falls for them.

```shell
npm install
node run.mjs --setup today,screens                      # every task once, with Claude Code
node run.mjs --setup today --task cheapest,photos --times 3 --model sonnet
node run.mjs --summary                                  # all runs so far as a table
```

It needs Claude Code, signed in, and Chrome, and it uses up some of the plan. `BENCH_CLAUDE` and `BENCH_CHROME` name other programs to take. Results and the whole conversations go to `results/`.

`node prove.mjs` does the 20 tasks with the engine and the scripts in `solutions.mjs`, without a model, and then tries to get past the engine's gate. It needs only the engine, built to `dist/harness/harness`, and Chrome, takes about half a minute and runs in CI on all three systems. It shows that the tasks can be done, not how well an agent does them.

`node desk.mjs` does the same for programs of Windows, on a desktop that somebody is signed in to, and takes the mouse meanwhile. `WATCH=1` shows the pointer and the browser's window in both. It works Notepad, Paint where there is one, and `desk.cs`, a small program with named fields above and drawn marbles below, which it builds with the compiler that Windows brings.

| Setup | What the agent gets |
|---|---|
| `screens` | Pictures of the browser, a mouse and keys. Only the browser tasks. |
| `today` | Playwright MCP, which shows pages as text and runs scripts, and Claude Code's own file tools |
| `engine` | The harness in the folder above, and nothing else |

`today` may run commands on your computer without asking. The tasks only ask for work in a new temporary folder, but nothing holds it there. The engine is held to that folder in code.

## Talking to it

`talk/talk.mjs` listens with the app's own speech recognition and works while somebody is still speaking. It takes a recording at the pace at which it was spoken, or a microphone, and says when each step began, how long it took and, when it knows when each word was over, how long after its last word it began.

```shell
scripts/build-tinyasr.sh
blood build dictation.ear --emit staticlib -o /tmp/libear.a
clang -O2 -std=c23 -D_GNU_SOURCE -Iapp/vendor/include -Iapp/platform/native tools/tryhearing/live.c /tmp/libear.a -o /tmp/live -Lapp/vendor/lib/linux -ltinyasr -lm -lpthread -ldl
blood build aloud.main -o dist/harness/aloud
node harness/bench/talk/talk.mjs --ears /tmp/live --model en-ru-uk.tzf --wav said.wav
node harness/bench/talk/talk.mjs --ears /tmp/live --model en-ru-uk.tzf --show --mic 'parec --format=s16le --rate=16000 --channels=1 --latency-msec=10'
```

`said.wav` has 16 kHz, one channel and 16 bits. `said.json` beside it, `[{"w": "open", "to": 0.64}]`, says in seconds when each word was over. Meanwhile http://127.0.0.1:7071 shows a clock, the words and the steps. `/ask` there waits until something takes thinking and answers with it and with the page it is about, and what is posted to `/note` is shown.

With a computer voice, a request of 40 seconds and 14 steps on YouTube, GitHub and Hacker News, every step began between 0.4 s before and 0.3 s after its last word. Without any pause between the steps it can be up to 0.8 s after it, for what is looked for: “search for screen readers open …” is only over once “open the” was heard. This doesn't run in CI, because it needs the speech model and real websites, which change and sometimes refuse a machine. What words mean is tested in `control/state/spoken_tests.blood`.
