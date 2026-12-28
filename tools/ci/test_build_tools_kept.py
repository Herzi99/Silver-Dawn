# The game builder keeps its compiler between builds (--tools-dir,
# tools/gamebuilder/build_game.py): unpacked once into zig-<version>/ with a
# mark of its archive's SHA-256, used again while the mark is that of the
# pinned archive, and the folders of other versions removed when a new one is
# unpacked. A stand-in archive (a file:// address) takes the place of Zig's.
import hashlib
import io
import os
import platform
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

TOOLS = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(TOOLS, "gamebuilder"))
import build_game  # noqa: E402


class Said:
    """What the builder says, kept to be looked at."""

    def __init__(self) -> None:
        self.lines = []

    def say(self, text: str = "", error: bool = False) -> None:
        self.lines.append(text)


class KeptCompilerTest(unittest.TestCase):
    def setUp(self) -> None:
        self.dir = Path(tempfile.mkdtemp(prefix="sd-kept-test-"))
        self.said = Said()
        self.saved = (build_game.OUT, build_game.ZIG_WHEELS, build_game.ZIG_VERSION)
        build_game.OUT = self.said
        self.use_archive(b"first")

    def tearDown(self) -> None:
        build_game.OUT, build_game.ZIG_WHEELS, build_game.ZIG_VERSION = self.saved
        import shutil
        shutil.rmtree(self.dir, ignore_errors=True)

    def use_archive(self, contents: bytes, version: str = "0.16.0") -> None:
        """A stand-in for Zig's archive: ziglang/zig with `contents`."""
        data = io.BytesIO()
        with zipfile.ZipFile(data, "w") as archive:
            archive.writestr("ziglang/zig.exe" if build_game.WINDOWS else "ziglang/zig", contents)
            archive.writestr("ziglang-0.16.0.dist-info/METADATA", "left out")
        path = self.dir / f"zig-{version}-{contents.decode()}.whl"
        path.write_bytes(data.getvalue())
        sha256 = hashlib.sha256(data.getvalue()).hexdigest()
        build_game.ZIG_VERSION = version
        build_game.ZIG_WHEELS = {(platform.system(), platform.machine()): (path.as_uri(), sha256)}
        self.sha256 = sha256

    def get(self) -> Path:
        temp = self.dir / "temp"
        temp.mkdir(exist_ok=True)
        self.said.lines.clear()
        compiler, env = build_game.get_zig(temp, self.dir / "tools")
        self.assertTrue(env["ZIG_GLOBAL_CACHE_DIR"].startswith(str(self.dir / "tools")))
        self.assertTrue(env["ZIG_LOCAL_CACHE_DIR"].startswith(str(temp)))
        return Path(compiler[0])

    def downloaded(self) -> bool:
        return any(line.strip().startswith("file:") for line in self.said.lines)

    def test_a_second_build_downloads_nothing(self) -> None:
        zig = self.get()
        self.assertTrue(self.downloaded())
        self.assertEqual(zig.read_bytes(), b"first")
        folder = self.dir / "tools" / "zig-0.16.0"
        self.assertEqual((folder / build_game.ZIG_MARK).read_text().strip(), self.sha256)
        self.assertEqual(self.get(), zig)
        self.assertFalse(self.downloaded())
        self.assertTrue(any("nothing downloaded" in line for line in self.said.lines))
        # Nothing else of the archive, nothing half-unpacked.
        self.assertEqual(sorted(p.name for p in (self.dir / "tools").iterdir()), ["zig-0.16.0"])

    def test_another_archive_is_downloaded_again(self) -> None:
        self.get()
        self.use_archive(b"other")  # The same version, another archive pinned.
        self.assertEqual(self.get().read_bytes(), b"other")
        self.assertTrue(self.downloaded())

    def test_a_folder_without_its_mark_is_not_used(self) -> None:
        zig = self.get()
        (zig.parent.parent / build_game.ZIG_MARK).unlink()
        self.get()
        self.assertTrue(self.downloaded())

    def test_a_new_version_removes_the_old(self) -> None:
        self.get()
        self.use_archive(b"newer", version="0.17.0")
        self.assertEqual(self.get().read_bytes(), b"newer")
        self.assertEqual(sorted(p.name for p in (self.dir / "tools").iterdir()), ["zig-0.17.0"])

    def test_a_wrong_download_keeps_nothing(self) -> None:
        url, _ = next(iter(build_game.ZIG_WHEELS.values()))
        build_game.ZIG_WHEELS = {(platform.system(), platform.machine()): (url, "0" * 64)}
        with self.assertRaises(build_game.BuildError):
            self.get()
        tools = self.dir / "tools"
        self.assertEqual(list(tools.iterdir()) if tools.exists() else [], [])

    def test_without_a_tools_folder_it_goes_with_the_build(self) -> None:
        temp = self.dir / "temp"
        temp.mkdir()
        compiler, env = build_game.get_zig(temp)
        self.assertTrue(Path(compiler[0]).is_relative_to(temp))
        self.assertTrue(env["ZIG_GLOBAL_CACHE_DIR"].startswith(str(temp)))
        self.assertFalse((self.dir / "tools").exists())


if __name__ == "__main__":
    unittest.main()
