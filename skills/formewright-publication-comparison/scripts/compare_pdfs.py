#!/usr/bin/env python3
"""Compare PDF geometry, extracted text, and optionally rendered pages with Poppler."""

import argparse
from collections import Counter
from difflib import SequenceMatcher
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory
import unicodedata


def run(*args):
    return subprocess.check_output(args)


LIGATURES = str.maketrans(dict(zip("ﬀﬁﬂﬃﬄﬅﬆ", ("ff", "fi", "fl", "ffi", "ffl", "st", "st"))))


def pages(path, fold_ligatures):
    info = run("pdfinfo", path).decode()
    count = int(re.search(r"^Pages:\s+(\d+)", info, re.MULTILINE)[1])
    details = run("pdfinfo", "-f", "1", "-l", str(count), path).decode()
    sizes = re.findall(r"^Page\s+\d+ size:\s+([\d.]+) x ([\d.]+) pts", details, re.MULTILINE)
    rotations = re.findall(r"^Page\s+\d+ rot:\s+(\d+)", details, re.MULTILINE)
    geometry = list(zip(sizes, rotations))
    if len(geometry) != count:
        raise ValueError(f"Could not read all page dimensions in {path}")
    extracted = run("pdftotext", "-layout", "-enc", "UTF-8", path, "-").decode("utf-8")
    if fold_ligatures:
        extracted = extracted.translate(LIGATURES)
    text = [unicodedata.normalize("NFC", page).split() for page in extracted.split("\f")[:count]]
    return geometry, text + [[] for _ in range(count - len(text))]


def first_difference(reference, candidate):
    for tag, a, b, c, d in SequenceMatcher(None, reference, candidate, autojunk=False).get_opcodes():
        if tag != "equal":
            return " ".join(reference[a:b])[:100], " ".join(candidate[c:d])[:100]
    raise AssertionError("Expected different text")


def rendered_changes(reference, candidate):
    with TemporaryDirectory(prefix="formewright-compare-") as temp:
        folder = Path(temp)
        for name, pdf in (("reference", reference), ("candidate", candidate)):
            run("pdftoppm", "-r", "72", pdf, folder / name)
        reference_pages = sorted(folder.glob("reference-*.ppm"))
        candidate_pages = sorted(folder.glob("candidate-*.ppm"))
        return [page for page, (a, b) in enumerate(zip(reference_pages, candidate_pages), 1)
                if a.read_bytes() != b.read_bytes()]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--render", action="store_true", help="compare pixels at 72 dpi when page geometry matches")
    parser.add_argument("--fold-ligatures", action="store_true", help="compare typographic ligatures as letter sequences")
    args = parser.parse_args()
    geometry, reference_text = pages(args.reference.resolve(), args.fold_ligatures)
    candidate_geometry, candidate_text = pages(args.candidate.resolve(), args.fold_ligatures)
    print(f"Pages: reference {len(geometry)}, candidate {len(candidate_geometry)}")
    changed = [i for i, (a, b) in enumerate(zip(geometry, candidate_geometry), 1) if a != b]
    print("Changed page geometry:", changed or "none among paired pages")
    if geometry != candidate_geometry:
        print(f"First page: reference {geometry[0]}, candidate {candidate_geometry[0]}")
        print("Page boundaries differ. Compare text by section for a reflowed edition.")
        return
    changed_text = 0
    for i, (a, b) in enumerate(zip(reference_text, candidate_text), 1):
        if a != b:
            changed_text += 1
            before, after = first_difference(a, b)
            note = " (same tokens, different extraction order)" if Counter(a) == Counter(b) else ""
            print(f"Page {i} first text difference: {before!r} -> {after!r}{note}")
    print(f"Pages with extracted text differences: {changed_text}")
    if args.render:
        pixels = rendered_changes(args.reference.resolve(), args.candidate.resolve())
        print("Pages with pixel differences at 72 dpi:", pixels or "none")


if __name__ == "__main__":
    main()
