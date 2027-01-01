# Interface rules

Everything people see is one of the app's own components, and every component comes from the design file. Nothing is a stock control from a library, and nothing is drawn by Windows, macOS or Linux.

`blood run uilint.main` checks this, and CI fails if it finds anything.

## Where code goes

| Folder | May do | May not do |
|---|---|---|
| `app/kit/` | Draw. This is the component library, `dictation.kit`. | Use `ui.kit`, `ui.desktop` or system-drawn fields and symbols |
| `app/screens/`, `app/main.blood` and everything else | Call `dictation.kit`, and arrange things with calls that draw nothing: `v.col`, `v.row`, `v.stack`, `v.scroll`, `v.grid`, `v.list`, `v.space`, `v.spacer` | Draw text, shapes, buttons, fields or images. Set a `style:`. Name a color or font. |
| `app/platform/` | Call the system: microphone, global keys, typing into other apps, the tray icon | Open system menus, dialogs or controls. The tray icon opens the app's own menu. |

`control/`, the part that works the computer by voice, draws nothing at all. Its system calls are in `control/platform/`, and its page is `app/screens/control.blood`.

`harness/pointer/` shows what an agent does, with the components of `app/kit/`, and follows the rules for screens.

Only `app/main.blood` and `harness/pointer/main.blood` open windows. Tests (`*_tests.blood`) may use the parts of `ui` that inspect a window.

## Motion

Nothing appears, moves or disappears from one frame to the next. That goes for pages, sheets, menus, notes, buttons, the dictation bar and anything added later.

- **Something that opens** goes in one of the functions in `app/kit/motion.blood`: `place` and `place_middle` for a piece of a screen, `unfold` for something that opens inside a list, `place_all` for something as large as the window. Put a `room` around an `unfold` when there is something below it, so that it moves along instead of jumping. They fade it in as it rises, and fade it out when it goes. Screens get this from `at`, so draw nothing outside of it.
- **Something that changes size, place or number** follows a spring: `v.spring` inside a component, as in `bar` and `segments`.
- **Something that changes color** when it is pointed at, pressed or chosen has `animate: true` in its style.
- **A page or step** has its own name in the `name` function in `app/screens/screens.blood`. That is what makes the old one leave and the new one arrive.
- **A window that closes with a fade** stays open until the fade is over: see `Visit` in `app/kit/visit.blood`.

Opening takes less than two thirds of a second and leaving about a tenth, so nobody waits for either. When the system is set to reduce motion, things still fade but don't slide.

## The dictation bar

People put the bar anywhere on any screen, lying or standing. `app/state/place.blood` decides where it is, and `edges` in `app/kit/bar.blood` which way it grows from there.

- The small bar is always in the middle of its window. A new shape only needs its size in `bar_shape`, and grows away from the nearest edge by itself.
- What the bar holds is laid out at its final size, and the moving edges uncover it (`still`). Never let a line of text get its width from an edge that moves: it breaks into two lines and jumps on the way.
- Look at a new shape in the middle, at each edge and in a corner, lying and standing. A test in `app/main_tests.blood` checks that it fits and stays on the screen.
- `tests/bar/bar_test.py PROGRAM` drags the bar of the finished app around, on every system. CI runs it.

## Voice control

For voice control the bar is a soft blue flower, which the code calls the drop, with a dark pill under it (`app/kit/drop.blood`, `assistant.blood`). Everything it shows comes from `app/state/live.blood`, which only reads what `control/` does, so the work never waits for the interface.

- **Options:** the page shows two things, on or off and who thinks. The panel behind that holds who thinks and how, the shortcut, and what is sent to others. Everything else works by itself. Add no option there: choose what is best, and let the app do that.
- **The drop** is worked out anew for every picture, as triangles, so its six petals can follow a voice. The dark pointer in it stays when the black one works on the screen. It has no light around it. `look` decides its mood. Give a new state a mood instead of an icon. It only moves while something happens, apart from a breath now and then, so that it costs nothing at rest.
- **The pointer** is a small black arrow with a white edge (`working_pointer`). It comes out of the drop, gives way with each press, and goes back when nothing is left to do. It has no label: the pill says what is done.
- **The pill** says one thing: what is heard, what is done now, what it asks, or what came of it. A second line is only for what the person has to know (`tells`). Presses beside the drop go to what lies under the window.
- **The field for typing a request** (`write_window` in `app/screens/panels.blood`) is the composer of the page on the panel of the menu, in a window of its own. It is the only small window that gets the keyboard, and it gives it back before anything is done.
- **The layer** (`app/kit/layer.blood`) is a window over the whole screen that lets every press through. It shows the working pointer, the notes and the short answers, and never colors the screen: no glow, and no frame around what is used. It is one point lower than the screen, or Windows takes it for a game, and voice control never sees it in its own pictures. The bar always lies in front of it (`raise_bar`).
- **Answers on the screen** (`answer_note` in `app/kit/layer.blood`, `app/state/said.blood`): up to six short lines in a black box with fully round ends that hugs its words. It opens out of a dot and closes into it, and its first picture shows it closed (`fresh`). Its words are written letter by letter at an even pace (`told`), the last ones softly, and the box grows with them, however they come from the model. It lies beside what was asked about, or else beside the person's pointer, where nothing is drawn, and never on the bar, the pointer or something that is pointed out. A new one goes below the one before. It lets presses through, so nothing on it can be pressed: it goes after a while, when somebody says "close that", or when what is under it is used, and can be seen through while the pointer is on it. The bar doesn't repeat it.
- **The list** (`step_list` in `app/kit/layer.blood`) shows a request of several things: what is done, what is being done, and what is to come. It is written as the answers are, in the same box and lettering (`written`): letter by letter, all of it within about two and a half seconds. It lies in the lower corner away from the bar, lets presses through, can be seen through while the pointer is on it, and closes a moment after the last step. Of more than ten steps it shows the ones around the current one. The dashes on the bar and the steps on the page count the same things.
- **The card** (`app/kit/answer.blood`) is for longer answers, and for text that was copied or typed for the person. It stays until it is closed or something else is asked. No button on it may take the keyboard from the box the person is in.
- **The pictures** on the idea cards (`app/kit/sketch.blood`) appear from a certain height on. Look at the page at both sizes.

## Mouse pointer

Everything a click does something to shows the hand, and every text field shows the text cursor. `app/kit/cursor.blood` decides that for all windows at once: something you can press gets the hand by itself. Don't set a cursor anywhere else. If a click does something but the thing isn't a button to the eye, such as the dimmed area behind a sheet, name it in `is_backdrop`.

## Large windows

Look at every screen at 1160 by 760 and maximized at 1920 by 1080. Nothing may be cut off, and a large window may not leave a hole in the middle: sheets get wider and the character grows (`grown` in `app/screens/screens.blood`).

## Adding a component

1. Check that it is in the design file. If it isn't, it has to be designed first.
2. Add its name to `design/components.txt` if it isn't there yet, spelled as in the design.
3. Write it in `app/kit/`, with its design name above each public function that draws:

   ```blood
   /// Figma: Button
   pub fn button<Msg>(mut v: ui.View<Msg>, key: str, label: str, move msg: Msg) {
   ```

   Parts that only other components use are `priv` and need no name.

## When the check fails

Move the drawing into a component, or use the component that already exists. There is no way to switch the check off for a line or a file. If a rule itself is wrong, change it in `tools/uilint/rules.blood` with a test, in its own pull request.

## What the check can't see

It reads names, not pictures, so it can't tell whether a component looks like its design, whether it moves smoothly, or whether a large window looks right. Run the app and look when you add or change one. The tests in `app/main_tests.blood` check the pointer over buttons, fields and backdrops.
