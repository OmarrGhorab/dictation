# Working in this repo

This is a [Blood](https://github.com/anomalyco/blood) app. Run `blood guide` for the language and `blood guide ui` for the interface library.

## Before you finish

Run these from the repo root. CI runs the same ones.

```shell
scripts/build-tinyasr.sh   # once, and again when its commit changes
blood check
blood lint
blood run uilint.main
blood test
```

## Interface

Read [docs/ui-rules.md](docs/ui-rules.md) before you touch anything people see. In short:

- Screens use only components from `app/kit/`, and layout that draws nothing.
- Every component comes from the design file. Never invent one, and never use a stock or system control.
- Don't weaken `tools/uilint` or add names to `design/components.txt` to make a check pass.

## Website

The website is in `site/`, a Blood workspace of its own with its own checks: see [site/README.md](site/README.md). The rules for the app's interface don't apply there.

## Other rules

- System calls go in `app/platform/`.
- Don't skip or delete a test to make CI pass.
- The app runs on Windows, macOS (Apple Silicon and Intel) and Linux. Code for one system needs a counterpart, or a clear refusal, on the others.
- This repo is public. Keep private details, keys and personal data out of files, commits and pull requests.
