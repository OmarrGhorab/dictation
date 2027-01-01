Plays requests to voice control that are written down, on windows that are made up, and says what went wrong: **hearing** (only the words as they were heard fail), **understanding** (the wrong step, or none), **clicking** (the right step in the wrong place) or **stopping** (something was still begun after a stop).

```shell
blood run replay.main                       # all of them
blood run replay.main -- "the other one"    # one, with every step and its times
blood run replay.main -- --unseen           # only those that are kept back
blood run replay.main -- --without          # with "Understand goals" off
blood run replay.main -- --speed            # the same requests typed and spoken: when the first thing is done
```

`blood test` plays all of them too. It needs no Windows, no microphone and no account.

## What it doesn't tell

- **The model's answers are written down in the cases.** So this shows whether a request goes to a model at all, whether the question holds what is needed to answer it, and whether the answer is done in the right window. It doesn't show how well ChatGPT or Claude understands anything: `trycontrol --chatgpt` and `--claude` ask the real ones.
- **What was heard is written by hand**, and not taken from recordings. `tools/tryhearing` measures those.
- **The clock is made up** (the numbers at the top of `play.blood`). Its times can be compared with each other, before and after a change, and with nothing else. The app writes the real ones, without any words, to `times.csv` in its data folder, unless it was told to keep nothing.

## A case

```
# goes elsewhere and comes back; windows
screen list = Reports - Files | Files | 1
  button Sort
  go press Sort -> sorted
screen sorted = Reports - Files | Files | 1
  text Sorted by date
screen other = Inbox - Mail | Mail | 9
  button Sort
plan list
  goal "Oldest first"
  click "Sort"
  done
plan sorted needs click “Sort”
  goal "Oldest first"
  done
say put the older ones at the top
heard put the older ones at the tap
goes 700 other
goes 3500 list
want press Sort @ list
ends sorted
never press Sort @ other
```

| Line | Meaning |
|---|---|
| `# name; group` | Then any of `unseen` (kept back: don't look at it while you change the code), `open` (no key was pressed for it), `alone` (no account). In the group `people` the words are for somebody else. |
| `screen name = title \| program \| number` | A window. Two screens with one number are one window, such as two tabs. The first one is in front. Below it what is in it: kind, name, `\|` value, `\|` how it is. `go step -> screen` says what a step leads to. |
| `plan screen needs a; b` | What a model answers when it is asked about this screen and all of these words are in the question. The first one that fits counts. |
| `say`, `heard` | What was said, and what was heard when that is something else. Several `say` follow each other. |
| `part 300 put the` | What had been heard after 300 ms, when the ordinary pace won't do. |
| `goes 700 other`, `stops 600`, `says 900 stop` | What the person does so many ms after the last word. |
| `want a; b` | Steps that have to be done in this order, `@ screen` in which window. A `*` at the end stands for anything. |
| `ears` | What the small model on this computer heard, while ChatGPT writes down what stands under `say`. That comes 1.65 s after the last word. |
| `early a; b` | Steps that have to be begun before the last word. |
| `never`, `ends`, `asks`, `calls` | What may not be done, where it ends, words that it has to answer or ask, and how often a model may be asked. |
