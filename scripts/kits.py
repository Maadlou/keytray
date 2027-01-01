#!/usr/bin/env python3
"""Makes src/kits_data.blood from kits/*.txt. The format is explained in kits/README.md."""
import glob, os
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
FIRST = ["figma", "ink", "pen"]
ids = sorted((os.path.basename(p)[:-4] for p in glob.glob("kits/*.txt")), key=lambda i: (FIRST.index(i) if i in FIRST else 99, i))
out = ["/// The layouts for apps. Made by scripts/kits.py from kits/*.txt; do not edit.", "namespace keytray", "",
       "/// File name, app name, bundle ids, program names on Windows.", f"pub const KITS: [(str, str, str, str); {len(ids)}] = ["]
texts = {i: open(f"kits/{i}.txt", encoding="utf8").read().strip() for i in ids}
for i in ids:
    name, bundles, *programs = texts[i].splitlines()[0].split("|")
    out.append(f'    ("{i}", "{name}", "{bundles}", "{programs[0] if programs else ""}"),')
out += ["]", "", "pub fn kit_text(id: str) -> str {", "    match id {"]
for i in ids:
    assert '"#' not in texts[i], i
    out.append(f'        "{i}" => r#"{texts[i]}"#')
out += ['        _ => ""', "    }", "}", ""]
open("src/kits_data.blood", "w", encoding="utf8", newline="\n").write("\n".join(out))
print(len(ids), "apps")
