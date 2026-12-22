import pathlib
import struct
import sys
import tempfile
import unittest
import wave
import zlib

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
from tools import alert_audio


class AlertAudioTests(unittest.TestCase):
    def test_builds_private_partition_image_with_checked_header_and_padding(self):
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            source = root / "synthetic.wav"
            output = root / "private" / "alert_audio.bin"
            with wave.open(str(source), "wb") as wav:
                wav.setnchannels(1)
                wav.setsampwidth(2)
                wav.setframerate(16000)
                wav.writeframes(struct.pack("<8h", *range(-4, 4)))

            samples = alert_audio.convert(source, output)
            image = output.read_bytes()
            magic, version, count, checksum = alert_audio.HEADER.unpack_from(image)
            payload = image[alert_audio.HEADER.size:alert_audio.HEADER.size + count * 2]

            self.assertEqual(samples, 8)
            self.assertEqual(len(image), alert_audio.PARTITION_SIZE)
            self.assertEqual((magic, version, count), (alert_audio.MAGIC, 1, 8))
            self.assertEqual(checksum, zlib.crc32(payload) & 0xFFFFFFFF)
            self.assertEqual(image[alert_audio.HEADER.size + len(payload):], b"\xff" * (len(image) - alert_audio.HEADER.size - len(payload)))
            self.assertEqual(output.stat().st_mode & 0o777, 0o600)

    def test_rejects_missing_input(self):
        with tempfile.TemporaryDirectory() as directory:
            with self.assertRaisesRegex(ValueError, "does not exist"):
                alert_audio.convert(pathlib.Path(directory) / "missing.wav", pathlib.Path(directory) / "out.bin")

    def test_rejects_audio_larger_than_partition(self):
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            source = root / "oversized.wav"
            with wave.open(str(source), "wb") as wav:
                wav.setnchannels(1)
                wav.setsampwidth(2)
                wav.setframerate(alert_audio.SAMPLE_RATE)
                wav.writeframes(b"\0\0" * (alert_audio.MAX_PCM_BYTES // 2 + 1))
            with self.assertRaisesRegex(ValueError, "exceeds"):
                alert_audio.convert(source, root / "unused.bin")


if __name__ == "__main__":
    unittest.main()
