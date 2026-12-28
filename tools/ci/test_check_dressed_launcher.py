import os
import subprocess
import sys
import unittest

sys.path.insert(0, os.path.dirname(__file__))
import check_dressed_launcher as check  # noqa: E402

HEADER = """
class Launcher {
  const menu::Look* look() const { return &look_; }
};
"""
LAUNCHER = """
void Launcher::draw(LauncherChoice& choice, bool& done) {
  hint_.clear();
  draw_dressed(choice, done);
}

void Launcher::draw_dressed(LauncherChoice& choice, bool& done) {
  ImGui::Begin("Silver Dawn", nullptr, kWholeWindow);
  ImGui::End();
}
"""
OPENINGS = "enum class LauncherOpening { Launcher, SetUpInLauncher, FirstSetup };"


class CheckTest(unittest.TestCase):
    def test_the_dressed_launcher_passes(self):
        self.assertEqual(check.problems(HEADER, LAUNCHER, OPENINGS, {}), [])

    def test_a_look_that_can_be_null_is_refused(self):
        header = HEADER.replace("return &look_;", "return dressed_ ? &look_ : nullptr;")
        self.assertTrue(any("look()" in p for p in check.problems(header, LAUNCHER, OPENINGS, {})))

    def test_a_plain_page_beside_the_dressed_one_is_refused(self):
        plain = LAUNCHER.replace("  draw_dressed(choice, done);\n", """  if (look() != nullptr) {
    draw_dressed(choice, done);
    return;
  }
  ImGui::Begin("Silver Dawn", nullptr, kWholeWindow);
  ImGui::End();
""")
        self.assertGreaterEqual(len(check.problems(HEADER, plain, OPENINGS, {})), 2)

    def test_the_plain_setup_page_is_refused(self):
        setup = LAUNCHER + """
void Launcher::draw_setup() {
  if (setup_) ImGui::Begin("Setup", nullptr, kWholeWindow);
  ImGui::End();
}
"""
        found = check.problems(HEADER, setup, OPENINGS, {})
        self.assertTrue(any("draw_setup" in p for p in found))
        self.assertTrue(any("setup_" in p for p in found))
        self.assertTrue(any("ImGui::Begin" in p for p in found))

    def test_the_plain_heading_is_refused_anywhere(self):
        others = {"src/app/main.cpp": 'ImGui::TextWrapped("%s", i18n::tr("' + check.PLAIN_HEADING + '"));'}
        self.assertTrue(check.problems(HEADER, LAUNCHER, OPENINGS, others))
        # In a comment it is only words.
        self.assertFalse(check.problems(HEADER, LAUNCHER, OPENINGS, {"x.cpp": "// " + check.PLAIN_HEADING}))

    def test_a_new_way_to_open_the_launcher_is_refused(self):
        more = OPENINGS.replace("FirstSetup", "FirstSetup, PlainSetup")
        self.assertTrue(check.problems(HEADER, LAUNCHER, more, {}))

    def test_the_old_combined_build_would_be_refused(self):
        # The test-kombi build of before still had the plain setup page.
        root = check.ROOT
        try:
            files = [subprocess.run(["git", "-C", root, "show", "7056c88:" + p], capture_output=True, text=True,
                                    check=True).stdout
                     for p in ["src/app/launcher.h", "src/app/launcher.cpp", "src/app/build_tools.h"]]
        except (OSError, subprocess.CalledProcessError):
            self.skipTest("the commit of before is not in this clone")
        self.assertTrue(check.problems(files[0], files[1], files[2], {}))

    def test_the_repository_passes(self):
        self.assertEqual(check.main(), 0)


if __name__ == "__main__":
    unittest.main()
