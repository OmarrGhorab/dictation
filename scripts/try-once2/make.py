# Pages with a known number of things, to switch between.
import sys, pathlib
out = pathlib.Path(sys.argv[1]); out.mkdir(exist_ok=True)
for name, many in (("Alpha", 12), ("Bravo", 60), ("Charlie", 300), ("Delta", 1500)):
    rows = "".join(f'<div class=c><h3>{name} heading {i}</h3><p>Some <i>words</i> about <a href="#{i}">{name} link {i}</a> and more of them.</p><button>{name} button {i}</button></div>' for i in range(many // 3))
    (out / f"{name}.html").write_text(f'<!doctype html><meta charset=utf-8><title>{name} page</title><style>.c{{display:inline-block;width:260px;margin:4px;border:1px solid #ccc}}</style><button>{name} first</button><input placeholder="{name} search">{rows}<button>{name} last</button>')
