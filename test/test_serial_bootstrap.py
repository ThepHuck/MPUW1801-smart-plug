"""No hardware access: exercise command framing, key privacy and legacy acknowledgement."""
import contextlib
import importlib.util
import io
from pathlib import Path
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("serial_bootstrap", ROOT / "tools/serial_bootstrap.py")
bootstrap = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bootstrap)


class FakeSerial:
    def __init__(self, replies):
        self.replies = iter(replies)
        self.sent = None

    def reset_input_buffer(self):
        pass

    def write(self, command):
        self.sent = command
        return len(command)

    def read_until(self, terminator, size):
        return next(self.replies, b"")


class BootstrapTests(unittest.TestCase):
    def test_password_length_boundaries_and_legacy_tokens(self):
        with tempfile.TemporaryDirectory() as folder:
            header=Path(folder)/"migration_secrets.h"
            for length in (11,12,16,43,63,64):
                header.write_text('constexpr const char* MIGRATION_RECOVERY_AP_KEY = "'+'a'*length+'";')
                if 12<=length<=63:
                    self.assertEqual(len(bootstrap.recovery_key(header)),length)
                else:
                    with self.assertRaises(ValueError): bootstrap.recovery_key(header)

    def test_key_load_and_non_echoing_initialization(self):
        key = "fixture-only-recovery-key"
        with tempfile.TemporaryDirectory() as folder:
            header = Path(folder) / "migration_secrets.h"
            header.write_text('constexpr const char* MIGRATION_RECOVERY_AP_KEY = "' + key + '";')
            self.assertEqual(bootstrap.recovery_key(header), key)
        wire = FakeSerial([("INITIALIZE " + key + "\n").encode(), b"Storage initialized; reboot pending.\r\n"])
        output = io.StringIO()
        with contextlib.redirect_stdout(output), contextlib.redirect_stderr(output):
            self.assertTrue(bootstrap.initialize(wire, key))
        self.assertEqual(wire.sent, ("INITIALIZE " + key + "\n").encode())
        self.assertNotIn(key, output.getvalue())

    def test_rejected_physical_window(self):
        wire = FakeSerial([b"[maintenance] Command refused: open the physical runtime maintenance window.\n"])
        self.assertFalse(bootstrap.initialize(wire, "fixture-only-recovery-key"))

    def test_malformed_header_error_does_not_contain_key(self):
        with tempfile.TemporaryDirectory() as folder:
            header = Path(folder) / "migration_secrets.h"
            header.write_text('MIGRATION_RECOVERY_AP_KEY = "fixture-private-malformed;')
            with self.assertRaises(ValueError) as error:
                bootstrap.recovery_key(header)
            self.assertNotIn("fixture-private", str(error.exception))

    def test_missing_flag_does_not_open_port(self):
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            bootstrap.main(["--port", "COM3"])

    def test_insecure_password_prompt_is_refused(self):
        with mock.patch.object(bootstrap.getpass, "getpass", side_effect=bootstrap.getpass.GetPassWarning()):
            with self.assertRaises(ValueError):
                bootstrap.recovery_key(None)


if __name__ == "__main__":
    unittest.main()
