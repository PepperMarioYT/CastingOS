import importlib.util
import subprocess
import unittest
from pathlib import Path
from unittest.mock import patch
spec=importlib.util.spec_from_file_location("sender",Path(__file__).resolve().parents[1]/"scripts/kvmcast_sender.py")
sender=importlib.util.module_from_spec(spec);spec.loader.exec_module(sender)

class BrokenCapture:
    def grab(self):
        raise subprocess.CalledProcessError(1,["screencapture"])

class SenderTests(unittest.TestCase):
    def test_source_aspect(self):
        self.assertEqual(sender.fit_dimensions(1920,1080,640,480),(640,360))
        self.assertEqual(sender.fit_dimensions(1440,900,640,480),(640,400))
        self.assertEqual(sender.fit_dimensions(1024,768,640,480),(640,480))
        self.assertEqual(sender.fit_dimensions(1080,1920,640,480),(270,480))

    def test_macos_failure_has_useful_message(self):
        with patch.object(sender.sys,"platform","darwin"):
            with self.assertRaisesRegex(RuntimeError,"Screen & System Audio Recording"):
                sender.capture_screen(BrokenCapture())
    def test_other_platform_failure_has_fallback(self):
        with patch.object(sender.sys,"platform","linux"):
            with self.assertRaisesRegex(RuntimeError,"--demo"):
                sender.capture_screen(BrokenCapture())

if __name__=="__main__":unittest.main()
