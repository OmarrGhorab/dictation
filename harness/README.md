# The harness: hands for an agent

Agents that use a computer mostly take a picture, press one thing, and take another picture. The harness lets an agent such as Claude Code or Codex work a browser and a folder with scripts of many steps instead. Every step waits until it can be done and is checked in code. The agent is asked again only when something doesn't fit, and then gets the page as a short text.

It is an MCP server with two tools:

| Tool | What it does |
|---|---|
| `run` | Runs a script, for example “go through all pages of this table and star the highest order”. Takes the list of goals with it. |
| `look` | Shows a page as text, with everything that can be pressed or filled. A picture only when asked for one. |

**Goals.** Each goal comes with a proof, a small script that may only look. After every run the engine tries the proofs of the goals that are open and ticks those that hold. Saying that something is done doesn't tick it.

## Use

```shell
blood build harness.main -o dist/harness
claude mcp add hands -- "$PWD/dist/harness" --folder ~/Documents/work --site example.com
```

| Option | |
|---|---|
| `--folder DIR` | The only folder it may read and write |
| `--site HOST` | A site it may open, subdomains included. Repeat it for more, or give `*` for all. |
| `--allow send`, `buy`, `delete` | What it may do that can't be taken back |
| `--show` | Shows the browser, for example to sign in |
| `--fresh` | An empty browser profile that is deleted at the end |
| `--limit SECONDS` | How long one script may take, 180 when not given |

It uses the Chrome, Edge or Chromium on the computer with a profile of its own, in `%LOCALAPPDATA%\DictationHarness` or `~/.dictation-harness` (`HARNESS_HOME`). `HARNESS_CHROME` names another browser, `HARNESS_CHROME_ARGS` gives it more options.

## What holds it back

All of this is decided in code, in `gate.blood` and `files.blood`, whatever the agent or a page says:

- It opens only the sites that were allowed, also when a page, a redirect or a new window tries.
- It touches only the one folder. Paths and links that lead out of it are refused.
- What a file held before it is written over, and everything removed, goes to `trash` in the harness's own folder.
- Buttons that send, buy or delete are refused without `--allow`, also by Enter, by position, and for a “Yes” in a dialog that asks about it.
- Scripts run in an empty page without network, files or a way to other pages.
- What it did is in `log.txt` in its own folder, without what was written into fields.

Its limits:

- Risky buttons are known by their English and Arabic words. In other languages, or behind a name that says nothing, they aren't recognized.
- A site that was allowed gets whatever the agent writes into it, and may load things from elsewhere, like in any browser.
- It doesn't see into frames from other sites, and a drawing only as a picture.
- Websites that refuse automated browsers refuse this one too.

## The code

| File | |
|---|---|
| `main.blood` | The MCP server and its options |
| `run.blood` | Runs scripts step by step, keeps the goals |
| `hand.blood` | What a script can use, in JavaScript |
| `page.blood` | What is put into every page: names, finding, the page as text, in JavaScript |
| `web.blood` | Steps in the page: pressing, filling, waiting |
| `chrome.blood` | Starts Chrome and talks to it |
| `files.blood`, `gate.blood` | Files, and what may be done |
| `bench/` | 20 tasks to measure it with. See [bench/README.md](bench/README.md) |
