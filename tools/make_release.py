#!/usr/bin/env python3
"""Build the KernelSU module zip: module.prop at the zip root, as required by
KernelSU/Magisk module installers."""
import os
import sys
import zipfile

version = sys.argv[1] if len(sys.argv) > 1 else "1.0"
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
mod = os.path.join(root, "module")
out_dir = os.path.join(root, "dist")
os.makedirs(out_dir, exist_ok=True)
out = os.path.join(out_dir, f"infinix-hda-speaker-v{version}.zip")

files = ["module.prop", "post-fs-data.sh", "service.sh", "hdapoke"]
for f in files:
    if not os.path.isfile(os.path.join(mod, f)):
        sys.exit(f"missing module/{f} - run make first")

with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    for f in files:
        src = os.path.join(mod, f)
        info = zipfile.ZipInfo(f)
        info.external_attr = (0o755 if f != "module.prop" else 0o644) << 16
        with open(src, "rb") as fh:
            z.writestr(info, fh.read())

print(out)
