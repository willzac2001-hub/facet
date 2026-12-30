#!/usr/bin/env python3
"""Makes the files of a release: version.txt, the package the in-app updater reads, and a zip for people.
   python tools/package.py path/to/facet[.exe] dist"""
import hashlib, pathlib, sys, zipfile
root = pathlib.Path(__file__).resolve().parent.parent
exe, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)
system = "windows" if exe.suffix == ".exe" else "linux"
game = sys.argv[3] if len(sys.argv) > 3 else "" # a game gets only what it needs to run, and its own version and notes
name_, home = (game, root / "games" / game) if game else ("facet", root)
files = {exe.name: exe}
if game:
    for name in ["README.md", "CHANGELOG.md", "VERSION"]: files[name] = home / name
    files["licence-glfw.txt"] = root / "third_party/glfw/LICENSE.md"
for name in [] if game else ["CMakeLists.txt", "README.md", "CHANGELOG.md", "VERSION", "update-facet.bat"]: files[name] = root / name
for d in ["shaders"] if game else ["src", "demos", "games", "shaders", "projects", "tools", "third_party"]:
    for f in sorted((root / d).rglob("*")):
        rel = f.relative_to(root).as_posix()
        if f.is_file() and "/history/" not in rel and not rel.endswith("autosave.facet") and "__pycache__" not in rel: files[rel] = f
version = (home / "VERSION").read_text().strip()
pkg = bytearray(b"facetpkg 1\n")
with zipfile.ZipFile(out / f"{name_}-{system}.zip", "w", zipfile.ZIP_DEFLATED) as z:
    for name, f in files.items():
        data = f.read_bytes()
        pkg += f"{len(data)} {hashlib.sha256(data).hexdigest()} {name}\n".encode() + data
        z.write(f, (name_.capitalize() if game else "facet") + "/" + name)
pkg += b"end\n"
(out / f"{name_}-{system}.pkg").write_bytes(pkg)
notes = []; inside = False
for line in (home / "CHANGELOG.md").read_text(encoding="utf-8").splitlines(): # this version's bullet points
    if line.startswith("## "): inside = line[3:].strip() == version
    elif inside and line.startswith("- "): notes.append(line[2:].strip())
(out / "version.txt").write_text(f"version {version}\nsha256 {name_}-{system}.pkg {hashlib.sha256(pkg).hexdigest()}\n" + "".join(f"note {n if len(n) <= 42 else n[:40].rsplit(' ', 1)[0].rstrip(',:') + '...'}\n" for n in notes[:4]), newline="\n") # short: menus in older versions have little room
if not game: (out / "update-facet.bat").write_bytes((root / "update-facet.bat").read_bytes())
(out / "notes.md").write_text("".join(f"- {n}\n" for n in notes) + f"\nDownload **{name_}-{system}.zip**, unzip it and run `{exe.name}`. If you already have it, it will offer the update itself.\n", newline="\n")
print(version, len(files), "files,", len(pkg) // 1024, "KB")
