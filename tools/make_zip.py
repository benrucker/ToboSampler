"""Builds the release ZIP of TOBO SAMPLER for installing by hand.
usage: make_zip.py <version> [out folder]
The ZIP mirrors REAPER's resource folder, so both folders are copied into it as they are:
  Effects/ToboSampler/ToboSampler.jsfx, Effects/ToboSampler/gfx/*.png, Effects/ToboSampler/LICENSE_Saike_filters.txt
  Scripts/ToboSampler/ToboSampler_video_sync.lua, ToboSampler_render_video.lua, ToboSampler_sync_at_startup.lua
  README.md, README_ja.md, LICENSE, LICENSE_Saike_filters.txt"""
import os, sys, zipfile
VERSION = sys.argv[1]
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, ".."))
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, "dist")
os.makedirs(OUT, exist_ok=True)
SCRIPTS = ["ToboSampler_video_sync.lua", "ToboSampler_render_video.lua", "ToboSampler_sync_at_startup.lua"]
LICENSE = os.path.join(ROOT, "LICENSE")
if not os.path.exists(LICENSE): sys.exit("LICENSE is missing (the AGPL-3.0 text, as in the original repository)")
path = os.path.join(OUT, f"ToboSampler-{VERSION}.zip")
with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
    z.write(os.path.join(ROOT, "ToboSampler.jsfx"), "Effects/ToboSampler/ToboSampler.jsfx")
    for f in sorted(os.listdir(os.path.join(ROOT, "gfx"))):
        if f.endswith(".png"): z.write(os.path.join(ROOT, "gfx", f), "Effects/ToboSampler/gfx/" + f)
    z.write(os.path.join(ROOT, "LICENSE_Saike_filters.txt"), "Effects/ToboSampler/LICENSE_Saike_filters.txt")
    for f in SCRIPTS: z.write(os.path.join(ROOT, f), "Scripts/ToboSampler/" + f)
    for f in ("README.md", "README_ja.md", "LICENSE", "LICENSE_Saike_filters.txt"): z.write(os.path.join(ROOT, f), f)
print("wrote", path, len(zipfile.ZipFile(path).namelist()), "files")
