# What breaks builds, and how not to

The app's C and Objective-C code is in `app/platform/native/`, and voice control's is in `control/platform/native/`. It is there for what only the system can do. What needs nothing from the system is written in Blood. You write it on one system, and it has to build and start on four kinds of computers. Nearly every build that broke did so for one of the reasons below, and each time the code was fine on the computer where it was written.

## Before you push native code

```shell
scripts/check-native.py
```

It takes two seconds and finds everything marked ✔ below. CI runs it too. On Linux it also compiles the Windows code, for which it needs `sudo apt-get install gcc-mingw-w64-x86-64`.

On a Windows PC or a Mac, `scripts/test-aim.sh` compiles that system's code and tries it with real browsers.

## The mistakes

| | What happened | What to do |
|---|---|---|
| ✔ | A variable was called `small`. Microsoft's headers turn that word into `char`, and `hyper`, `near`, `far` and `interface` into other things. MinGW's headers don't always, so the code compiled on Linux. | Don't use these words as names. |
| ✔ | A function was called `send`. A Mac header declares the system's own `send`. | Don't name a function like one of the system's, also when it is `static`. |
| ✔ | `<initguid.h>` and `<functiondiscoverykeys_devpkey.h>` don't compile as C, and no library holds `IID_…`, `CLSID_…` and `PKEY_…` for C. MinGW has both. | Write the value down, as at the top of `win.c`. |
| ✔ | `<uiautomation.h>` didn't know the word `interface`, because `WIN32_LEAN_AND_MEAN` leaves out `<ole2.h>`. | Include `win.h` first in every Windows file. Only `win.h` includes `<windows.h>` and `<ole2.h>`. |
| ✔ | Two files included `<uiautomation.h>`. Microsoft's version defines its numbers as variables, so in C every one of them was there twice and the program didn't link. MinGW's version only names them. | Include `control/platform/native/uia.h` instead. |
| ✔ | The Mac app built, and crashed when it opened: it made its menu bar icon before AppKit had started. | Call `[NSApplication sharedApplication]` before anything of AppKit's. |
| ✔ | Two variables of the Mac's code were both called `g_tap`. Nothing but a Mac compiles that code, so nobody noticed before the push. | Look through the file for a name before you give it to something new. |
| ✔ | A function or a file was there for one system only. | Declare it in `dict.h`, write it for Linux, macOS and Windows, and list new files in `app/package.blood`. |
| ✔ | The Windows app crashed when it opened with voice control off: it asked for news of it, and the lock for that was only made when voice control starts. Every check had it switched on. | Make a lock where it is first taken, with `InitOnceExecuteOnce`. Open the app once with every feature off. |
| ✔ | `IN` or `OUT` was the name of a variable. Windows' headers define both as nothing. | Call it something else. The check compiles every file of `control/` that all systems share; add a new one to `compile_all`. |
| ✔ | A Windows file of voice control used a function without including its header. The check only compiled some of those files. | List every new file of `control/platform/native/` in `compile_all` of the check. |
| ✔ | C and Blood call each other in `control/play/`, `app/platform/ear/` and `app/platform/chords/`, and neither sees the other's types. A parameter too few or a field in another place builds, and then gives nonsense. | Change `play.h`, `ear.h` or `dict.h` together with the `@export`. The check compares parameters, results and the fields of structs. |
| | A struct that C handed to Blood had a `bool` in it that nobody had set. Blood stops the program when a `bool` is neither 0 nor 1. | Begin every such struct with `{ 0 }`. |
| | The Windows app needs Microsoft's C++ runtime. The build machines have it and people's PCs may not. | `packaging/windows/package.ps1` ships it. If the app needs another DLL, ship that too. |
| | Libraries were listed after `--` in a call of `clang`, which took them for files. | Put `--` nowhere before `-l` or `-o`. Write `./*.c` if a file's name could look like an option. |
| | A program with Rust in it got two C libraries on Windows. Clang links the static one, Rust uses the shared one. | Compile with `-fms-runtime-lib=dll`, link with `-Xlinker -nodefaultlib:libcmt`, and add `-lsynchronization`. |
| | A test took longer on the build machine than it was given. Those have no graphics card and few processors. | Wait for the thing itself, not for a fixed time, and draw as little as the test needs. |
| | The app gave a browser 0.3 seconds to say which tab was open. One that has just opened on a busy computer needs longer, so the words went to the clipboard, once in many runs. | A check that fails once in many runs still has a cause. Print what the program knew, and make the computer slow on purpose until it fails every time. |
| | The harness gave up on Chrome after ten seconds without an answer. Chrome's first start on a new machine took longer, once in many runs: it says where it listens before it answers there. | Try again until a deadline, for as long as the program runs. |
| | A test opened a second browser and took for granted that it was in front. Windows had left it behind another window. It passed as long as each browser had a machine to itself. | Bring the window to the front and wait until it is there. Try a check the way CI runs it. |
| | A check pressed Control twice in a row on a Mac. That opens Apple's question about its own dictation, which then took the keys. Two checks failed in one browser, and only sometimes. | When a check with a real browser fails, look at its picture first: CI uploads it as "What went wrong on macOS". Leave a second between two presses of one modifier. |
| | The Intel disk image failed without a word, once in many runs. `hdiutil -quiet` hides why, and it is most likely "Resource busy": macOS looks through a new disk by itself and holds on to it. | `package.sh` says what went wrong and tries again a few times. Never use `-quiet` where something can fail. |
| | The app gave the focus back to the address bar and went on at once. A busy browser did it later, so the person's next key went into the page. | Asking for the focus is not having it. Wait until the system says that it is there. |
| | A check on Linux read where the bar was before it had been shown. A window is hidden and somewhere else until its first picture is drawn, which took more than a second on a busy machine. | Ask for windows that can be seen: `xdotool search --onlyvisible`. |

## When a build breaks anyway

1. Read the logs of every system before you change anything. Often two are broken for different reasons, and a build takes minutes.
2. Fix them together, and push once.
3. If the cause isn't in the table, add a line. If a program could have noticed it, teach `scripts/check-native.py` to, and try it on the commit that broke.
