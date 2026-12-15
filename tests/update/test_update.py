#!/usr/bin/env python3
"""Update checker checks (src/platform/updater.h). No game data, no network:
GitHub is played by a local HTTP server.

    python3 tests/update/test_update.py [BUILD_DIR]

1. templar-update-test: versions, release JSON, SHA-256, zips (made here with
   Python's zipfile, including unsafe ones that must be refused), the file
   swap and its undo, downloads through redirects (libcurl, and the curl
   program on Linux/macOS).
2. The real program, copied into a fake release folder: --check-update and
   --update against a fake "latest release" (a newer version whose files are
   this same build plus a marker), a damaged download that must leave the
   folder alone, and (Linux) the AppImage kind.
"""

import hashlib
import http.server
import io
import json
import os
import platform
import shutil
import subprocess
import sys
import tarfile
import tempfile
import threading
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WINDOWS = os.name == "nt"
EXE = ".exe" if WINDOWS else ""
failures = 0


def check(cond, what):
    global failures
    if cond:
        print(f"  ok   {what}")
    else:
        failures += 1
        print(f"  FAIL {what}")


def run(args, env=None, timeout=120):
    e = dict(os.environ)
    e.pop("RECOMPLAUNCHER", None)
    if env:
        e.update(env)
    p = subprocess.run([str(a) for a in args], capture_output=True, text=True, env=e, timeout=timeout)
    return p.returncode, p.stdout + p.stderr


class Server:
    """Serves a folder, plus /redirect/NAME (302 to /NAME) and /latest (the JSON set on it)."""

    def __init__(self, folder):
        self.folder = folder
        self.latest = b"{}"
        outer = self

        class Handler(http.server.SimpleHTTPRequestHandler):
            def __init__(self, *a, **kw):
                super().__init__(*a, directory=str(outer.folder), **kw)

            def log_message(self, *a):
                pass

            def do_GET(self):
                if self.path.startswith("/redirect/"):
                    self.send_response(302)
                    self.send_header("Location", "/" + self.path[len("/redirect/"):])
                    self.end_headers()
                    return
                if self.path == "/latest":
                    if "Templar-No-Misgivings/" not in self.headers.get("User-Agent", ""):
                        self.send_error(403, "no user agent")
                        return
                    body = outer.latest
                    self.send_response(200)
                    self.send_header("Content-Type", "application/json")
                    self.send_header("Content-Length", str(len(body)))
                    self.end_headers()
                    self.wfile.write(body)
                    return
                if self.path == "/ratelimit":
                    body = b'{"message":"API rate limit exceeded"}'
                    self.send_response(403)
                    self.send_header("Content-Length", str(len(body)))
                    self.end_headers()
                    self.wfile.write(body)
                    return
                super().do_GET()

        self.httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.url = f"http://127.0.0.1:{self.httpd.server_address[1]}"
        threading.Thread(target=self.httpd.serve_forever, daemon=True).start()

    def stop(self):
        self.httpd.shutdown()


def sha256(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def offline_checks(tool, tmp, server):
    print("templar-update-test")
    code, out = run([tool, "logic"])
    print(out.strip())
    check(code == 0, "versions, release JSON, assets, SHA-256")

    # Zips
    z = tmp / "good.zip"
    big = os.urandom(50000) + b"x" * 200000
    with zipfile.ZipFile(z, "w", zipfile.ZIP_DEFLATED) as f:
        f.writestr("top.txt", "hello")
        f.writestr("sub/dir/big.bin", big)
        info = zipfile.ZipInfo("stored.txt")
        info.compress_type = zipfile.ZIP_STORED
        f.writestr(info, "stored as is")
        info = zipfile.ZipInfo("run.sh")
        info.external_attr = (0o100755 << 16)
        info.create_system = 3
        f.writestr(info, "#!/bin/sh\necho hi\n")
        f.writestr("empty/", "")
        if not WINDOWS:
            info = zipfile.ZipInfo("Link")
            info.external_attr = (0o120777 << 16)
            info.create_system = 3
            f.writestr(info, "sub/dir")
    out_dir = tmp / "unzipped"
    code, out = run([tool, "unzip", z, out_dir])
    check(code == 0, f"unzip a release-style zip ({out.strip()})")
    check((out_dir / "top.txt").read_text() == "hello", "deflated file")
    check((out_dir / "sub/dir/big.bin").read_bytes() == big, "deflated 250 KB file in folders")
    check((out_dir / "stored.txt").read_text() == "stored as is", "stored file")
    check((out_dir / "empty").is_dir(), "empty folder")
    if not WINDOWS:
        check(os.access(out_dir / "run.sh", os.X_OK), "Unix permissions kept (executable)")
        check((out_dir / "Link").is_symlink() and os.readlink(out_dir / "Link") == "sub/dir", "symbolic link kept")

    for name, entry in [("dotdot", "../evil.txt"), ("absolute", "/evil.txt"), ("nested", "a/../../evil.txt")]:
        bad = tmp / f"{name}.zip"
        with zipfile.ZipFile(bad, "w") as f:
            f.writestr(entry, "evil")
        code, out = run([tool, "unzip", bad, tmp / f"bad-{name}"])
        check(code == 1 and not (tmp / "evil.txt").exists(), f"zip entry {entry!r} refused")
    if not WINDOWS:
        bad = tmp / "badlink.zip"
        with zipfile.ZipFile(bad, "w") as f:
            info = zipfile.ZipInfo("l")
            info.external_attr = (0o120777 << 16)
            info.create_system = 3
            f.writestr(info, "../../etc")
        code, out = run([tool, "unzip", bad, tmp / "bad-link"])
        check(code == 1, "link pointing out of the folder refused")
    damaged = tmp / "damaged.zip"
    data = bytearray(z.read_bytes())
    data[200] ^= 0xFF
    damaged.write_bytes(bytes(data))
    code, out = run([tool, "unzip", damaged, tmp / "damaged"])
    check(code == 1, f"damaged zip refused ({out.strip()})")

    # SHA-256 of a file
    code, out = run([tool, "sha256", z])
    check(out.strip() == sha256(z), "SHA-256 of a file matches hashlib")

    # The swap
    def make(folder, files):
        for rel, text in files.items():
            p = folder / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(text)

    root = tmp / "install"
    make(root, {"templar": "old program", "lib/a.so": "old lib", "lib/gone.so": "old only",
                "keep.txt": "player's", "data/saves/s1": "save"})
    staged = tmp / "staged"
    make(staged, {"templar": "new program", "lib/a.so": "new lib", "new.txt": "new file"})
    code, out = run([tool, "swap", staged, root])
    check(code == 0, f"swap ({out.strip()})")
    check((root / "templar").read_text() == "new program", "program replaced")
    check((root / "lib/a.so").read_text() == "new lib", "library folder replaced")
    check((root / "new.txt").read_text() == "new file", "new file added")
    check((root / "keep.txt").read_text() == "player's" and (root / "data/saves/s1").read_text() == "save",
          "files the release doesn't have are left alone (data, saves)")
    check((root / "templar.old").read_text() == "old program", "old program kept as templar.old")
    check((root / ".templar-update-old.txt").exists(), "old files listed for the next start")
    code, out = run([tool, "cleanup", root])
    check(out.strip() == "left 0" and not (root / "templar.old").exists() and not (root / "lib.old").exists()
          and not (root / ".templar-update-old.txt").exists(), "next start deletes the .old files")
    check((root / "keep.txt").exists() and (root / "data/saves/s1").exists(), "cleanup leaves the rest")

    root2 = tmp / "install2"
    make(root2, {"templar": "old program", "lib/a.so": "old lib", "keep.txt": "player's"})
    staged2 = tmp / "staged2"
    make(staged2, {"templar": "new program", "lib/a.so": "new lib", "new.txt": "new file"})
    code, out = run([tool, "swap-back", staged2, root2])
    check(code == 0 and (root2 / "templar").read_text() == "old program" and
          (root2 / "lib/a.so").read_text() == "old lib" and not (root2 / "new.txt").exists() and
          not (root2 / "templar.old").exists(), "a swap can be undone (new version won't start)")

    # Downloads
    payload = server.folder / "payload.bin"
    payload.write_bytes(os.urandom(300000))
    dl = tmp / "dl.bin"
    code, out = run([tool, "download", f"{server.url}/redirect/payload.bin", dl])
    check(code == 0 and dl.exists() and sha256(dl) == sha256(payload), f"download through a redirect ({out.strip()})")
    code, out = run([tool, "download", f"{server.url}/missing.bin", tmp / "missing.bin"])
    check(code == 1 and "status 404" in out and not (tmp / "missing.bin").exists(), f"404 fails cleanly ({out.strip()})")
    if not WINDOWS and shutil.which("curl"):
        dl2 = tmp / "dl2.bin"
        code, out = run([tool, "download", f"{server.url}/redirect/payload.bin", dl2], env={"TEMPLAR_HTTP_NO_LIBCURL": "1"})
        check(code == 0 and sha256(dl2) == sha256(payload), f"download with the curl program ({out.strip()})")


def release_json(server, version, assets, prerelease=False):
    return json.dumps({
        "tag_name": f"v{version}", "name": f"v{version}", "draft": False, "prerelease": prerelease,
        "html_url": f"{server.url}/page",
        "assets": [{"name": n, "size": s, "digest": d, "browser_download_url": f"{server.url}/redirect/{n}"}
                   for n, s, d in assets],
    }).encode()


def program_checks(exe, tmp, server):
    print("templar --check-update / --update")
    served = tmp / "served"
    system = platform.system()
    if system == "Darwin":
        print("  (macOS: the build isn't a Templar.app; the program checks run on Windows and Linux)")
        return
    kind_suffix = "windows-x64.zip" if WINDOWS else "linux-x64.tar.xz"
    version_line = run([exe, "--version"])[1].strip()
    current = version_line.split()[1]

    def fake_install(name):
        d = tmp / name
        d.mkdir()
        shutil.copy2(exe, d / exe.name)
        for extra in ["ultima8.dat"]:
            if (exe.parent / extra).exists():
                shutil.copy2(exe.parent / extra, d / extra)
        if WINDOWS:
            # The program's DLLs, when the build folder has them (MSVC); MSYS2's are on PATH.
            for dll in exe.parent.glob("*.dll"):
                shutil.copy2(dll, d / dll.name)
        shutil.copy2(ROOT / "recomplauncher.json", d / "recomplauncher.json")
        return d

    def fake_release(version):
        name = f"Templar-No-Misgivings-v{version}-{kind_suffix}"
        path = served / name
        if WINDOWS:
            with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
                z.write(exe, exe.name)
                z.writestr("NEW-MARKER.txt", version)
                z.write(ROOT / "recomplauncher.json", "recomplauncher.json")
        else:
            with tarfile.open(path, "w:xz") as t:
                t.add(exe, exe.name)
                data = version.encode()
                info = tarfile.TarInfo("NEW-MARKER.txt")
                info.size = len(data)
                t.addfile(info, io.BytesIO(data))
                t.add(ROOT / "recomplauncher.json", "recomplauncher.json")
        return name, path

    env = {"TEMPLAR_UPDATE_URL": f"{server.url}/latest"}
    name, path = fake_release("999.0")
    install = fake_install("release-folder")
    prog = install / exe.name

    server.latest = release_json(server, current, [(name, path.stat().st_size, None)])
    code, out = run([prog, "--check-update"], env)
    check(code == 0 and "up to date" in out, f"same version: up to date ({out.strip()})")

    server.latest = release_json(server, "999.0", [(name, path.stat().st_size, None)], prerelease=True)
    code, out = run([prog, "--check-update"], env)
    check("update available" not in out, f"a pre-release isn't offered ({out.strip()})")

    code, out = run([prog, "--check-update"], {"TEMPLAR_UPDATE_URL": f"{server.url}/ratelimit"})
    check(code == 1 and "limit" in out, f"GitHub's rate limit is reported ({out.strip()})")

    # A damaged download: refused, nothing changed.
    server.latest = release_json(server, "999.0", [(name, path.stat().st_size, "sha256:" + "0" * 64)])
    code, out = run([prog, "--update"], env)
    check(code == 1 and "damaged" in out and not (install / "NEW-MARKER.txt").exists() and
          not (install / ".templar-update").exists(), f"damaged download refused, folder untouched ({out.strip()})")

    server.latest = release_json(server, "999.0", [(name, path.stat().st_size, "sha256:" + sha256(path))])
    code, out = run([prog, "--check-update"], env)
    expected_kind = "windows-zip" if WINDOWS else "linux-tar"
    check(code == 0 and "update available: 999.0" in out and f"install: {expected_kind}" in out,
          f"newer release found ({out.strip()})")

    build_copy = run([exe, "--check-update"], env)[1]
    check("install: none" in build_copy, "a build folder (no recomplauncher.json) isn't replaced, only pointed at the page")

    code, out = run([prog, "--update"], env)
    check(code == 0 and "updated to 999.0" in out, f"--update ({out.strip()})")
    check((install / "NEW-MARKER.txt").read_text() == "999.0", "the new release's files are in place")
    check((install / (exe.name + ".old")).exists(), "the old program was kept beside it (deleted at the next start)")
    check(not (install / ".templar-update").exists(), "the download folder is gone")
    code, out = run([prog, "--version"])
    check(code == 0 and out.startswith("templar "), "the new program starts")

    # An install folder that can't be written: the page instead.
    if not WINDOWS and os.geteuid() != 0:
        ro = fake_install("read-only")
        os.chmod(ro, 0o555)
        code, out = run([ro / exe.name, "--update"], env)
        os.chmod(ro, 0o755)
        check(code == 1 and "can't update itself" in out, f"read-only folder: pointed at the page ({out.strip()})")

    # AppImage: the file itself is replaced.
    if system == "Linux":
        app_dir = tmp / "appimage"
        app_dir.mkdir()
        app = app_dir / "Templar.AppImage"
        app.write_text("#!/bin/sh\necho old\n")
        app.chmod(0o755)
        new_name = "Templar-No-Misgivings-v999.0-linux-x86_64.AppImage"
        new_app = served / new_name
        new_app.write_text("#!/bin/sh\necho new\n")
        server.latest = release_json(server, "999.0", [(new_name, new_app.stat().st_size, "sha256:" + sha256(new_app))])
        code, out = run([exe, "--update"], dict(env, APPIMAGE=str(app)))
        check(code == 0 and app.read_text() == new_app.read_text() and os.access(app, os.X_OK) and
              (app_dir / "Templar.AppImage.old").exists(), f"AppImage replaced in place ({out.strip()})")


def main():
    build = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "build"
    tool = build / f"templar-update-test{EXE}"
    exe = build / f"templar{EXE}"
    if not tool.exists():
        print(f"{tool} not built")
        return 1
    with tempfile.TemporaryDirectory() as t:
        tmp = Path(t)
        (tmp / "served").mkdir()
        server = Server(tmp / "served")
        try:
            (tmp / "offline").mkdir()
            offline_checks(tool, tmp / "offline", server)
            if exe.exists():
                program_checks(exe, tmp, server)
            else:
                print(f"{exe} not built: program checks skipped")
        finally:
            server.stop()
    print("update: " + ("FAILED" if failures else "ok"))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
