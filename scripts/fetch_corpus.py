#!/usr/bin/env python3
"""Download the complete works of Shakespeare and convert them to plain text.

Source: "The Complete Works of William Shakespeare" web edition (shakespeare.mit.edu, Jeremy Hylton),
based on the public-domain Moby Shakespeare, as mirrored at github.com/TheMITTech/shakespeare.

Writes data/works/<slug>.txt for 37 plays and 5 poem collections (154 sonnets in one file), plus
data/works/MANIFEST.tsv with slug, title and kind. The first line of every file is the title.
"""
import argparse, html, os, re, sys, urllib.request

BASE = "https://raw.githubusercontent.com/TheMITTech/shakespeare/master"
POEMS = [("sonnets", "Sonnets"), ("venus_adonis", "Venus and Adonis"),
         ("rape_lucrece", "The Rape of Lucrece"), ("lovers_complaint", "A Lover's Complaint")]
POEM_FILES = {"venus_adonis": "VenusAndAdonis", "rape_lucrece": "RapeOfLucrece",
              "lovers_complaint": "LoversComplaint"}
ROMAN = ["", "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX"]


def get(url):
    with urllib.request.urlopen(url, timeout=60) as r:
        return r.read().decode("iso-8859-1")


def to_roman(n):
    vals = [(100, "C"), (90, "XC"), (50, "L"), (40, "XL"), (10, "X"), (9, "IX"), (5, "V"), (4, "IV"), (1, "I")]
    out = ""
    for v, s in vals:
        while n >= v:
            out, n = out + s, n - v
    return out


def html_to_text(page):
    body = re.split(r"(?i)</table>", page, maxsplit=1)[-1]  # drop the navigation header
    body = re.sub(r"(?is)<(script|style).*?</\1>", "", body)
    body = re.sub(r"(?is)<head.*?</head>", "", body)
    body = re.sub(r"(?i)<br\s*/?>[ \t]*\r?\n?", "\n", body)
    body = re.sub(r"(?i)</?(p|blockquote|h\d|div|tr|table)[^>]*>", "\n", body)
    body = re.sub(r"(?i)<a name=speech\d+><b>(.*?)</b></a>", r"\n\1\n", body)
    body = re.sub(r"<[^>]+>", "", body)
    text = html.unescape(body)
    lines = [ln.strip() for ln in text.splitlines()]
    out, blank = [], False
    for ln in lines:
        if not ln:
            if not blank and out:
                out.append("")
            blank = True
        else:
            out.append(ln)
            blank = False
    return "\n".join(out).strip() + "\n"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="data/works")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    index = get(f"{BASE}/index.html")
    plays = sorted(set(re.findall(r'href="([a-z0-9_]+)/index\.html"', index)))
    manifest = []
    for slug in plays:
        page = get(f"{BASE}/{slug}/full.html")
        title = re.search(r'class="play"[^>]*>([^<\n]+)', page).group(1).strip()
        text = html_to_text(page)
        with open(os.path.join(a.out, f"{slug}.txt"), "w") as fh:
            fh.write(title + "\n\n" + text)
        manifest.append((slug, title, "play"))
        print(f"{slug:18s} {title}", file=sys.stderr)
    for slug, title in POEMS:
        if slug == "sonnets":
            parts = []
            for i in range(1, 155):
                page = get(f"{BASE}/Poetry/sonnet.{to_roman(i)}.html")
                parts.append(html_to_text(page))
            text = "\n".join(parts)
        else:
            text = html_to_text(get(f"{BASE}/Poetry/{POEM_FILES[slug]}.html"))
        with open(os.path.join(a.out, f"{slug}.txt"), "w") as fh:
            fh.write(title + "\n\n" + text)
        manifest.append((slug, title, "poem"))
        print(f"{slug:18s} {title}", file=sys.stderr)
    with open(os.path.join(a.out, "MANIFEST.tsv"), "w") as fh:
        fh.write("slug\ttitle\tkind\n")
        for row in manifest:
            fh.write("\t".join(row) + "\n")
    print(f"{len(manifest)} works written to {a.out}", file=sys.stderr)


if __name__ == "__main__":
    main()
