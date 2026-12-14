"""Admin save endpoint: validation, localhost-only, unknown fields kept.  python3 -I tests/test_admin.py"""
import json, os, sys, tempfile, unittest

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, HERE)
import server  # noqa: E402

GOOD = {
    "_comment": "keep me",
    "default_grid": {"cols": [0.11, 0.37, 0.62, 0.89], "rows": [0.26, 0.44, 0.63, 0.8, 0.92]},
    "games": [
        {"titles": ["Bomb Squad"], "url": "https://example.com/bomb-900.jpg",
         "grid": {"cols": [44, 124, 206, 291], "rows": [136, 229, 338, 429, 494]},
         "side": {"top": "Circuit", "bl": "Work Tool", "br": "Drop"}, "labels": ["0"], "future_field": 7},
        {"titles": ["Night Stalker"], "url": "https://example.com/ntsk-900.jpg"},
    ],
}


def game(**kw):
    db = json.loads(json.dumps(GOOD)); db["games"][0].update(kw); return db


class Validate(unittest.TestCase):
    def test_valid_db_passes(self):
        self.assertEqual(server.validate_db(GOOD), [])

    def test_rejects_bad_grid(self):
        self.assertTrue(server.validate_db(game(grid={"cols": [1, 2, 3], "rows": [1, 2, 3, 4, 5]})))
        self.assertTrue(server.validate_db(game(grid={"cols": [1, 2, 3, 4], "rows": [5, 4, 3, 2, 1]})))

    def test_rejects_bad_url(self):
        self.assertTrue(server.validate_db(game(url="ftp://x/y.jpg")))

    def test_rejects_titles_not_list(self):
        self.assertTrue(server.validate_db(game(titles="Bomb Squad")))

    def test_rejects_game_without_card(self):
        db = json.loads(json.dumps(GOOD)); db["games"][1] = {"titles": ["X"]}
        self.assertTrue(server.validate_db(db))


class Save(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.path = os.path.join(self.tmp.name, "overlays.json")
        with open(self.path, "w") as f: json.dump({"games": []}, f)
        self._orig = server.OVERLAY_JSON; server.OVERLAY_JSON = self.path

    def tearDown(self):
        server.OVERLAY_JSON = self._orig; self.tmp.cleanup()

    def stored(self):
        with open(self.path) as f: return json.load(f)

    def test_post_from_lan_forbidden(self):
        status, _ = server.handle_save("192.168.1.96", json.dumps(GOOD).encode())
        self.assertEqual(status, 403)
        self.assertEqual(self.stored(), {"games": []})

    def test_post_localhost_writes_and_keeps_unknown_fields(self):
        status, body = server.handle_save("127.0.0.1", json.dumps(GOOD).encode())
        self.assertEqual((status, body), (200, {"ok": True}))
        got = self.stored()
        self.assertEqual(got["_comment"], "keep me")
        self.assertEqual(got["games"][0]["future_field"], 7)
        self.assertNotIn("image", got["games"][1])          # url-only stays url-only

    def test_ipv6_localhost_allowed(self):
        self.assertEqual(server.handle_save("::1", json.dumps(GOOD).encode())[0], 200)

    def test_bad_body_400_file_unchanged(self):
        for body in (b"not json", json.dumps(game(grid={"cols": [1], "rows": []})).encode(), b"x" * 1_100_000):
            status, out = server.handle_save("127.0.0.1", body)
            self.assertEqual(status, 400); self.assertTrue(out["errors"])
        self.assertEqual(self.stored(), {"games": []})


if __name__ == "__main__":
    unittest.main()
