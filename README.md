# dictation

A desktop dictation app for Windows: speak, and the text appears where you are typing.

**Status:** design stage. There is no app code here yet.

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
