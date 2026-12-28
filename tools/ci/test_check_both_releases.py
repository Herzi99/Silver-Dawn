import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(__file__))
import check_both_releases as check  # noqa: E402


class CheckTest(unittest.TestCase):
    def test_tables_of_both_releases_pass(self):
        text = """
        static constexpr Addresses kEurope{0x02149D2D, kEuropeGame.state, 0x021ED6F8};
        static constexpr Addresses kUsa{0x02149C61, kUsaGame.state, 0x021ED558};
        static constexpr std::uint32_t kTablesEurope = 0x021C44E0, kTablesUsa = 0x021C4340;
        const std::size_t at = release == Release::Europe ? 433656 : 433464;
        """
        self.assertEqual(check.check_text("src/game/x.h", text), [])

    def test_a_table_without_the_american_one_is_refused(self):
        problems = check.check_text("src/game/x.h", "static constexpr Addresses kEurope{0x02149D2D};")
        self.assertEqual(len(problems), 1)
        self.assertIn("no kUsa", problems[0])

    def test_tables_of_other_lengths_or_with_0_are_refused(self):
        self.assertIn("2 addresses", check.check_text("src/game/x.h", "kEurope{0x02149D2D, 0x02149D31};\nkUsa{0x02149C61};")[0])
        self.assertIn("address 0", check.check_text("src/game/x.h", "kEurope{0x02149D2D};\nkUsa{0x00000000};")[0])

    def test_an_american_address_not_moved_by_a_known_amount_is_refused(self):
        problems = check.check_text("src/game/x.h", "kEurope{0x02149D2D};\nkUsa{0x02149D21};")
        self.assertEqual(len(problems), 1)
        self.assertIn("known amount", problems[0])
        self.assertTrue(check.check_text("src/game/x.h", "kHookEurope = 0x0202E610, kHookUsa = 0x0202E611;"))

    def test_a_european_constant_alone_is_refused(self):
        self.assertTrue(check.check_text("src/game/x.h", "static constexpr std::uint32_t kStateEurope = 0x0207B204;"))

    def test_a_game_address_outside_a_table_is_refused(self):
        problems = check.check_text("src/app/x.cpp", "constexpr std::uint32_t kState = 0x0207B204;")
        self.assertEqual(len(problems), 1)
        self.assertIn("outside a table", problems[0])
        # The bounds of main memory, an address in a comment, and outside the features: not the game's.
        self.assertEqual(check.check_text("src/app/x.cpp", "kFrom = 0x02000000; // 0x0207B204\n"), [])
        self.assertEqual(check.check_text("src/nds/x.cpp", "kPiece = 0x0207B204;"), [])
        self.assertEqual(check.check_text("src/app/x.cpp", "k = 0x0207B204;  // both-releases: the same in both"), [])

    def test_a_line_for_the_european_release_alone_is_refused(self):
        self.assertTrue(check.check_text("src/game/x.cpp", "if (release == Release::Europe) heal();"))
        self.assertTrue(check.check_text("src/app/x.cpp", 'if (game_code == "BO5P") build();'))
        self.assertEqual(check.check_text("src/app/x.cpp", 'if (code == "BO5P" || code == "BO5E") build();'), [])
        self.assertEqual(check.check_text("src/app/x.cpp", '// both-releases: only a name\nif (code == "BO5P") x();'), [])

    def test_windows_paths_match_allowed_european_defaults(self):
        path = r"src\app\build_tools.cpp"
        text = 'if (game_code == "BO5P" && size == kReleaseRomSize && file_crc == kReleaseRomCrc) return {};'
        self.assertEqual(check.check_text(path, text), [])

    def test_the_sources_pass(self):
        self.assertEqual(check.main(["check"]), 0)


if __name__ == "__main__":
    unittest.main()
