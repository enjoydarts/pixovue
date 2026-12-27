import runpy
import unittest
from pathlib import Path


GENERATOR = runpy.run_path(str(Path(__file__).resolve().parents[1] / "tools/generate-smooth-font.py"))
encode_row = GENERATOR["encode_row"]
pack_runs = GENERATOR["pack_runs"]
run_pairs = GENERATOR["run_pairs"]


def decode(data, runs, direct):
    decoded = bytearray()
    i = 0
    while i < len(data):
        index = data[i]
        i += 1
        if index >= direct:
            index = ((index - direct) << 8) | data[i]
            i += 1
        decoded.extend(runs[index])
    return bytes(decoded)


class SmoothFontGeneratorTest(unittest.TestCase):
    def test_dictionary_round_trips_at_page_boundaries(self):
        unique_pairs = [(length, alpha) for alpha in range(256) for length in range(1, 256)]
        for count in (255, 256, 257, 1880):
            with self.subTest(unique_pairs=count):
                original = bytes(value for pair in unique_pairs[:count] for value in pair)
                glyphs = [(28, 65, 1, 1, 0, 0, 1, original)]
                metrics, runs, direct, packed = pack_runs(glyphs)

                offset, length = metrics[0][-2:]
                self.assertEqual(decode(packed[offset : offset + length], runs, direct), original)
                self.assertEqual(len(runs), count)

    def test_frequency_order_and_independent_glyph_offsets(self):
        glyphs = [
            (28, 65, 5, 1, 0, 0, 5, bytes([3, 9, 2, 255])),
            (28, 66, 4, 1, 0, 0, 4, bytes([1, 0, 3, 9])),
        ]
        metrics, runs, direct, packed = pack_runs(glyphs)
        # Equal-frequency pairs are sorted by value, independent of input order.
        self.assertEqual(runs, [(3, 9), (1, 0), (2, 255)])
        self.assertEqual(pack_runs(glyphs[::-1])[1], runs)
        self.assertEqual(packed, bytes([0, 2, 1, 0]))
        for glyph, entry in zip(glyphs, metrics):
            offset, length = entry[-2:]
            self.assertEqual(entry[:-2], glyph[:-1])
            self.assertEqual(decode(packed[offset:offset + length], runs, direct), glyph[-1])

    def test_row_run_splits_after_255_pixels(self):
        self.assertEqual(encode_row([137] * 256), [255, 137, 1, 137])

    def test_truncated_pair_stream_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "Truncated RLE pair"):
            list(run_pairs(bytes([1])))

    def test_zero_length_run_is_rejected(self):
        glyphs = [(28, 65, 1, 1, 0, 0, 1, bytes([0, 128]))]
        with self.assertRaisesRegex(ValueError, "Invalid glyph run length"):
            pack_runs(glyphs)


if __name__ == "__main__":
    unittest.main()
