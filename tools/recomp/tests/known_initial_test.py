"""Exercise exact initial-input allowances through the real driver and cache."""
from __future__ import annotations
import tempfile
import unittest
from pathlib import Path

from . import heavy
from .harness import Build, link_variants
from .known import Allow, InitialBytes, spec_lines
from .report import parse
from .selfcheck import initial_byte_cases, check_known_fills


class InitialInputs(unittest.TestCase):
    def test_serialization_rejects_an_empty_match(self):
        with self.assertRaisesRegex(ValueError, 'at least one byte'):
            spec_lines(Allow(initial=(InitialBytes('eax', b''),)))

    def test_initial_bytes_and_path_gate_the_allowance_before_mutation(self):
        cases = initial_byte_cases()
        tests = link_variants([case[0] for case in cases])
        for index, test in enumerate(tests):
            test.tid = index
        with heavy.hold('known initial-input selfchecks'), tempfile.TemporaryDirectory(prefix='civ3-known-initial-') as directory:
            b = Build(str(Path(__file__).resolve().parents[3]), directory, heavy.jobs())
            snippets = [test.snip for test in tests]
            code = b.assemble(snippets)
            executable = b.compile(code, b.lift(code, snippets))
            b.fresh = True
            fresh = b.run(executable, tests, 4, 1)
            b.fresh = False
            cached = b.run(executable, tests, 4, 1)
            self.assertEqual(fresh, cached)
            self.assertEqual(b.cached_states, b.run_states)
            _, _, _, results = parse(cached)
            for test, (_, expected, _) in zip(tests, cases):
                with self.subTest(test=test.desc):
                    self.assertEqual(results[test.tid], expected)

    def test_conditional_fill_keeps_every_unlisted_output_strict(self):
        with heavy.hold('conditional known-fill selfchecks'), tempfile.TemporaryDirectory(prefix='civ3-known-fill-') as directory:
            b = Build(str(Path(__file__).resolve().parents[3]), directory, heavy.jobs())
            self.assertEqual(check_known_fills(b), 0)


if __name__ == '__main__':
    unittest.main()
