#!/usr/bin/env python3
"""Mutation probes for checkpoint dependency identity and evidence integrity."""

import os
from pathlib import Path
import tempfile
import unittest

import verify


class Verification(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)

    def test_every_input_class_invalidates_even_with_preserved_time_and_size(self):
        for name in ["source/caller.cpp", "source/callee.cpp", "source/include/nested.h", "validator/ranges.rs",
                     "generators/metadata.bin", "game/unit.flc", "saves/session.SAV", "scripts/golden.txt",
                     "toolchain/cc1plus", "toolchain/ld", "toolchain/libstdc++.so",
                     "registry/src/dependency/build.rs", "registry/index/config.json"]:
            path = self.root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b"before")
        original = verify.tree([self.root])
        key = verify.identity(original, {"CXX": "clang++"}, ["tester", "all"])[0]
        for path in self.root.rglob("*"):
            if not path.is_file():
                continue
            old = path.stat()
            path.write_bytes(b"AFTER!")
            os.utime(path, ns=(old.st_atime_ns, old.st_mtime_ns))
            self.assertNotEqual(key, verify.identity(verify.tree([self.root]), {"CXX": "clang++"}, ["tester", "all"])[0], path)
            path.write_bytes(b"before")
            os.utime(path, ns=(old.st_atime_ns, old.st_mtime_ns))
            self.assertEqual(key, verify.identity(verify.tree([self.root]), {"CXX": "clang++"}, ["tester", "all"])[0], path)
        self.assertNotEqual(key, verify.identity(original, {"CXX": "g++"}, ["tester", "all"])[0])
        self.assertNotEqual(key, verify.identity(original, {"CXX": "clang++", "CIV3R_HEAP_FILL": "1"}, ["tester", "all"])[0])
        new = self.root / "source/new_handwritten.cpp"
        new.write_text("new input")
        self.assertNotEqual(original, verify.tree([self.root]))

    def test_missing_or_corrupted_evidence_never_reuses_success(self):
        entry = self.root / "receipt"
        (entry / "logs").mkdir(parents=True)
        (entry / "logs/golden.log").write_text("same hashes and saves")
        key, manifest = verify.identity({"/src/a.cpp": ["file", 0o644, "0" * 64, 1, 2, 3]}, {}, ["tester", "all"])
        (entry / verify.MANIFEST).write_bytes(manifest)
        receipt = [("schema", verify.SCHEMA), ("key", key), ("status", "executed now"), ("complete", True),
                   *(("evidence", p, h) for p, h in verify.evidence(entry / "logs").items())]
        verify.write_rows(entry / verify.RECEIPT, receipt)
        self.assertTrue(verify.intact(entry, key))
        self.assertFalse(verify.intact(entry, "other inputs"))

        def tampered(rows=None, raw=None, manifest_bytes=None):
            if raw is not None:
                (entry / verify.RECEIPT).write_bytes(raw)
            else:
                verify.write_rows(entry / verify.RECEIPT, rows)
            if manifest_bytes is not None:
                (entry / verify.MANIFEST).write_bytes(manifest_bytes)
            verdict = verify.intact(entry, key)
            verify.write_rows(entry / verify.RECEIPT, receipt)
            (entry / verify.MANIFEST).write_bytes(manifest)
            return verdict

        self.assertFalse(tampered(receipt, manifest_bytes=manifest.replace(b"a.cpp", b"b.cpp")))
        self.assertFalse(tampered(receipt, manifest_bytes=manifest + b"input\t/src/new.h\tabsent\n"))
        self.assertFalse(tampered([r for r in receipt if r[0] != "complete"]))
        self.assertFalse(tampered([("complete", False) if r[0] == "complete" else r for r in receipt]))
        # A second row can't override the first, nor a row of an older schema count.
        self.assertFalse(tampered([*receipt, ("complete", True)]))
        self.assertFalse(tampered([*receipt, ("key", key)]))
        self.assertFalse(tampered([("schema", 1) if r[0] == "schema" else r for r in receipt]))
        self.assertFalse(tampered([*receipt, ("evidence", "golden.log", "0" * 64)]))
        self.assertFalse(tampered([*receipt, ("evidence", "absent.log", "0" * 64)]))
        self.assertFalse(tampered([r for r in receipt if r[0] != "evidence"]))
        # A receipt cut short, or with an escape no field has.
        self.assertFalse(tampered(raw=verify.rows_bytes(receipt)[:-1]))
        self.assertFalse(tampered(raw=verify.rows_bytes(receipt) + b"note\t\\q\n"))
        self.assertTrue(verify.intact(entry, key))
        (entry / "logs/golden.log").write_text("poisoned success")
        self.assertFalse(verify.intact(entry, key))
        (entry / "logs/golden.log").unlink()
        self.assertFalse(verify.intact(entry, key))

    def test_an_old_json_receipt_is_never_reused(self):
        entry = self.root / "old"
        (entry / "logs").mkdir(parents=True)
        (entry / "logs/golden.log").write_text("same hashes and saves")
        (entry / "inputs.json").write_text("{}")
        (entry / "receipt.json").write_text('{"schema": 1, "key": "key", "complete": true}')
        self.assertFalse(verify.intact(entry, "key"))
        self.assertFalse(verify.intact(entry, verify.digest(entry / "inputs.json")))

    def test_rows_keep_every_name_and_key_it_once(self):
        names = ["tab\there", "line\nbreak", "back\\slash", "cr\rhere", "dash-", "-", "bytes\udcff"]
        for name in names:
            path = self.root / name
            path.write_bytes(b"x")
        manifest = verify.tree([self.root])
        key, encoded = verify.identity(manifest, {"CXX": "c++\tx"}, ["tester", "all"])
        self.assertEqual((key, encoded), verify.identity(dict(reversed(manifest.items())), {"CXX": "c++\tx"}, ["tester", "all"]))
        written = self.root.parent / f"{self.root.name}-manifest"
        written.write_bytes(encoded)
        self.addCleanup(written.unlink)
        rows = verify.read_rows(written)
        self.assertEqual(sorted(r[1] for r in rows if r[0] == "input"), sorted(manifest))
        listing = next(r for r in rows if r[0] == "input" and r[1] == str(self.root))
        self.assertEqual(listing[4].split("/"), sorted(names))
        self.assertEqual(verify.only(rows, "environment"), ["CXX", "c++\tx"])
        # A name's tab is not a field's: these differ, but would be one line unescaped.
        self.assertNotEqual(verify.identity({"/a\tabsent": ["absent"]}, {}, [])[0],
                            verify.identity({"/a": ["absent\tabsent"]}, {}, [])[0])
        # A file's time and its absence.
        self.assertNotEqual(verify.identity({"/a": ["file", 0o644, "0" * 64, 0]}, {}, [])[0],
                            verify.identity({"/a": ["file", 0o644, "0" * 64, None]}, {}, [])[0])

    def test_system_header_time_is_keyed_without_a_timed_source_root(self):
        header = self.root / "system.h"
        header.write_text("__TIMESTAMP__")
        before = verify.tree([self.root])
        old = header.stat()
        os.utime(header, ns=(old.st_atime_ns, old.st_mtime_ns + 1_000_000_000))
        self.assertNotEqual(before, verify.tree([self.root]))

    def test_resource_values_ignore_inode_recreation_times_but_key_bytes_and_mode(self):
        resource = self.root / "cpu.max"
        resource.write_text("max 100000\n")
        resource.chmod(0o644)
        before = verify.tree([resource], values=[resource])
        old = resource.stat()
        os.utime(resource, ns=(old.st_atime_ns, old.st_mtime_ns + 1_000_000_000))
        self.assertEqual(before, verify.tree([resource], values=[resource]))
        resource.write_text("100 100000\n")
        self.assertNotEqual(before, verify.tree([resource], values=[resource]))
        resource.write_text("max 100000\n")
        resource.chmod(0o600)
        self.assertNotEqual(before, verify.tree([resource], values=[resource]))

    def test_unresolved_reads_network_and_input_changes_prevent_receipts(self):
        inputs = self.root / "inputs"
        outputs = self.root / "work"
        inputs.mkdir(); outputs.mkdir()
        (inputs / "header.h").write_text("header")
        manifest = verify.tree([inputs])
        trace = self.root / "trace"
        trace.write_text(f'10 openat(AT_FDCWD<{inputs}>, "header.h", O_RDONLY) = 3<{inputs}/header.h>\n'
                         f'10 openat(AT_FDCWD<{inputs}>, "absent.h", O_RDONLY) = -1 ENOENT\n'
                         f'10 openat(AT_FDCWD<{outputs}>, "fresh.o", O_WRONLY|O_CREAT) = 4<{outputs}/fresh.o>\n')
        self.assertEqual(verify.dependencies(trace, manifest, [outputs]), [])
        unaccounted = self.root / "unaccounted/library.so"
        with trace.open("a") as f:
            f.write(f'10 openat(AT_FDCWD</>, "{unaccounted}", O_RDONLY) = 9<{unaccounted}>\n')
            f.write('10 connect(8, {sa_family=AF_INET, sin_port=htons(443)}, 16) = 0\n')
        problems = verify.dependencies(trace, manifest, [outputs])
        self.assertTrue(any(p.startswith("outside identity:") for p in problems))
        self.assertTrue(any(p.startswith("external resource:") for p in problems))
        trace.write_text(f'10 openat(AT_FDCWD<{inputs}>, "header.h", O_RDONLY <unfinished ...>\n'
                         '11 socket(AF_INET, SOCK_STREAM, 0) = 7\n'
                         f'10 <... openat resumed>) = 3<{inputs}/header.h>\n')
        self.assertEqual(verify.dependencies(trace, manifest, [outputs]), [])
        (inputs / "header.h").write_text("changed during test")
        self.assertTrue(verify.dependencies(trace, manifest, [outputs], verify.tree([inputs])))

    def test_cache_budget_evicts_whole_receipts_including_oversized_new_entry(self):
        for name in ["old", "current"]:
            (self.root / name).mkdir()
            (self.root / name / "evidence").write_bytes(b"x" * 100)
        verify.evict(self.root, 120, "current")
        self.assertFalse((self.root / "old").exists())
        self.assertTrue((self.root / "current").exists())
        verify.evict(self.root, 50, "current")
        self.assertFalse((self.root / "current").exists())

    def test_symlinks_cannot_import_unhashed_external_inputs(self):
        inputs = self.root / "inputs"
        work = self.root / "work"
        outside = self.root / "outside"
        for p in [inputs, work, outside]: p.mkdir()
        external = outside / "external.so"
        external.write_bytes(b"external library")
        link = inputs / "library.so"
        link.symlink_to(external)
        trace = self.root / "trace"
        trace.write_text(f'10 openat(AT_FDCWD<{inputs}>, "library.so", O_RDONLY) = 3<{external}>\n')
        self.assertTrue(verify.dependencies(trace, verify.tree([inputs]), [work]))
        trace.write_text(f'10 openat(AT_FDCWD<{work}>, "temporary-link", O_RDONLY) = 3<{external}>\n')
        self.assertTrue(verify.dependencies(trace, verify.tree([inputs]), [work]))

    def test_receipt_cache_is_never_an_unkeyed_test_input(self):
        cache = self.root / "cache"
        receipts = cache / "verification"
        receipts.mkdir(parents=True)
        old = receipts / "old-success"
        old.write_text("PASS")
        trace = self.root / "trace"
        trace.write_text(f'10 openat(AT_FDCWD<{cache}>, "verification/old-success", O_RDONLY) = 3<{old}>\n')
        self.assertTrue(verify.dependencies(trace, verify.tree([cache], [receipts]), [cache], forbidden=[receipts]))

    def test_internal_ipc_does_not_excuse_external_peers(self):
        trace = self.root / "trace"
        trace.write_text('10 socketpair(AF_UNIX, SOCK_SEQPACKET, 0, [3<UNIX:[11->12]>, 4<UNIX:[12->11]>]) = 0\n'
                         '11 recvfrom(4<UNIX:[12->11]>, "", 8, 0, NULL, NULL) = 0\n'
                         '10 pipe2([5<pipe:[13]>, 6<pipe:[13]>], O_CLOEXEC) = 0\n'
                         '11 openat(AT_FDCWD</>, "/dev/fd/5", O_RDONLY) = 7<pipe:[13]>\n')
        self.assertEqual(verify.dependencies(trace, {}, []), [])
        with trace.open("a") as f:
            f.write('11 recvfrom(4<UNIX:[99->100]>, "external", 8, 0, NULL, NULL) = 8\n')
        self.assertTrue(verify.dependencies(trace, {}, []))

    def test_absent_inputs_and_metadata_have_narrow_boundaries(self):
        absent = self.root / "absent"
        trace = self.root / "trace"
        manifest = verify.tree([absent]) | {str(self.root): ["metadata"]}
        trace.write_text(f'10 connect(3<UNIX-STREAM:[11]>, {{sa_family=AF_UNIX, sun_path="{absent}/socket"}}, 110) = -1 ENOENT (No such file or directory)\n'
                         f'10 stat("{self.root}", {{st_mode=S_IFDIR}}) = 0\n')
        self.assertEqual(verify.dependencies(trace, manifest, []), [])
        with trace.open("a") as f:
            f.write(f'10 openat(AT_FDCWD</>, "{self.root}/unkeyed", O_RDONLY) = 4<{self.root}/unkeyed>\n')
        self.assertTrue(verify.dependencies(trace, manifest, []))

    def test_child_exec_can_precede_the_parent_clone_return(self):
        trace = self.root / "trace"
        cargo = self.root / "cargo"
        cargo.write_bytes(b"compiler")
        manifest = verify.tree([self.root])
        trace.write_text('10 clone3({flags=CLONE_VM|CLONE_VFORK}, 88 <unfinished ...>\n'
                         f'11 execve("{cargo}", ["cargo"], 0x0) = 0\n'
                         '10 <... clone3 resumed>) = 11\n'
                         f'11 statfs("{cargo}", {{f_type=EXT2_SUPER_MAGIC}}) = 0\n')
        self.assertEqual(verify.dependencies(trace, manifest, []), [])

    def test_ancestor_lookup_identity_does_not_key_unrelated_output_directories(self):
        source = self.root / "source"
        source.mkdir()
        before = verify.ancestor_metadata([source])
        (self.root / "another-run").mkdir()
        self.assertEqual(before, verify.ancestor_metadata([source]))
        self.root.chmod(0o700)
        restricted = verify.ancestor_metadata([source])
        self.root.chmod(0o755)
        self.assertNotEqual(restricted, verify.ancestor_metadata([source]))

    def test_a_tracee_cannot_hide_dependencies_with_a_higher_priority_filter(self):
        trace = self.root / "trace"
        trace.write_text('10 seccomp(SECCOMP_SET_MODE_FILTER, 0, {len=1, filter=0x1000}) = 0\n')
        self.assertTrue(verify.dependencies(trace, {}, []))
        trace.write_text('10 prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, 0x1000) = 0\n')
        self.assertTrue(verify.dependencies(trace, {}, []))


if __name__ == "__main__":
    unittest.main()
