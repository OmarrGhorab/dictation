# dictation

A desktop dictation app for Windows, macOS and Linux: speak, and the text appears where you are typing.

Speech is turned into text on the computer itself. Nothing you dictate is sent anywhere unless you let ChatGPT do the thinking; it then listens too, until you turn that off. Otherwise the app only goes online to download a language. Voice control works on the computer too, unless you choose a model in your ChatGPT account for it: see [control/README.md](control/README.md).

**Status:** early. It works on Windows and on Linux with X11. On macOS only the tests have used it so far.

- Hold <kbd>Ctrl</kbd> + <kbd>Win</kbd> (<kbd>Control</kbd> + <kbd>Option</kbd> on a Mac), talk, let go. Add <kbd>Space</kbd> to turn dictation on until you press them again.
- Voice control (Windows) is off until you turn it on with <kbd>Alt</kbd> + <kbd>Shift</kbd> + <kbd>V</kbd>. While it is on the bar says so, and the same keys turn it off.
- Prefer to press once to start and again to stop? Settings has that too, and every shortcut can be changed there, also to a single key.
- Drag the small dark bar anywhere, also to another screen. At the left or right edge it stands up, and its menu (right-click) can turn it too. It is in the same place next time.
- The words go into the text box where you began to talk, even if you switch to another tab or window meanwhile. If that box is closed or shows something else by then, they go to the clipboard, and the bar says so.
- 81 languages, about 35 MB each.
- Names it should know, and snippets: say a little, and it writes a lot.
- On Windows, the mouse and the keys by voice: “scroll”, “click”, “right click”, “move the mouse left”, “press enter” or “copy” are done the moment you say them, without a model.
- On Linux there is no tray icon: right-click the bar for the menu. Wayland doesn't let apps see keys or type into other apps, so dictating into them needs an X11 session.
- X11 also doesn't tell what is inside a window. Words for a browser tab that isn't open any more go to the clipboard there, instead of into the tab.
- On Windows it can't type into programs that run as administrator, unless it runs as administrator too.

## Run it

Install [Blood 0.0.30](https://github.com/anomalyco/blood#get-started) and [what its interface library needs](https://github.com/anomalyco/blood/tree/v0.0.30/pkg/ui#add-it-to-a-project) on your system, then:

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
| `app/state/` | What the app knows, and what each key and click does. No files, no windows, so it is easy to test |
| `app/work/` | Carries out what the state asks for: recording, typing, saving, downloading |
| `app/platform/ear/` | One sentence, from sound to words, and when it is over |
| `app/platform/chords/` | Which shortcut a key belongs to |
| `app/platform/` | The microphone, keys, typing and tray icon of each system, in C behind one interface |
| `app/speech/`, `app/clips/` | Languages, and the character's moving scenes |
| `app/main.blood` | The windows and the loop |
| `harness/` | Hands for an agent such as Claude Code: a browser, a folder and the programs of Windows, worked by scripts and checked in code. In the Windows app it is what does the steps for “Agent, …”. See [harness/README.md](harness/README.md) |
| `site/` | The website, in its own workspace. See [site/README.md](site/README.md) |
| `tools/assets/` | Makes the fonts, icons and scenes in `app/assets/` from the design |
| `tools/replay/` | Plays written-down requests to voice control on made-up windows, and says what went wrong |
| `tools/tryhearing/` | Measures how soon and how well commands are heard |
| `tools/aloud/` | Says which steps are in words that are still being said, for the harness |

On Ubuntu 24.04, `scripts/setup-linux.sh` installs the libraries. Then set `BLOOD_CC=clang-19`.

The interface uses only the app's own components: see [docs/ui-rules.md](docs/ui-rules.md). To publish a version, see [docs/releasing.md](docs/releasing.md).

## Built with

- [Blood](https://github.com/anomalyco/blood) for the app and its interface. Its Windows support is still experimental.
- [TinyASR](https://github.com/dkaraush/tinyasr) for speech recognition.

Everything else it includes is listed in [app/assets/LICENSES.txt](app/assets/LICENSES.txt).

## Working on this repo with Claude Code

This repo turns on [pstack](https://github.com/cursor/plugins/tree/main/pstack), Lauren Tan's engineering skills (MIT), in `.claude/settings.json`. Claude Code offers to install it the first time you open and trust the folder. To install it by hand:

```shell
claude plugin marketplace add cursor/plugins
claude plugin install pstack@cursor-plugins --scope project
```

Start a task with `/pstack:poteto-mode`. The models it uses for each role are already set in `.claude/rules/pstack-models.md`; edit that file to change them. `/pstack:poteto-help` explains the other skills.
