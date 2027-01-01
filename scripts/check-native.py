#!/usr/bin/env python3
"""Finds, on this computer, mistakes in the C and Objective-C code that would only show up when another system builds it.
Every check stands for a build that broke. docs/building.md tells what happened and how to avoid it.
Usage: scripts/check-native.py   On Linux it also compiles the Linux and the Windows code."""
import ctypes, os, pathlib, re, shutil, subprocess, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
NATIVE = ROOT / "app/platform/native"
FILES = sorted([*NATIVE.glob("*.[chm]"), *(ROOT / "tests/aim").glob("*.[chm]")])
# Voice control. It has headers of its own and is linked into the same program.
CONTROL = ROOT / "control/platform/native"
CONTROL_FILES = sorted(CONTROL.glob("*.[ch]"))
# What each system builds, and what it shares with others.
SYSTEMS = {"Linux": ("linux", "unix.c", "engine.c"), "macOS": ("mac", "unix.c", "engine.c"), "Windows": ("win", "engine.c")}
# Microsoft's headers make these ordinary words into something else. MinGW's do it in fewer places.
WINDOWS_WORDS = {"small": "char", "hyper": "__int64"}
problems = []


def bare(path):
    """The code without comments and strings. Lines stay where they are."""
    keep_lines = lambda m: m[0][0] * 2 if m[0][0] in "\"'" else "\n" * m[0].count("\n")
    return re.sub(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])+\'|//[^\n]*|/\*.*?\*/', keep_lines, path.read_text(encoding="utf-8"), flags=re.S)


def problem(path, code, at, what):
    problems.append(f"{path.relative_to(ROOT)}:{code.count(chr(10), 0, at) + 1}: {what}")


def functions(code):
    """The functions a file defines, and where."""
    return [(m[1], m.start(1)) for m in re.finditer(r"^(?!typedef)[A-Za-z_][\w \t*]*?[ \t*](\w+)\([^;{}]*\)\s*\{", code, re.M)]


def check_names(path, code):
    system = [ctypes.CDLL(n) for n in {"linux": ["libc.so.6", "libm.so.6"], "darwin": ["libSystem.B.dylib"]}.get(sys.platform, ["ucrtbase"])]
    for name, at in functions(code):
        if name != "main" and any(hasattr(lib, name) for lib in system):
            problem(path, code, at, f"the system has a function called {name} too, and some headers declare it. Give this one another name.")


def check_twice(path, code):
    """Names a file gives to two things. Only a Mac would notice that in the Mac's code."""
    names = [(v[1], m.start()) for m in re.finditer(r"^static\s+([^;{}()=]+)[;=]", code, re.M) for part in m[1].split(",") if (v := re.search(r"(\w+)\s*(?:\[[^\]]*\]\s*)*$", part))]
    seen = set()
    for name, at in sorted(functions(code) + names, key=lambda n: n[1]):
        if name in seen: problem(path, code, at, f"{name} is already something else in this file. Give this one another name.")
        seen.add(name)


def check_windows(path, code):
    for m in re.finditer(r"#\s*include\s*<(windows|ole2|objbase|initguid|functiondiscoverykeys\w*)\.h>", code):
        if path.name == "win.h" and m[1] in ("windows", "ole2"): continue
        problem(path, code, m.start(), f"<{m[1]}.h> doesn't work here with Microsoft's headers. Include win.h, and write down the identifiers you need as in win.c.")
    if path.name == "win.h" and "<ole2.h>" not in code: problems.append("app/platform/native/win.h: <uiautomation.h> needs <ole2.h> before it.")
    for m in re.finditer(r"\b(?:IID|CLSID|PKEY)_\w+", code):
        problem(path, code, m.start(), f"no library holds {m[0]} for C. Write its value down as in win.c.")


def check_automation():
    """Microsoft's <uiautomation.h> defines its numbers as variables, so two C files with it don't link."""
    raw = [f for f in [*NATIVE.glob("*.c"), *CONTROL.glob("*.c")] if "<uiautomation.h>" in f.read_text(encoding="utf-8")]
    for f in raw[1:]:
        problems.append(f"{f.relative_to(ROOT)}: {raw[0].name} includes <uiautomation.h> too, and the two don't link with Microsoft's headers. Include uia.h.")


def check_control():
    """What control.h promises has to exist on Windows and elsewhere, and every file has to be built."""
    package = (ROOT / "control/package.blood").read_text(encoding="utf-8")
    code = bare(CONTROL / "control.h")
    there = {f.name: {name for name, _ in functions(bare(f))} for f in CONTROL_FILES if f.suffix == ".c"}
    shared = there.get("mind.c", set()) | there.get("far.c", set()) | there.get("update.c", set()) | there.get("key.c", set())
    for m in re.finditer(r"\b(ctl_\w+)\([^;{}]*\);", code):
        for system, files in {"Windows": ("windows.c", "see.c", "person.c", "picture.c", "live.c", "hands.c", "play.c", "small.c", "words.c", "icons.c", "get.c"), "Linux and macOS": ("other.c",)}.items():
            if m[1] not in shared.union(*(there[f] for f in files)): problem(CONTROL / "control.h", code, m.start(1), f"{system} has no {m[1]}. Write it there too, or one that clearly refuses.")
    # The app calls these while voice control is off too, and a lock that nobody has made yet ends the program.
    for f in CONTROL_FILES:
        text = bare(f)
        for m in re.finditer(r"\bInitializeCriticalSection\(", text):
            line = text[text.rfind("\n", 0, m.start()) + 1:m.start()]
            if "PINIT_ONCE" not in line and "locks_init" not in line: problem(f, text, m.start(), "a call that comes before this one crashes. Make the lock with InitOnceExecuteOnce, where it is taken.")
    for name in there:
        if f"platform/native/{name}" not in package: problems.append(f"control/platform/native/{name}: control/package.blood doesn't list it, so it isn't built.")


# Headers of functions that are written in Blood, and where those are.
IN_BLOOD = {CONTROL / "play.h": "control/play", NATIVE / "ear.h": "app/platform/ear", NATIVE / "dict.h": "app/platform/chords"}
SCALARS = {"u8": "uint8_t", "i32": "int32_t", "u32": "uint32_t", "u64": "uint64_t", "f32": "float", "bool": "bool"}


def c_types(list_):
    """The types in a C list of parameters or fields, without the names. `a, b` after one type are two."""
    found, last = [], ""
    for part in filter(None, (p.strip() for p in re.split(r"[;,]", list_))):
        if part == "void": continue
        m = re.fullmatch(r"(.*?[\s*])(\w+)", part)
        last = m[1] if m else last
        found.append(re.sub(r"\bstruct |\s+(?=\*)", "", last).strip())
    return found


def blood_types(list_):
    """What C has to write for a Blood list of parameters. A number may also be a pointer there, and every struct has its own name."""
    found = []
    for m in re.finditer(r"(mut )?\w+: (?:(\[)(\w+)\]|(Option<std\.ffi\.CStr>)|(\w+))", list_):
        own, const = bool(m[1]), "" if m[1] else "const "
        if m[2]: found += [const + SCALARS.get(m[3], "struct") + "*", "size_t"]
        elif m[4]: found.append("const char*")
        elif m[5] in SCALARS: found.append(SCALARS[m[5]] + ("*" if own else ""))
        else: found.append(const + "struct*")
    return found


def check_blood():
    """C and Blood don't see each other's types, so a difference between the two would only show up as nonsense or a crash."""
    for header, folder in IN_BLOOD.items():
        code = bare(header)
        structs = {m[2]: c_types(m[1]) for m in re.finditer(r"typedef struct \{([^{}]*)\} (\w+);", code)} | {m[1]: c_types(m[2]) for m in re.finditer(r"struct (\w+) \{([^{}]*)\}", code)}
        plain = lambda t: re.sub(r"\w+", lambda m: "struct" if m[0] in structs else m[0], t)
        blood = "\n".join(f.read_text(encoding="utf-8") for f in sorted((ROOT / folder).glob("*.blood")) if not f.name.endswith("_tests.blood"))
        there = {m[1]: (blood_types(m[2]), m[3] or "void") for m in re.finditer(r'@export\("(\w+)"\)\s*pub fn \w+\((.*?)\)(?: -> (\w+))?', blood)}
        prefixes = tuple({name.split("_")[0] + "_" for name in there})
        seen = set()
        for m in re.finditer(r"^(?!static|typedef|extern)([\w ]+?[ *]+)(\w+)\(([^;{}]*)\);", code, re.M):
            if not m[2].startswith(prefixes): continue
            seen.add(m[2])
            if m[2] not in there: problem(header, code, m.start(2), f"{folder} has no @export called {m[2]}."); continue
            want, gives = there[m[2]]
            have = [plain(t) for t in c_types(m[3])]
            same = len(have) == len(want) and all(h == w or (w == "uint64_t" and h.endswith("*")) for h, w in zip(have, want))
            if not same: problem(header, code, m.start(2), f"{m[2]} takes {', '.join(want) or 'nothing'} in {folder}, and {', '.join(have) or 'nothing'} here.")
            if plain(m[1].strip()) != (gives if gives == "void" else SCALARS.get(gives, "struct")): problem(header, code, m.start(2), f"{m[2]} returns {gives} in {folder}, and {m[1].strip()} here.")
        for name in sorted(set(there) - seen): problems.append(f"{header.relative_to(ROOT)}: {folder} exports {name}, which isn't declared here.")
        fields = [blood_types(re.sub(r"//.*| = [^,}\n]*", "", m[1])) for m in re.finditer(r"@repr\(C\)[^\n]*\n(?:pub )?struct \w+ \{([^}]*)\}", blood)]
        for name, have in structs.items():
            if have not in fields: problems.append(f"{header.relative_to(ROOT)}: no @repr(C) struct in {folder} has the fields of {name}: {', '.join(have)}.")
        if not there or not seen: problems.append(f"{header.relative_to(ROOT)}: its functions can't be read any more. Correct check_blood.")


def check_mac(path, code):
    menu, start = re.search(r"\bNSStatusBar\b", code), code.find("[NSApplication sharedApplication]")
    if menu and not 0 <= start < menu.start():
        problem(path, code, menu.start(), "the app crashes when it opens, unless [NSApplication sharedApplication] comes before the menu bar icon.")


def check_every_system():
    """What dict.h promises has to exist on every system, and every file has to be built."""
    package = (ROOT / "app/package.blood").read_text(encoding="utf-8")
    header = NATIVE / "dict.h"
    code = bare(header)
    promised = [(m[1], m.start(1)) for m in re.finditer(r"\b(dict_\w+)\([^;{}]*\);", code)]
    if len(promised) < 20: problems.append("app/platform/native/dict.h: its functions can't be read any more. Correct check_every_system.")
    for system, (own, *shared) in SYSTEMS.items():
        files = [f for f in FILES if f.parent == NATIVE and f.suffix != ".h" and (f.name in shared or re.fullmatch(rf"{own}(_\w+)?", f.stem))]
        there = {name for f in files for name, _ in functions(bare(f))}
        for name, at in promised:
            if name not in there: problem(header, code, at, f"{system} has no {name}. Write it there too, or one that clearly refuses.")
    for f in FILES:
        if f.parent == NATIVE and f.suffix != ".h" and f"platform/native/{f.name}" not in package:
            problems.append(f"{f.relative_to(ROOT)}: app/package.blood doesn't list it, so it isn't built.")


def compile_all():
    """Compiles what this computer can. Only a Mac can compile the Mac's code."""
    clang = os.environ.get("BLOOD_CC") or "clang-19"
    mingw = "x86_64-w64-mingw32-gcc"
    for tool, get in [(clang, "scripts/setup-linux.sh"), (mingw, "sudo apt-get install gcc-mingw-w64-x86-64")]:
        if not shutil.which(tool): return problems.append(f"{tool} is missing. Install it with: {get}")
    words = [f"-D{word}={means}" for word, means in WINDOWS_WORDS.items()]
    for command, names in [([clang, "-std=c23", "-D_GNU_SOURCE", "-Wall", "-Wextra"], ["linux.c", "unix.c"]),
                           ([mingw, "-std=c2x", "-Wall", "-DUIA_IsReadOnlyAttributeId=40015", *words], [f.name for f in NATIVE.glob("win*.c")] + ["../../../tests/aim/windows.c"])]:
        for name in names:
            if subprocess.run([*command, "-Werror", "-fsyntax-only", str(NATIVE / name)], cwd=ROOT).returncode:
                problems.append(f"{(NATIVE / name).resolve().relative_to(ROOT)}: doesn't compile")
    for command, names in [([clang, "-std=c23", "-D_GNU_SOURCE", "-Wall", "-Wextra"], ["other.c", "mind.c", "far.c", "update.c", "key.c"]),
                           ([mingw, "-std=c2x", "-Wall", "-Wextra", *words], ["windows.c", "see.c", "person.c", "get.c", "mind.c", "far.c", "update.c", "key.c", "play.c", "picture.c", "live.c", "hands.c", "small.c", "words.c", "icons.c"])]:
        for name in names:
            if subprocess.run([*command, "-Werror", "-fsyntax-only", str(CONTROL / name)], cwd=ROOT).returncode:
                problems.append(f"control/platform/native/{name}: doesn't compile")


for f in FILES:
    text = bare(f)
    check_names(f, text)
    if f.name.startswith("win"): check_windows(f, text)
    if f.suffix == ".m": check_mac(f, text), check_twice(f, text)
for f in CONTROL_FILES: check_names(f, bare(f))
check_every_system()
check_automation()
check_control()
check_blood()
if sys.platform == "linux": compile_all()
print("\n".join(problems) or "The native code has none of the mistakes that broke builds before.")
sys.exit(bool(problems))
