# Voice control

Works a Windows computer from words. It is a program of its own beside the dictation app, and draws with the same components from `app/kit`.

This is a first version. Commands are typed for now; the same reading of words is made for a speech model that mishears.

## Try it

```shell
blood build control.main -o dist/voice-control
dist/voice-control
```

`--do` carries out commands without the window, one after another:

```shell
dist/voice-control --do "open youtube" "until: YouTube" "search for red pandas" "scroll down"
```

## What it knows

| Say | What happens |
|---|---|
| Open YouTube, open Discord, open the calculator | Opens the site, or the program from the start menu. A program that is open already comes to the front. |
| Search for red pandas, search YouTube for red pandas | Searches the site in front, or Google |
| Make that blue whales | The last search again with other words, in the same tab |
| Scroll down, scroll up, scroll to the top | Turns the wheel over the window in front |
| Go back, go forward, refresh the page | |
| New tab, next tab, previous tab, close this tab | |
| Pause, play, next video, stop | Asks whatever is playing, through Windows |
| Volume up, volume down, mute, sound on | |
| Full screen, exit full screen | |
| Type hello there | Types into the window in front, and never presses Enter |

Several commands can go in one sentence: "open YouTube and search for red pandas". Esc stops everything.

It doesn't send, buy, delete or close programs. Picking a result comes later.

## How it's built

| Folder | What's in it |
|---|---|
| `words/` | From words to goals. `read.blood` cuts a sentence into commands, `sound.blood` compares how words sound, `goal.blood` has every command. |
| `state/` | What was asked, what waits and what came of it. Touches nothing, so tests can follow every step. |
| `platform/` | The computer, in C behind one interface. Only Windows can be worked today; on macOS and Linux every command answers that it can't. |
| `screens/` | The window |

`words/` never guesses while somebody still talks: only commands that are exact and complete count then. Once they are done, the closest command wins if it is close enough and clearly ahead of the next one.

`scripts/try-control.ps1` tries all of this on a real Windows desktop with Notepad, Chrome, Edge and YouTube.
