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
