"""Writes the ReaPack index (index.xml) for TOBO SAMPLER.
usage: make_index.py <version> <base URL of the release files> [out file] [repository folder]
  base URL: where the files of the package folder are served, e.g.
    https://github.com/tobokegao/ToboSampler/raw/<tag>/ToboSampler
  (a file:/// URL for local tests)
One package (type effect) in the category "Instruments": the JSFX, its pictures (gfx/, next to the JSFX) and the two
scripts (shown in the Action List). Hand-written index (the index format of ReaPack, version 1); reapack-index is not
needed."""
import os, sys, datetime, urllib.parse
from xml.sax.saxutils import escape

VERSION = sys.argv[1]
BASE = sys.argv[2].rstrip("/")
OUT = sys.argv[3] if len(sys.argv) > 3 else "index.xml"
ROOT = sys.argv[4] if len(sys.argv) > 4 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
PKG = os.path.join(ROOT)

def url(rel): return BASE + "/" + urllib.parse.quote(rel.replace(os.sep, "/"))

files = [("ToboSampler.jsfx", "effect", None)]
for f in sorted(os.listdir(os.path.join(PKG, "gfx"))):
    if f.endswith(".png"): files.append(("gfx/" + f, "effect", None))
files.append(("LICENSE_Saike_filters.txt", "effect", None))   # (the filters' license travels with the JSFX)
files += [("ToboSampler_video_sync.lua", "script", "main"), ("ToboSampler_render_video.lua", "script", "main"),
          ("ToboSampler_sync_at_startup.lua", "script", "main")]
for rel, _, _ in files:
    if not os.path.exists(os.path.join(PKG, rel)): sys.exit("missing: " + rel)

now = datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
src = []
for rel, typ, main in files:
    attrs = f'file="{escape(rel)}" type="{typ}"' + (f' main="{main}"' if main else "")
    src.append(f'        <source {attrs}>{escape(url(rel))}</source>')
xml = f'''<?xml version="1.0" encoding="utf-8"?>
<index version="1" name="ToboSampler">
  <category name="Instruments">
    <reapack name="ToboSampler.jsfx" type="effect" desc="TOBO SAMPLER">
      <metadata>
        <description><![CDATA[{{\\rtf1\\ansi A sampler for YTPMV and oto-MAD videos with video sync (based on OtoSampler by tempma1n)\\par}}]]></description>
        <link rel="website">https://github.com/tobokegao/ToboSampler</link>
      </metadata>
      <version name="{escape(VERSION)}" author="Tobokegao" time="{now}">
{chr(10).join(src)}
      </version>
    </reapack>
  </category>
</index>
'''
open(OUT, "w", encoding="utf-8", newline="\n").write(xml)
print(f"wrote {OUT}: {len(files)} files")
