"""Check Basis metadata and local documentation targets from the repo root."""

import json
import re
import subprocess
from pathlib import Path
from urllib.parse import unquote, urlsplit

import yaml


def check(condition, message):
    if not condition:
        raise SystemExit(message)


manifest = json.loads(Path("plugin.json").read_text())
citation = yaml.safe_load(Path("CITATION.cff").read_text())
archive = json.loads(Path(".zenodo.json").read_text())
check(citation["repository-code"] == manifest["sourceUrl"], "Repository URLs differ")
check(citation["title"] == archive["title"], "Software titles differ")
check(citation["keywords"] == archive["keywords"], "Software keywords differ")
check(citation["license"] == manifest["license"] and
      citation["license"].lower() == archive["license"], "Software licenses differ")
creators = []
for author in citation["authors"]:
    creator = {
        "name": f'{author["family-names"]}, {author["given-names"]}',
        "affiliation": author["affiliation"],
    }
    if "orcid" in author:
        creator["orcid"] = author["orcid"].removeprefix("https://orcid.org/")
    creators.append(creator)
check(creators == archive["creators"], "Citation and archive authors differ")

# Check tracked Markdown only. Ignore build products and external destinations.
files = subprocess.check_output(["git", "ls-files", "-z", "*.md"], text=True)
for filename in filter(None, files.split("\0")):
    source = Path(filename)
    content = re.sub(r"^```.*?^```", "", source.read_text(), flags=re.M | re.S)
    for link in re.findall(r'\]\(([^)]+)\)|<img\s+[^>]*src="([^"]+)"', content):
        url = urlsplit(link[0] or link[1])
        if url.scheme or url.netloc:
            continue
        target = source.parent / unquote(url.path) if url.path else source
        check(target.exists(), f"{source}: missing {target}")
        if url.fragment and target.suffix == ".md":
            headings = re.findall(r"^#+ (.+)$", target.read_text(), re.M)
            anchors = {re.sub(r"[^\w -]", "", h.lower()).replace(" ", "-") for h in headings}
            check(unquote(url.fragment) in anchors, f"{source}: missing {target}#{url.fragment}")
