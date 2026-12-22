# SPDX-License-Identifier: GPL-3.0-or-later
# GoodNewsScreenSaver - Copyright (c) 2026 Markus Debus
# Checks all lang/*.txt files against lang/en.txt: missing/unknown keys and placeholder order.
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
LANG = os.path.join(HERE, "..", "lang")
PH = re.compile(r"%l?[sd]")


def load(path):
    d = {}
    for n, raw in enumerate(open(path, encoding="utf-8"), 1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if "=" not in line:
            print(f"{path}:{n}: no '='")
            continue
        k, v = line.split("=", 1)
        if k.strip() in d:
            print(f"{path}:{n}: duplicate key {k.strip()}")
        d[k.strip()] = v.strip()
    return d


ref = load(os.path.join(LANG, "en.txt"))
errors = 0
for path in sorted(glob.glob(os.path.join(LANG, "*.txt"))):
    d = load(path)
    name = os.path.basename(path)
    for k in ref:
        if k not in d:
            print(f"{name}: missing {k}")
            errors += 1
        elif PH.findall(d[k]) != PH.findall(ref[k]):
            print(f"{name}: placeholders differ in {k}: {PH.findall(d[k])} vs {PH.findall(ref[k])}")
            errors += 1
    for k in d:
        if k not in ref:
            print(f"{name}: unknown key {k}")
            errors += 1
    print(f"{name}: {d.get('LANGUAGE_NAME')} - {len(d)} keys")
sys.exit(1 if errors else 0)
