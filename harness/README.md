# The harness: hands for an agent

Agents that use a computer mostly take a picture, press one thing, and take another picture. The harness lets an agent such as Claude Code or Codex work a browser, a folder and the programs of Windows with scripts of many steps instead. Every step waits until it can be done and is checked in code. The agent is asked again only when something doesn't fit, and then gets the page or the window as a short text.

It is an MCP server with two tools:

| Tool | What it does |
|---|---|
| `run` | Runs a script, for example “go through all pages of this table and star the highest order”. Takes the list of goals with it. |
| `look` | Shows a page or a program as text, with everything that can be pressed or filled. A picture only when asked for one. |

**Goals.** Each goal comes with a proof, a small script that may only look. After every run the engine tries the proofs of the goals that are open and ticks those that hold. Saying that something is done doesn't tick it.

**Programs.** `app.open("Notepad")`, `app.press("Save")`, `app.fill("File name:", "a.txt")`: programs are worked by the names of their buttons and fields, with the eyes and hands of voice control (`control/platform`). Words that a window only draws are read from a picture of it on the computer itself. This works on Windows. On macOS and Linux those steps say that they can't.

**What is only drawn.** A chart, a map, a game or a drawing program has no names. There the agent looks at one picture to learn what it is, and the script does the rest: `view()` and `app.view()` give it the pixels, with `find` for everything of one colour, and it clicks, drags, draws and looks again by itself, several times a second and without asking the agent. For what is quicker than that, `app.play` takes moves and rules that are followed sixty times a second. It is the language that voice control plays games with.

## Use

```shell
blood build harness.main -o dist/harness
claude mcp add hands -- "$PWD/dist/harness" --folder ~/Documents/work --site example.com --app Notepad --app Paint
```

| Option | |
|---|---|
| `--folder DIR` | The only folder it may read and write |
| `--site HOST` | A site it may open, subdomains included. Repeat it for more, or give `*` for all. |
| `--app NAME` | A program of Windows it may work in, for example `Notepad`. `NAME=COMMAND` also says how to start it. `*` is all programs but terminals, browsers, File Explorer, code editors, password managers and the agents' own apps, which each need their name. |
| `--allow send`, `buy`, `delete` | What it may do that can't be taken back |
| `--show` | Shows the browser, for example to sign in |
| `--fresh` | An empty browser profile that is deleted at the end |
| `--limit SECONDS` | How long one script may take, 180 when not given |

It uses the Chrome, Edge or Chromium on the computer with a profile of its own, in `%LOCALAPPDATA%\DictationHarness` or `~/.dictation-harness` (`HARNESS_HOME`). `HARNESS_CHROME` names another browser, `HARNESS_CHROME_ARGS` gives it more options.

## What holds it back

All of this is decided in code, in `gate.blood` and `files.blood`, whatever the agent or a page says:

- It opens only the sites that were allowed, also when a page, a redirect or a new window tries.
- It works only in the programs that were allowed. Before every step it checks that the right window is in front, and nothing goes to another one. The Windows key is never pressed.
- While the person uses the mouse, it waits.
- It touches only the one folder. Paths and links that lead out of it are refused.
- What a file held before it is written over, and everything removed, goes to `trash` in the harness's own folder.
- Buttons that send, buy or delete are refused without `--allow`, also by Enter, by position, and for a “Yes” in a dialog that asks about it.
- Scripts run in an empty page without network, files or a way to other pages.
- What it did is in `log.txt` in its own folder, without what was written into fields.

Its limits:

- A program that was allowed can do there whatever it can do for the person: save anywhere, open any file, use the accounts it is signed in to. The folder and the sites only hold for the steps of the harness itself.
- A program is worked in front, on the person's own screen. They can't do something else on it at the same time.
- It can't work windows that run as administrator.
- A picture is at most about 1280 by 720, so small print in a large window may not be readable.
- Rules for games that click wherever a colour turns up can't be checked before each click. They are refused in windows with a button that sends, buys or deletes.
- Risky buttons are known by their English and Arabic words. In other languages, or behind a name that says nothing, they aren't recognized.
- A site that was allowed gets whatever the agent writes into it, and may load things from elsewhere, like in any browser.
- It doesn't see into frames from other sites other than as a picture.
- Websites that refuse automated browsers refuse this one too.

## The code

| File | |
|---|---|
| `main.blood` | The MCP server and its options |
| `run.blood` | Runs scripts step by step, keeps the goals |
| `hand.blood` | What a script can use, in JavaScript |
| `page.blood` | What is put into every page: names, finding, the page as text, in JavaScript |
| `desk.blood` | Programs of Windows: finding, pressing, pictures, games |
| `web.blood` | Steps in the page: pressing, filling, waiting |
| `chrome.blood` | Starts Chrome and talks to it |
| `files.blood`, `gate.blood` | Files, and what may be done |
| `bench/` | 20 tasks to measure it with. See [bench/README.md](bench/README.md) |
