"""Exercise uploader integration using a transport fixture with no network access."""
import contextlib
import importlib.util
import io
from pathlib import Path
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("private_espota", ROOT / "tools/private_espota.py")
uploader = importlib.util.module_from_spec(spec)
spec.loader.exec_module(uploader)


class UploaderTests(unittest.TestCase):
    def test_private_auth_and_firmware_command(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / "secrets.ini").write_text("[secrets]\nota_password = fixture-only-p%ass\n")
            (root / "firmware.bin").write_bytes(b"fixture")
            transport = root / "transport.py"
            transport.write_text('FLASH = 0\n'
                                 'def serve(ip, host, port, local, password, file, command):\n'
                                 '    assert ip == "fixture.local" and port == 8266\n'
                                 '    assert password == "fixture-only-p%ass"\n'
                                 '    assert command == FLASH\n'
                                 '    return 0\n')
            output = io.StringIO()
            with contextlib.redirect_stdout(output), contextlib.redirect_stderr(output):
                result = uploader.main(["--tool", str(transport), "--project", str(root),
                                        "--ip", "fixture.local", "-f", str(root / "firmware.bin")])
            self.assertEqual(result, 0)
            self.assertNotIn("fixture-only", output.getvalue())

    def test_missing_auth_refuses_before_transport(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as result:
                uploader.main(["--tool", str(root / "absent.py"), "--project", str(root),
                               "--ip", "fixture.local", "-f", str(root / "absent.bin")])
            self.assertEqual(result.exception.code, 2)

    def test_malformed_ini_never_echoes_its_contents(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / "secrets.ini").write_text("fixture-private-value-without-section\n")
            output = io.StringIO()
            with contextlib.redirect_stderr(output), self.assertRaises(SystemExit):
                uploader.main(["--tool", str(root / "absent.py"), "--project", str(root),
                               "--ip", "fixture.local", "-f", str(root / "absent.bin")])
            self.assertNotIn("fixture-private-value", output.getvalue())


if __name__ == "__main__":
    unittest.main()
