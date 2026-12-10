"""Generate only temporary test keys; never touch the user's private header."""
import contextlib
import importlib.util
import io
from pathlib import Path
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location("create_migration_key",ROOT/"tools/create_migration_key.py")
generator=importlib.util.module_from_spec(spec)
spec.loader.exec_module(generator)


class GeneratorTests(unittest.TestCase):
    def test_recommended_length_and_alphabet(self):
        for _ in range(50):
            self.assertRegex(generator.generate_password(),r"^[A-Za-z0-9]{16}$")

    def test_private_file_is_never_overwritten_or_printed(self):
        with tempfile.TemporaryDirectory() as folder:
            target=Path(folder)/"private_test.h"
            output=io.StringIO()
            with contextlib.redirect_stdout(output):
                generator.create_key_file(target)
            original=target.read_text()
            self.assertRegex(original,r'"[A-Za-z0-9]{16}";')
            with self.assertRaises(FileExistsError):
                generator.create_key_file(target)
            self.assertEqual(target.read_text(),original)
            self.assertEqual(output.getvalue(),"")
