"""Reference-cache interruption tests using the real driver and Unicorn.

    cd tools && .venv/bin/python -m recomp.tests.cache_test

No game files needed. Builds a small driver once, under the heavy-work lock.
"""

from __future__ import annotations

import os
import tempfile
import traceback
import unittest
from pathlib import Path
from unittest import mock

from . import heavy, templates
from .harness import Build, DATA, OPT_COVER, StateGen, Test, link_variants, reference_inputs


def interrupted(rng, state):
    raise ValueError("planted generator interruption")


class InterruptedCache(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.build = tempfile.TemporaryDirectory(prefix="civ3-cache-driver-")
        cls.addClassCleanup(cls.build.cleanup)
        cls.root = str(Path(__file__).resolve().parents[3])
        cls.snippet = templates.t_plain(["mov eax, 7", f"mov dword ptr [{DATA + 0x100:#x}], eax"])
        b = Build(cls.root, cls.build.name, heavy.jobs())
        code = b.assemble([cls.snippet])
        cls.exe = b.compile(code, b.lift(code, [cls.snippet]))

    def setUp(self):
        cache = self.enterContext(tempfile.TemporaryDirectory(prefix="civ3-cache-results-"))
        self.enterContext(mock.patch.dict(os.environ, {"XDG_CACHE_HOME": cache}))
        self.good = Test(self.snippet, "cache", "completed", "completed", StateGen(), opts=OPT_COVER)
        self.bad = Test(self.snippet, "cache", "interrupted", "interrupted", StateGen([interrupted]))
        self.tests = link_variants([self.good, self.bad])
        for k, t in enumerate(self.tests):
            t.tid = k
        self.b = self.coordinator()

    def coordinator(self):
        b = Build(self.root, self.build.name, heavy.jobs())
        b.assemble([self.snippet])
        return b

    def abort_after(self, first, end):
        specs = [[(self.good, first, end), (self.bad, 0, 1)]]
        with mock.patch.object(self.b, "plan", return_value=(specs, [0.0], [0.0])):
            with self.assertRaisesRegex(RuntimeError, "planted generator interruption"):
                self.b.run(self.exe, self.tests, end, 1)

    def assert_passed(self, output):
        rows = [line.split() for line in output if line.startswith("R ")]
        self.assertTrue(rows)
        self.assertTrue(all(int(row[2], 16) > 0 and int(row[3], 16) == 0 for row in rows))

    def test_coordinator_exit_before_publication_preserves_completed_work(self):
        pid = os.fork()
        if pid == 0:
            # Exit after the drivers finish, before the coordinator merges
            # their files. No Python finally block can publish the cache.
            self.b.save_timings = lambda _: os._exit(17)
            try:
                self.b.run(self.exe, [self.good], 4, 1)
            except BaseException:
                traceback.print_exc()
            os._exit(1)
        _, status = os.waitpid(pid, 0)
        self.assertEqual(os.waitstatus_to_exitcode(status), 17)
        b = self.coordinator()
        self.assert_passed(b.run(self.exe, [self.good], 4, 1))
        self.assertEqual(b.cached_states, 4)
        self.assertEqual(b.rerun_states, 0)

    def test_generator_failure_is_reused_by_a_new_coordinator(self):
        self.abort_after(0, 4)
        files = reference_inputs(self.b.reference_dir)
        self.assertTrue(files[self.b.reference_keys[self.good.tid]][0].endswith(".ready"))
        b = self.coordinator()
        self.assert_passed(b.run(self.exe, [self.good], 4, 1))
        self.assertEqual(b.cached_states, 4)
        self.assertEqual(b.rerun_states, 0)
        self.assertTrue(b.coverage[self.good.tid])
        self.assertTrue(all(path.endswith(".bin") for paths in reference_inputs(b.reference_dir).values()
                            for path in paths))

    def test_existing_cache_and_interrupted_split_are_both_reused(self):
        self.assert_passed(self.b.run(self.exe, [self.good], 4, 1))
        self.abort_after(4, 8)
        key = self.b.reference_keys[self.good.tid]
        self.assertEqual(len(reference_inputs(self.b.reference_dir)[key]), 2)
        self.assert_passed(self.b.run(self.exe, [self.good], 8, 1))
        self.assertEqual(self.b.cached_states, 8)
        self.assertEqual(self.b.rerun_states, 0)


if __name__ == "__main__":
    with heavy.hold("reference-cache interruption tests"):
        unittest.main()
