#!/usr/bin/env python3
"""Prepare a locally supplied survival-wiki collection for the CroS CSP reader."""
import argparse
import csv
import re
import shutil
import tempfile
from pathlib import Path

PAGE_BYTES = 3600
MAX_ARTICLES = 240
HEADER = "CROS-FIELD-LIBRARY/1"

def clean(s):
    return "".join(c for c in s.replace("\r\n", "\n").replace("\r", "\n")
                   if c in "\n\t" or ord(c) >= 32 and ord(c) != 127)

def clip(s, limit):
    return clean(s).replace("\n", " ").replace("\t", " ").strip().encode("utf-8")[:limit].decode("utf-8", "ignore")

def markdown(raw):
    raw = clean(raw.lstrip("\ufeff"))
    meta = {}
    if raw.startswith("---\n"):
        end = re.search(r"(?m)^---\s*$", raw[4:])
        if end:
            for line in raw[4:4 + end.start()].splitlines():
                m = re.match(r"^([\w-]+):\s*(.*?)\s*$", line)
                if m:
                    meta[m.group(1).lower()] = m.group(2).strip("\"'")
            raw = raw[4 + end.end():].lstrip("\n")
    title = re.search(r"(?m)^#\s+(.+)$", raw)
    if title and not meta.get("title"):
        meta["title"] = title.group(1).strip()
    raw = re.sub(r"!\[([^\]]*)\]\([^\n]*?\)", lambda m: "[Illustration: " + (m[1] or "see original") + "]", raw)
    raw = re.sub(r"\[([^\]]+)\]\([^\n]*?\)", r"\1", raw)
    raw = re.sub(r"(?m)^#{1,6}\s+", "", raw)
    raw = re.sub(r"(?m)^\s*```[\w+-]*\s*$", "", raw)
    raw = raw.replace("**", "").replace("__", "")
    return meta, raw.strip()

def pages(text):
    # Split by paragraphs/words where possible, without splitting UTF-8 characters.
    result = []
    while len(text.encode("utf-8")) > PAGE_BYTES:
        chunk = text.encode("utf-8")[:PAGE_BYTES].decode("utf-8", "ignore")
        split = max(chunk.rfind("\n"), chunk.rfind(" "))
        if split >= len(chunk) // 2:
            chunk = chunk[:split]
        result.append(chunk.rstrip())
        text = text[len(chunk):].lstrip()
    result.append(text)
    if len(result) > 999:
        raise ValueError("A document exceeds the 999-page limit")
    return result

def catalogue(root):
    # README documents a TSV catalogue; also tolerate a header or no catalogue.
    result = {}
    tsv = root / "wiki" / "catalog.tsv"
    if tsv.is_file():
        with tsv.open(encoding="utf-8-sig", errors="strict", newline="") as f:
            for row in csv.reader(f, delimiter="\t"):
                if len(row) < 4:
                    continue
                title, category, _, filename = row[:4]
                key = Path(filename).name.casefold()
                if key.endswith((".md", ".txt", ".markdown")):
                    result[key] = (title, category)
    return result

def convert(source, output):
    source = source.expanduser().resolve()
    output = output.expanduser().resolve()
    if output.exists():
        raise ValueError(f"Output already exists: {output}. Choose a new folder.")
    candidates = [source, source / "sdcard", source / "SD"]
    root = next((p for p in candidates if (p / "wiki" / "articles").is_dir() or
                 (p / "library" / "fm21-76").is_dir()), None)
    if root is None:
        raise ValueError("Cannot find wiki/articles or library/fm21-76. Point the script at the extracted repository or its sdcard folder.")
    lookup = catalogue(root)
    entries = []
    for folder, fallback in [(root / "wiki" / "articles", "Reference"), (root / "library" / "fm21-76", "FM 21-76")]:
        if not folder.is_dir():
            continue
        for file in sorted(folder.rglob("*"), key=lambda p: str(p).casefold()):
            if not file.is_file() or file.is_symlink() or file.suffix.lower() not in (".md", ".txt", ".markdown"):
                continue
            if file.stat().st_size > 2 * 1024 * 1024:
                raise ValueError(f"Text file exceeds import limit: {file}")
            meta, body = markdown(file.read_text(encoding="utf-8-sig"))
            if not body:
                continue
            inferred_title, inferred_cat = lookup.get(file.name.casefold(), ("", ""))
            title = clip(meta.get("title") or inferred_title or file.stem.replace("_", " ").replace("-", " "), 80)
            category = clip(meta.get("category") or inferred_cat or fallback, 60)
            if not title:
                title = "Untitled"
            if not category:
                category = fallback
            try:
                order = float(meta.get("order", "99999"))
            except ValueError:
                order = 99999
            entries.append((category, order, title, pages(body)))
    if not entries:
        raise ValueError("No Markdown or text articles found.")
    if len(entries) > MAX_ARTICLES:
        raise ValueError(f"Collection has {len(entries)} articles; this reader supports {MAX_ARTICLES}.")
    entries.sort(key=lambda e: (e[0].casefold(), e[1], e[2].casefold()))
    output.parent.mkdir(parents=True, exist_ok=True)
    temp = Path(tempfile.mkdtemp(prefix=".field-library-", dir=output.parent))
    count = 0
    try:
        dest = temp / "CroS" / "AppData" / "field-library"
        index = [HEADER]
        for i, (cat, _, title, article_pages) in enumerate(entries, 1):
            article_id = f"a{i:04d}"
            index.extend((article_id, cat, title, str(len(article_pages))))
            for j, page in enumerate(article_pages, 1):
                target = dest / "articles" / article_id / f"{j:03d}.txt"
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_text(page, encoding="utf-8", newline="\n")
                count += 1
        data = "\n".join(index) + "\n"
        if len(data.encode("utf-8")) > 32768:
            raise ValueError("Catalogue exceeds the reader's 32 KiB limit.")
        (dest / "catalog.txt").write_text(data, encoding="utf-8", newline="\n")
        (dest / "SOURCE.txt").write_text(
            "Converted from locally supplied esp32-cyd-survival-wiki reference files.\n"
            "Upstream: https://github.com/everyday3d/esp32-cyd-survival-wiki\n"
            "Text formatting simplified for CroS; consult original documents and illustrations.\n"
            "Original material retains its applicable copyright and licence terms.\n", encoding="utf-8")
        for directory in (source, root):
            for name in ("LICENSE", "LICENSE.md", "LICENSE.txt", "COPYING", "NOTICE"):
                origin = directory / name
                if origin.is_file():
                    shutil.copyfile(origin, dest / ("UPSTREAM-" + name + ".txt"))
        temp.rename(output)
    except BaseException:
        shutil.rmtree(temp, ignore_errors=True)
        raise
    print(f"Prepared {len(entries)} articles, {count} pages in {output}")
    print("Close Field Library and copy the generated CroS folder to the Ext Disk root.")

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Locally downloaded and extracted repository")
    parser.add_argument("--output", required=True, type=Path, help="New output directory")
    args = parser.parse_args()
    try:
        convert(args.source, args.output)
    except (OSError, UnicodeError, ValueError) as exc:
        parser.exit(1, f"ERROR: {exc}\n")
