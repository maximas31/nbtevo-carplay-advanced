"""tools/hud_c05.py's C05 coding without pictures (no Pillow needed): run-length rows, the calls' headers, the test channel batches."""
import importlib.util
import random
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location('hud_c05', ROOT / 'tools' / 'hud_c05.py')
C = importlib.util.module_from_spec(spec)
spec.loader.exec_module(C)


def grid(w, h, f):
    return lambda i, j: f(i, j)


class Coding(unittest.TestCase):
    def roundtrip(self, w, h, f):
        data = C.rle(w, h, grid(w, h, f))
        self.assertEqual(len(data) % 8, 0)
        w2, h2, rows = C.unrle(data)
        self.assertEqual((w2, h2), (w, h))
        for j in range(h):
            self.assertEqual(rows[j], [bytes(f(i, j)) for i in range(w)], 'row %d' % j)
        return data

    def test_solid_rows_are_runs(self):
        data = self.roundtrip(184, 3, lambda i, j: (255, 0, 160, 255))
        # [w][h], then per row 127 + 57: two runs of 5 bytes
        self.assertEqual(data[:4], bytes([0, 184, 0, 3]))
        self.assertEqual(data[4:14], bytes([0xFF, 255, 0, 160, 255, 0x80 | 57, 255, 0, 160, 255]))
        self.assertEqual(len(data), 4 + 3 * 10 + (-(4 + 30) % 8))

    def test_literals_and_mixed(self):
        rnd = random.Random(7)
        px = [[(rnd.randrange(2), 0, 0, 255) if j % 2 else (0, i % 3, 0, 255) for i in range(300)] for j in range(4)]
        self.roundtrip(300, 4, lambda i, j: px[j][i])

    def test_edges_one_pixel_and_127(self):
        self.roundtrip(1, 1, lambda i, j: (1, 2, 3, 4))
        self.roundtrip(127, 1, lambda i, j: (9, 9, 9, 9))
        self.roundtrip(128, 1, lambda i, j: (9, 9, 9, 9))
        self.roundtrip(254, 2, lambda i, j: (i & 1, 0, 0, 255))      # all literals: 127 + 127

    def test_calls_carry_the_header_and_count(self):
        data = bytes(range(256)) * 2
        c = C.calls(0x2C, 3, 4, data, fmt=0x83, seg=200)
        self.assertEqual(len(c), 3)
        for k, h in enumerate(c):
            b = bytes.fromhex(h)
            self.assertEqual(b[:10], bytes([0, 0x2C, 0, 3, 0, 4, 0x83, k + 1, 3, 0]))
        self.assertEqual(b''.join(bytes.fromhex(h)[10:] for h in c), data)
        with self.assertRaises(ValueError):
            C.calls(5, 0, 0, data, seg=C.MAX_SEG + 1)
        with self.assertRaises(ValueError):
            C.calls(5, 0, 0, bytes(256 * 10), seg=10)

    def test_batches_have_v2_head_and_end(self):
        c = C.calls(5, 0, 0, bytes(1000), seg=200)
        b = C.batches(c, 5, inst=2, tx=4, clear=True, visible=True, gap=30)
        self.assertEqual(len(b), 1)
        lines = b[0].splitlines()
        self.assertEqual(lines[:4], ['#v2', 'tx 4', '@2', '220 0005'])
        self.assertEqual(lines[-2:], ['204 000501', '#end'])
        self.assertEqual(sum(1 for l in lines if l.startswith('c05 ')), 5)
        self.assertEqual(sum(1 for l in lines if l == 'sleep 30'), 4)

    def test_track_name_as_street_text(self):
        # 6WB (format 0x81), Latin: ISO-8859-15, one end byte; then the street made visible
        self.assertEqual(C.text_lines(2, 'Ab €'), ['210 00020141622' + '0a400', '204 000201'])
        # Cyrillic, or any other cluster: UTF-16BE with two end bytes
        self.assertEqual(C.text_lines(2, 'Ки', fmt=0x81)[0], '210 000200041a04380000')
        self.assertEqual(C.text_lines(3, 'Ab', fmt=0x83)[0], '210 0003000041006200' + '00')
        self.assertEqual(C.text_lines(2, 'é', coding='utf8')[0], '210 000202c3a900')
        self.assertEqual(len(bytes.fromhex(C.text_lines(2, 'x' * 50, coding='latin')[0][4:])), 3 + 32 + 1)
        with self.assertRaises(ValueError):
            C.text_lines(2, 'x', coding='ascii')

    def test_texts_go_after_the_picture(self):
        c = C.calls(5, 0, 0, bytes(100), seg=200)
        lines = C.batches(c, 5, visible=True, after=C.text_lines(2, 'T'))[0].splitlines()
        self.assertEqual(lines[-4:], ['204 000501', '210 0002015400', '204 000201', '#end'])

    def test_big_pictures_split_into_several_batches(self):
        c = C.calls(5, 0, 0, bytes(30000), seg=200)
        b = C.batches(c, 5, limit=8000)
        self.assertGreater(len(b), 1)
        for t in b:
            self.assertLessEqual(len(t), 8000)
            self.assertTrue(t.startswith('#v2\n') and t.endswith('#end\n'))
        self.assertEqual(sum(t.count('\nc05 ') for t in b), len(c))


if __name__ == '__main__':
    unittest.main()
