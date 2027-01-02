"""Serialize packaging and commit a revision only after a validated package exists."""
import fcntl
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parent.parent
CONTENT_ID = "IV0000-PLYR00001_00-PLAYARRINSTALLER"


def fingerprint(root=ROOT):
    digest = hashlib.sha256()
    files = [root / name for name in ("Makefile", "Dockerfile", "LICENSE", "THIRD_PARTY.md")]
    for directory in ("src", "assets", "scripts", "third_party"):
        files.extend(p for p in (root / directory).rglob("*")
                     if p.is_file() and "__pycache__" not in p.parts and not p.name.endswith(".tmp"))
    for path in sorted(files):
        digest.update(str(path.relative_to(root)).encode() + b"\0" + path.read_bytes() + b"\0")
    return digest.hexdigest()


def next_revision(state, input_hash):
    if state["input_hash"] == input_hash:
        return state["revision"]
    # Migrate the last sequential build to PS4 major/minor numbering.
    revision = 5001 if state["revision"] == 51 else max(2, state["revision"] + 1)
    if revision > 9999:
        raise ValueError("PS4 APP_VER exceeds 99.99")
    return revision


def release_name(revision):
    return f"r{revision // 100}.{revision % 100}" if revision >= 5001 else f"r{revision}"


def atomic_json(path, data):
    temporary = path.with_suffix(path.suffix + ".tmp")
    temporary.write_text(json.dumps(data, indent=2) + "\n")
    os.replace(temporary, path)


def main():
    os.chdir(ROOT)
    # Kept outside build/ so cleaning cannot invalidate a held packaging lock.
    with open(ROOT / ".package.lock", "w") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        state_path = ROOT / "revision.json"
        state = json.loads(state_path.read_text())
        input_hash = fingerprint()
        revision = next_revision(state, input_hash)
        version = release_name(revision)
        output = ROOT / "dist" / f"PS4Game_installer-{version}.pkg"
        tool = Path(os.environ["OO_PS4_TOOLCHAIN"]) / "bin/linux/PkgTool.Core"
        branded_url = ""
        if "--branded-url" in sys.argv:
            idx = sys.argv.index("--branded-url")
            if idx + 1 >= len(sys.argv):
                raise SystemExit("--branded-url requires a URL argument")
            branded_url = sys.argv[idx + 1].strip()
        if branded_url:
            # Build branded variant using the already-built revision without changing revision.json.
            revision = state["revision"]
            version = state.get("version") or release_name(revision)
            b_output = ROOT / "dist" / f"PS4Game_installer-{version}_branded.pkg"
            for obj in ("build/ps4/loader.o", "build/ps4/settings.o", "build/ps4/account.o", "build/ps4/app.o"):
                p = ROOT / obj
                if p.exists():
                    p.unlink()
            try:
                subprocess.run([
                    "make", "--no-print-directory", "-j4", "package-internal",
                    f"REVISION={revision}", f"DEFAULT_SERVER_URL={branded_url}"
                ], check=True)
                b_output.parent.mkdir(exist_ok=True)
                staged = b_output.with_suffix(".pkg.tmp")
                shutil.copyfile(ROOT / "build/package" / (CONTENT_ID + ".pkg"), staged)
                os.replace(staged, b_output)
                atomic_json(b_output.with_suffix(".json"), {
                    "revision": revision, "input_hash": state["input_hash"],
                    "version": version, "app_ver": f"{revision // 100:02d}.{revision % 100:02d}",
                    "branded": True, "default_server_url": branded_url,
                    "sha256": hashlib.sha256(b_output.read_bytes()).hexdigest(),
                    "title_id": "PLYR00001", "hardware_tested": False
                })
                print(f"Built branded {b_output.relative_to(ROOT)}")
            finally:
                for obj in ("build/ps4/loader.o", "build/ps4/settings.o", "build/ps4/account.o", "build/ps4/app.o"):
                    p = ROOT / obj
                    if p.exists():
                        p.unlink()
            return
        if "--validate" in sys.argv:
            if state["input_hash"] != input_hash or not output.exists():
                raise SystemExit("Build the current sources with make first")
            subprocess.run([str(tool), "pkg_validate", str(output)], check=True)
            return
        if state["input_hash"] == input_hash and output.exists():
            print(f"Up to date: {output.relative_to(ROOT)}")
            return
        generated = ROOT / "build/generated/revision.hpp"
        generated.parent.mkdir(parents=True, exist_ok=True)
        header = f'#pragma once\n#define PSGI_REVISION {revision}\n#define PSGI_VERSION "{version}"\n'
        if not generated.exists() or generated.read_text() != header:
            generated.write_text(header)
        subprocess.run(["make", "--no-print-directory", "-j4", "package-internal", f"REVISION={revision}"], check=True)
        if fingerprint() != input_hash:
            raise SystemExit("Build inputs changed during packaging; retry make (revision was not consumed)")
        output.parent.mkdir(exist_ok=True)
        staged = output.with_suffix(".pkg.tmp")
        shutil.copyfile(ROOT / "build/package" / (CONTENT_ID + ".pkg"), staged)
        os.replace(staged, output)
        # Export Playarr.self + SHA-256 checksum for Store-Loader-style hot self-updates.
        self_src = ROOT / "build/pkg/Playarr.self"
        if self_src.exists():
            self_dst = ROOT / "dist/Playarr.self"
            shutil.copyfile(self_src, self_dst)
            self_sha = hashlib.sha256(self_dst.read_bytes()).hexdigest()
            (ROOT / "dist/Playarr.self.sha256").write_text(f"{self_sha}  Playarr.self\n")
        atomic_json(output.with_suffix(".json"), {"revision": revision, "input_hash": input_hash,
                    "version": version, "app_ver": f"{revision // 100:02d}.{revision % 100:02d}",
                    "sha256": hashlib.sha256(output.read_bytes()).hexdigest(),
                    "title_id": "PLYR00001", "hardware_tested": False})
        atomic_json(state_path, {"revision": revision, "version": version, "input_hash": input_hash})
        print(f"Built {output.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
