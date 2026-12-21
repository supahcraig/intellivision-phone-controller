"""Asset tool tests.  ~/.platformio/penv/bin/python -I tools/test_make_overlays.py"""
import json, os, sys, tempfile, unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from PIL import Image  # noqa: E402
import make_overlays as mo  # noqa: E402

GRID_PX = {"cols": [44, 124, 206, 291], "rows": [136, 229, 338, 429, 494]}
GRID_FR = {"cols": [0.11, 0.37, 0.62, 0.89], "rows": [0.26, 0.44, 0.63, 0.8, 0.92]}


class Helpers(unittest.TestCase):
    def test_slug(self):
        self.assertEqual(mo.slug("TRON - Deadly Discs"), "tron-deadly-discs")
        self.assertEqual(mo.slug("  B-17 Bomber! "), "b-17-bomber")

    def test_slug_fits_littlefs_name_limit(self):
        # LittleFS names are at most 32 chars; the longest file is "<slug>-side.jpg" (+9).
        s = mo.slug("Advanced Dungeons & Dragons: Treasure of Tarmin")
        self.assertLessEqual(len(s) + len("-side.jpg"), 32)
        self.assertFalse(s.endswith("-"))

    def test_crop_box_pixels(self):
        self.assertEqual(mo.crop_box(GRID_PX, (338, 538)), (44, 136, 291, 494))

    def test_crop_box_fractions(self):
        self.assertEqual(mo.crop_box(GRID_FR, (300, 500)), (33, 130, 267, 460))

    def test_fit_multiple_of_4(self):
        self.assertEqual(mo.fit((247, 358)), (272, 400))   # floor(247*400/358)=275 -> down to 272

    def test_fit_wide_image(self):
        self.assertEqual(mo.fit((800, 400)), (320, 160))

    def test_grid_fractions_edges(self):
        g = mo.grid_fractions(GRID_PX, (44, 136, 291, 494))
        self.assertAlmostEqual(g["cols"][0], 0.0)
        self.assertAlmostEqual(g["cols"][3], 1.0)
        self.assertAlmostEqual(g["rows"][4], 1.0)
        self.assertAlmostEqual(g["cols"][1], (124 - 44) / (291 - 44))


class Build(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.images = os.path.join(self.tmp, "overlays"); os.makedirs(self.images)
        self.out = os.path.join(self.tmp, "data")
        Image.new("RGB", (338, 538), (200, 30, 30)).save(os.path.join(self.images, "bomb-900.jpg"))

    def test_build_writes_index_and_jpeg(self):
        db = {"default_grid": GRID_FR, "games": [
            {"titles": ["Bomb Squad"], "url": "https://x/bomb-900.jpg", "grid": GRID_PX,
             "side": {"top": "Circuit", "bl": "Work Tool", "br": "Drop"}}]}
        games = mo.build(db, self.images, self.out, fetch=lambda url, dest: self.fail("no fetch expected"))
        idx = json.load(open(os.path.join(self.out, "index.json")))
        self.assertEqual(len(idx["games"]), 1)
        g = idx["games"][0]
        self.assertEqual(g["titles"], ["Bomb Squad"])
        self.assertEqual(g["file"], "bomb-squad.jpg")
        self.assertEqual(g["side"], {"top": "Circuit", "bl": "Work Tool", "br": "Drop"})
        self.assertEqual(g["labels"], [])
        img = Image.open(os.path.join(self.out, g["file"]))
        self.assertEqual(img.format, "JPEG")
        self.assertEqual(img.size, (g["w"], g["h"]))
        self.assertEqual(g["w"] % 4, 0)
        self.assertEqual(g["h"], 400)
        self.assertEqual(len(g["grid"]["cols"]), 4)
        self.assertEqual(len(g["grid"]["rows"]), 5)
        self.assertEqual(games, idx["games"])

    def test_build_uses_default_grid_when_missing(self):
        db = {"default_grid": GRID_FR, "games": [{"titles": ["Night Stalker"], "image": "overlays/bomb-900.jpg"}]}
        games = mo.build(db, self.images, self.out, fetch=None)
        self.assertAlmostEqual(games[0]["grid"]["cols"][0], 0.0)
        self.assertAlmostEqual(games[0]["grid"]["rows"][4], 1.0)
        self.assertIsNone(games[0]["side"])

    def test_build_downloads_missing(self):
        calls = []
        def fetch(url, dest):
            calls.append(url)
            Image.new("RGB", (338, 538), (0, 0, 0)).save(dest)
        db = {"default_grid": GRID_FR, "games": [{"titles": ["Utopia"], "url": "https://x/utop-910.jpg"}]}
        games = mo.build(db, self.images, self.out, fetch=fetch)
        self.assertEqual(calls, ["https://x/utop-910.jpg"])
        self.assertTrue(os.path.exists(os.path.join(self.images, "utop-910.jpg")))
        self.assertEqual(games[0]["file"], "utopia.jpg")

    def test_build_renders_side_strip_per_game(self):
        db = {"default_grid": GRID_FR, "games": [
            {"titles": ["Bomb Squad"], "image": "overlays/bomb-900.jpg",
             "side": {"top": "Circuit / Speed Up", "bl": "Work Tool", "br": "Drop"}}]}
        games = mo.build(db, self.images, self.out, fetch=None)
        self.assertEqual(games[0]["side_file"], "bomb-squad-side.jpg")
        img = Image.open(os.path.join(self.out, "bomb-squad-side.jpg"))
        self.assertEqual((img.format, img.size), ("JPEG", (320, 80)))

    def test_build_renders_defaults(self):
        db = {"default_grid": GRID_FR, "games": [{"titles": ["Night Stalker"], "image": "overlays/bomb-900.jpg"}]}
        games = mo.build(db, self.images, self.out, fetch=None)
        self.assertIsNone(games[0]["side_file"])
        kp = Image.open(os.path.join(self.out, "keypad-default.jpg"))
        self.assertEqual((kp.format, kp.size), ("JPEG", (272, 400)))
        sd = Image.open(os.path.join(self.out, "side-default.jpg"))
        self.assertEqual((sd.format, sd.size), ("JPEG", (320, 80)))

    def test_build_skips_game_without_image(self):
        db = {"default_grid": GRID_FR, "games": [{"titles": ["Ghost"]}]}
        games = mo.build(db, self.images, self.out, fetch=None)
        self.assertEqual(games, [])


if __name__ == "__main__":
    unittest.main()
