# Working in this repo

This is a [Blood](https://github.com/anomalyco/blood) app. Run `blood guide` for the language and `blood guide ui` for the interface library.

## Before you finish

Run these from the repo root. CI runs the same ones.

```shell
scripts/build-tinyasr.sh   # once, and again when its commit changes
blood check
blood lint
blood run uilint.main
scripts/check-native.py    # needs gcc-mingw-w64-x86-64
blood test
```

## Builds on every system

The same few mistakes keep breaking the Windows and Mac builds. Read [docs/building.md](docs/building.md) before you touch `app/platform/native/`, `packaging/` or the workflows. In short:

- Run `scripts/check-native.py` before each push that changes native code. It finds the mistakes that broke builds before, without waiting for CI.
- When a build breaks, read the logs of every system first, fix them all, and push once.
- A new kind of mistake goes into `docs/building.md`, and into the check if a program can find it. Never fix only the one place.

## Interface

Read [docs/ui-rules.md](docs/ui-rules.md) before you touch anything people see. In short:

- Screens use only components from `app/kit/`, and layout that draws nothing.
- Every component comes from the design file. Never invent one, and never use a stock or system control.
- Nothing jumps. Pages, sheets, menus, the bar and everything a click opens arrive and leave smoothly, with the functions in `app/kit/motion.blood`.
- Everything a click does something to shows the hand pointer. `app/kit/cursor.blood` does this in one place; never set a cursor elsewhere.
- Look at each screen you change at 1160 by 760 and maximized at 1920 by 1080, and film what moves.
- Don't weaken `tools/uilint` or add names to `design/components.txt` to make a check pass.

## Website

The website is in `site/`, a Blood workspace of its own with its own checks: see [site/README.md](site/README.md). The rules for the app's interface don't apply there.

## Other rules

- System calls go in `app/platform/`.
- Words go only into the input where the person began to talk, whatever they do meanwhile. If that input is gone, or it isn't certain, copy the words and say so. Never type them somewhere else.
- Don't skip or delete a test to make CI pass.
- The app runs on Windows, macOS (Apple Silicon and Intel) and Linux. Code for one system needs a counterpart, or a clear refusal, on the others.
- This repo is public. Keep private details, keys and personal data out of files, commits and pull requests.
