import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(__file__))
import check_no_game_data as check  # noqa: E402


def fake_header() -> bytes:
    """A made-up header with the two checksums a cartridge header carries."""
    head = bytearray(0x160)
    head[0:12] = b"NOT A GAME  "
    head[0x15C:0x15E] = check.NDS_LOGO_CRC.to_bytes(2, "little")
    head[0x15E:0x160] = check.crc16(bytes(head[:0x15E])).to_bytes(2, "little")
    return bytes(head)


class CheckTest(unittest.TestCase):
    def test_a_rom_is_found_under_any_name(self):
        self.assertIn("ROM", check.why_refused("docs/notes.txt", 0x160, fake_header()))
        broken = bytearray(fake_header())
        broken[0] ^= 1
        self.assertIsNone(check.why_refused("docs/notes.txt", 0x160, bytes(broken)))

    def test_game_files_are_refused_by_their_ending_or_name(self):
        for path in ["a/Mod.xdelta", "BO5P.SAV", "x/bright-dawn-game.dll", "x/silver-dawn-game.so", "m/hero.nsbmd", "arm9.bin",
                     "o/overlay9_0012.bin"]:
            self.assertIsNotNone(check.why_refused(path, 10, b""), path)

    def test_dump_folders_are_refused_outside_the_sources(self):
        self.assertIsNotNone(check.why_refused("textures/hero.png", 10, b""))
        self.assertIsNotNone(check.why_refused("packs/models/hero.obj", 10, b""))
        self.assertIsNone(check.why_refused("src/render/textures/sampler.cpp", 10, b""))

    def test_large_files_are_refused_unless_listed(self):
        self.assertIsNotNone(check.why_refused("docs/big.png", check.SIZE_LIMIT + 1, b""))
        self.assertIsNone(check.why_refused("src/app/hardware_shaders.h", check.SIZE_LIMIT + 1, b""))
        self.assertIsNone(check.why_refused("src/app/main.cpp", 1000, b"#include"))


if __name__ == "__main__":
    unittest.main()
