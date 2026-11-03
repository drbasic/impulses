"""Verify a real terminal key crosses a fake serial link without Enter."""
import os
from pathlib import Path
import pty
import select
import subprocess
import sys
import time
import unittest


class ImmediateKeysTest(unittest.TestCase):
    def test_no_enter_and_serial_response(self):
        terminal, stdin = pty.openpty()
        controller, serial_port = pty.openpty()
        script = Path(__file__).resolve().parents[1] / "tools/led_console.py"
        process = subprocess.Popen(
            [sys.executable, str(script), "--port", os.ttyname(serial_port)],
            stdin=stdin, stdout=stdin, stderr=stdin,
        )
        try:
            self.assertTrue(select.select([controller], [], [], 3)[0])
            self.assertEqual(os.read(controller, 100), b"?")
            os.write(terminal, b"2341")  # Deliberately no newline.
            received = b""
            deadline = time.monotonic() + 3
            while len(received) < 4 and time.monotonic() < deadline:
                if select.select([controller], [], [], .1)[0]:
                    received += os.read(controller, 100)
            self.assertEqual(received, b"2341")
            os.write(controller, b"RED(A7)=1  BLUE(A6)=2\r\n")
            output = b""
            deadline = time.monotonic() + 3
            while b"BLUE(A6)=2" not in output and time.monotonic() < deadline:
                if select.select([terminal], [], [], .1)[0]:
                    output += os.read(terminal, 4096)
            self.assertIn(b"RED(A7)=1  BLUE(A6)=2", output)
            os.write(terminal, b"q")
            self.assertEqual(process.wait(timeout=3), 0)
        finally:
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=3)
            for fd in (terminal, stdin, controller, serial_port):
                os.close(fd)


if __name__ == "__main__":
    unittest.main()
