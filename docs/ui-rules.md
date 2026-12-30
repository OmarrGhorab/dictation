# Interface rules

Everything people see is one of the app's own components, and every component comes from the design file. Nothing is a stock control from a library, and nothing is drawn by Windows, macOS or Linux.

`blood run uilint.main` checks this, and CI fails if it finds anything.

## Where code goes

| Folder | May do | May not do |
|---|---|---|
| `app/kit/` | Draw. This is the component library, `dictation.kit`. | Use `ui.kit`, `ui.desktop` or system-drawn fields and symbols |
| `app/screens/`, `app/main.blood` and everything else | Call `dictation.kit`, and arrange things with calls that draw nothing: `v.col`, `v.row`, `v.stack`, `v.scroll`, `v.grid`, `v.list`, `v.space`, `v.spacer` | Draw text, shapes, buttons, fields or images. Set a `style:`. Name a color or font. |
| `app/platform/` | Call the system: microphone, global keys, typing into other apps, the tray icon | Open system menus, dialogs or controls. The tray icon opens the app's own menu. |

Voice control, in `control/`, follows the same rules with its own `control/platform/` and `control/main.blood`, and draws with `app/kit/` too.

Only `app/main.blood` and `control/main.blood` open windows. Tests (`*_tests.blood`) may use the parts of `ui` that inspect a window.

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

It reads names, not pictures, so it can't tell whether a component looks like its design. Compare them by eye when you add or change one.
