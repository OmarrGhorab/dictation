# dictation

A desktop dictation app for Windows, macOS and Linux: speak, and the text appears where you are typing.

**Status:** early. The app opens a window with a title and nothing else.

## Run it

Install [Blood 0.0.27](https://github.com/anomalyco/blood#get-started) and [what its interface library needs](https://github.com/anomalyco/blood/tree/v0.0.27/pkg/ui#add-it-to-a-project) on your system, then:

```shell
scripts/build-tinyasr.sh   # needs Rust
blood check
blood test
blood run dictation.main
```

| Folder | What it holds |
|---|---|
| `app/kit/` | The app's own components, one for each component in the design |
| `app/screens/` | Screens, built only from `app/kit/` |
| `app/main.blood` | State, messages and the window |

On Ubuntu 24.04, `scripts/setup-linux.sh` installs the libraries. Then set `BLOOD_CC=clang-19`.

The interface uses only the app's own components: see [docs/ui-rules.md](docs/ui-rules.md). To publish a version, see [docs/releasing.md](docs/releasing.md).

## Built with

- [Blood](https://github.com/anomalyco/blood) for the app and its interface. Its Windows support is still experimental.
- [TinyASR](https://github.com/dkaraush/tinyasr) for speech recognition.

## Working on this repo with Claude Code

This repo turns on [pstack](https://github.com/cursor/plugins/tree/main/pstack), Lauren Tan's engineering skills (MIT), in `.claude/settings.json`. Claude Code offers to install it the first time you open and trust the folder. To install it by hand:

```shell
claude plugin marketplace add cursor/plugins
claude plugin install pstack@cursor-plugins --scope project
```

Start a task with `/pstack:poteto-mode`. The models it uses for each role are already set in `.claude/rules/pstack-models.md`; edit that file to change them. `/pstack:poteto-help` explains the other skills.
