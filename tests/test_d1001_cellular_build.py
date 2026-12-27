"""The commissioning profile cannot inherit an accidental dial grant."""

import os
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.d1001 import cellular_profile


class ProfileTests(unittest.TestCase):
    @patch.dict(os.environ, {}, clear=True)
    def test_default_fixture_and_diagnostics_do_not_dial(self):
        self.assertEqual(cellular_profile(), (False, "0", ""))
        os.environ["PIXOVUE_CELLULAR"] = "1"
        self.assertEqual(cellular_profile(), (True, "0", ""))
        self.assertEqual(cellular_profile(fixture=True), (False, "0", ""))

    @patch.dict(os.environ, {"PIXOVUE_CELLULAR": "1"}, clear=True)
    def test_rejects_missing_and_malformed_or_unexpected_fingerprints(self):
        os.environ["PIXOVUE_EC21J_PROFILE_FINGERPRINT"] = "a" * 16
        with self.assertRaises(RuntimeError):
            cellular_profile()
        os.environ["PIXOVUE_EC21J_DIAL_APPROVED"] = "1"
        for value in ("", "0" * 16, "x" * 16, "a" * 15, "a" * 17, "a" * 16 + ";"):
            with self.subTest(value=value), self.assertRaises(RuntimeError):
                os.environ["PIXOVUE_EC21J_PROFILE_FINGERPRINT"] = value
                cellular_profile()

    @patch.dict(os.environ, {"PIXOVUE_CELLULAR": "1", "PIXOVUE_EC21J_DIAL_APPROVED": "1",
                             "PIXOVUE_EC21J_PROFILE_FINGERPRINT": "a" * 16}, clear=True)
    def test_review_is_separate_from_fixture_and_wifi(self):
        self.assertEqual(cellular_profile(), (True, "1", "a" * 16))
        with self.assertRaises(RuntimeError):
            cellular_profile(fixture=True)
        for invalid in ("0", "true", "2", ""):
            os.environ["PIXOVUE_CELLULAR"] = invalid
            with self.assertRaises(RuntimeError):
                cellular_profile()

    @patch.dict(os.environ, {"PIXOVUE_CELLULAR": "1", "PIXOVUE_EC21J_TEST_ONLY": "1"}, clear=True)
    def test_manual_trial_requires_a_reviewed_profile(self):
        with self.assertRaises(RuntimeError):
            cellular_profile()
        os.environ.update(PIXOVUE_EC21J_DIAL_APPROVED="1", PIXOVUE_EC21J_PROFILE_FINGERPRINT="b" * 16)
        self.assertEqual(cellular_profile(), (True, "1", "b" * 16))
        with self.assertRaises(RuntimeError):
            cellular_profile(fixture=True)
        os.environ["PIXOVUE_EC21J_TEST_ONLY"] = "true"
        with self.assertRaises(RuntimeError):
            cellular_profile()
