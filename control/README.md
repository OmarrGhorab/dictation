# Voice control

Works a Windows computer from words. It is a program of its own beside the dictation app, and draws with the same components from `app/kit`.

This is a first version. Type a command, or hold right Ctrl and say it.

## Try it

```shell
scripts/build-tinyasr.sh
scripts/get-english.sh dist/assets/speech   # the speech model, 33 MB
cp -r app/assets/fonts dist/assets/
blood build control.main -o dist/voice-control
dist/voice-control
```

`--do` carries out commands without the window, one after another:

```shell
dist/voice-control --do "open youtube" "until: YouTube" "search for red pandas" "scroll down"
```

`"hear: scroll-down.wav"` among them plays a recording (16 kHz, one channel, 16 bits) into the ear at normal speed, as if somebody held the key for that long, and prints when each command was understood. `--sound scroll-down.wav` opens the window with that recording in the microphone's place.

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

## Talking

The microphone is open while right Ctrl is held and for at most a quarter of a second after. Sound is kept in memory until the words are read, and nothing leaves the computer. With another key, right Ctrl is an ordinary Ctrl.

A command that no further word can change, such as "scroll down", is carried out while the key is still held, a moment after its last word. Searches, text to type and everything that was misheard wait until it is let go.

TinyASR hears words shorter than about a fifth of a second badly: a quick "play" or "pause" can come out as nothing. "Pause the video" works.

## Several at once

Several commands can go in one sentence: "open YouTube and search for red pandas". Esc stops everything.

It doesn't send, buy, delete or close programs. Picking a result comes later.

## How it's built

| Folder | What's in it |
|---|---|
| `words/` | From words to goals. `read.blood` cuts a sentence into commands, `sound.blood` compares how words sound, `goal.blood` has every command. |
| `state/` | What was asked, what waits and what came of it. Touches nothing, so tests can follow every step. |
| `platform/` | The computer, in C behind one interface. `native/hear.c` turns sound into words with TinyASR and is the same everywhere. Only Windows can be worked today; on macOS and Linux every command answers that it can't. |
| `screens/` | The window |

`words/` never guesses while somebody still talks: only commands that are exact and complete count then. Once they are done, the closest command wins if it is close enough and clearly ahead of the next one.

`scripts/try-control.ps1` tries all of this on a real Windows desktop with Notepad, Chrome, Edge and YouTube, typed and spoken by the computer's own voice.
