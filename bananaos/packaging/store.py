"""Pack just the install tree. The Store creates the Apps entry itself."""
import hashlib
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

app = Path("build/universal/store/apps/cmp")
version = (app / "VERSION").read_text().strip()
assert version == Path("packaging/VERSION").read_text().strip()
for name in ("launch.sh", "cmp", "lib/ld-linux-aarch64.so.1", "assets/icon.png",
             "assets/pulse.png", "assets/wordmark.png", "licenses/sources.tsv"):
    assert (app / name).is_file(), name
out = Path(f"build/CMP-BananaOS-{version}-aarch64.zip")
with ZipFile(out, "w", ZIP_DEFLATED, compresslevel=6) as z:
    for file in sorted(app.rglob("*")):
        assert not file.is_symlink(), file
        if file.is_file() and not file.name.startswith("."):
            z.write(file, file.relative_to(app.parent))
with out.open("rb") as f:
    digest = hashlib.file_digest(f, "sha256").hexdigest()
out.with_suffix(".zip.sha256").write_text(f"{digest}  {out.name}\n")
print(out, digest)
