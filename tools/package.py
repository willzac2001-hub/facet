#!/usr/bin/env python3
"""Makes the files of a release: version.txt, the package the in-app updater reads, and a zip for people.
   python tools/package.py path/to/facet[.exe] dist"""
import hashlib, pathlib, sys, zipfile
root = pathlib.Path(__file__).resolve().parent.parent
exe, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)
system = "windows" if exe.suffix == ".exe" else "linux"
files = {exe.name: exe}
for name in ["CMakeLists.txt", "README.md", "CHANGELOG.md", "VERSION", "update-facet.bat"]: files[name] = root / name
for d in ["src", "demos", "shaders", "projects", "tools", "third_party"]:
    for f in sorted((root / d).rglob("*")):
        rel = f.relative_to(root).as_posix()
        if f.is_file() and "/history/" not in rel and not rel.endswith("autosave.facet") and "__pycache__" not in rel: files[rel] = f
version = (root / "VERSION").read_text().strip()
pkg = bytearray(b"facetpkg 1\n")
with zipfile.ZipFile(out / f"facet-{system}.zip", "w", zipfile.ZIP_DEFLATED) as z:
    for name, f in files.items():
        data = f.read_bytes()
        pkg += f"{len(data)} {hashlib.sha256(data).hexdigest()} {name}\n".encode() + data
        z.write(f, "facet/" + name)
pkg += b"end\n"
(out / f"facet-{system}.pkg").write_bytes(pkg)
notes = []; inside = False
for line in (root / "CHANGELOG.md").read_text(encoding="utf-8").splitlines(): # this version's bullet points
    if line.startswith("## "): inside = line[3:].strip() == version
    elif inside and line.startswith("- "): notes.append(line[2:].strip())
(out / "version.txt").write_text(f"version {version}\nsha256 facet-{system}.pkg {hashlib.sha256(pkg).hexdigest()}\n" + "".join(f"note {n if len(n) <= 42 else n[:40].rsplit(' ', 1)[0].rstrip(',:') + '...'}\n" for n in notes[:4]), newline="\n") # short: menus in older versions have little room
(out / "update-facet.bat").write_bytes((root / "update-facet.bat").read_bytes())
(out / "notes.md").write_text("".join(f"- {n}\n" for n in notes) + f"\nDownload **facet-{system}.zip**, unzip it and run `{exe.name}`. If you already have Facet, use the Update button in the editor.\n", newline="\n")
print(version, len(files), "files,", len(pkg) // 1024, "KB")
