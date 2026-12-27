# The game builder's jobs at once (tools/gamebuilder/build_game.py): never
# more than its limit, which keeps Windows' process pool (at most 61) working
# on computers with many processors.
import os
import sys
import unittest

TOOLS = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(TOOLS, "gamebuilder"))
sys.path.insert(0, os.path.join(TOOLS, "translator"))
import build_game  # noqa: E402
import translate_game  # noqa: E402


class JobsTest(unittest.TestCase):
    def test_one_for_each_processor_when_none_are_asked(self):
        self.assertEqual(build_game.jobs_to_run(None, 1), 1)
        self.assertEqual(build_game.jobs_to_run(None, 8), 8)
        self.assertEqual(build_game.jobs_to_run(None, 24), 24)

    def test_many_processors_are_held_to_the_limit(self):
        for processors in (33, 61, 62, 64, 65, 128, 256, 1024):
            self.assertEqual(build_game.jobs_to_run(None, processors), build_game.MOST_JOBS)

    def test_jobs_asked_are_kept_below_the_limit(self):
        self.assertEqual(build_game.jobs_to_run(4, 128), 4)
        self.assertEqual(build_game.jobs_to_run(100, 4), build_game.MOST_JOBS)
        self.assertEqual(build_game.jobs_to_run(0, 4), 1)

    def test_the_limit_suits_windows(self):
        # Python's process pool on Windows refuses more than 61 processes.
        self.assertLessEqual(build_game.MOST_JOBS, 61)
        self.assertLessEqual(translate_game.MOST_JOBS, 61)
        self.assertEqual(build_game.MOST_JOBS, translate_game.MOST_JOBS)

    def test_the_translator_holds_its_jobs_to_the_limit(self):
        seen = []
        original = translate_game.ProcessPoolExecutor

        class Pool:
            def __init__(self, max_workers):
                seen.append(max_workers)

            def __enter__(self):
                return self

            def __exit__(self, *exc):
                return False

            def map(self, function, tasks, chunksize=1):
                return map(function, tasks)

        translate_game.ProcessPoolExecutor = Pool
        try:
            self.assertEqual(translate_game.run_all(abs, [-1, -2, -3, -4, -5], 96), [1, 2, 3, 4, 5])
        finally:
            translate_game.ProcessPoolExecutor = original
        self.assertEqual(seen, [translate_game.MOST_JOBS])

    def test_the_processors_are_counted(self):
        self.assertGreaterEqual(build_game.processor_count(), 1)


if __name__ == "__main__":
    unittest.main()
