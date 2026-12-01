import json
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]
COLUMNS = ((13, 9, 5, 1), (14, 10, 6, 2), (15, 11, 7, 3), (16, 12, 8, 4))
SLOTS = {f"Q-Link {i}" for i in range(1, 17)}
PROGRAM_BANKS = {
    "vocoder": [[1, 5, 6, 10], [15, 7, 8, 9], [2, 3, 4, 11], [16, 17, 14, 0]],
    "carrier_send": [[0, 1, 2, 3], [4, -1, -1, -1], [-1, -1, -1, -1], [-1, -1, -1, -1]],
}


def read_qlinks(plugin):
    path = ROOT / "plugins" / plugin / "skins" / "Q-Links.json"
    return json.loads(path.read_text(encoding="utf-8"))


def banks(links):
    return [[links[f"Q-Link {slot}"] for slot in column] for column in COLUMNS]


class QLinkTests(unittest.TestCase):
    def test_program_banks(self):
        for plugin, expected in PROGRAM_BANKS.items():
            with self.subTest(plugin=plugin):
                links = read_qlinks(plugin)["Program Mode Q-Links"]
                self.assertEqual(set(links), SLOTS)
                self.assertEqual(banks(links), expected)

    def test_voxman_screen_banks(self):
        screen = read_qlinks("vocoder")["Screen Mode Q-Links"]["map"]
        self.assertEqual([(entry["Tab"], entry["SubTab"]) for entry in screen],
                         [(1, 1), (1, 2), (2, 1)])
        for entry in screen:
            page = (entry["Tab"], entry["SubTab"])
            with self.subTest(page=page):
                links = entry["Q-Links"]
                self.assertEqual(entry["Bank Direction"], "Column")
                self.assertEqual(set(links), SLOTS)
                self.assertEqual({slot for slot, param in links.items() if param == 0},
                                 {"Q-Link 4"})
                self.assertTrue(all(0 <= param <= 25 for param in links.values()))

    def test_voxboy_screen_banks(self):
        screen = read_qlinks("carrier_send")["Screen Mode Q-Links"]["map"]
        self.assertEqual(len(screen), 1)
        entry = screen[0]
        links = entry["Q-Links"]
        self.assertEqual((entry["Tab"], entry["SubTab"]), (1, 1))
        self.assertEqual(entry["Bank Direction"], "Column")
        self.assertEqual(set(links), SLOTS)
        self.assertEqual(banks(links), [
            [1, 2, 0, 3],
            [4, -1, -1, -1],
            [-1, -1, -1, -1],
            [-1, -1, -1, -1],
        ])


if __name__ == "__main__":
    unittest.main()
