"""Pi backend (jzIntv keys via uinput) and RetroPie game detection.  python3 -I tests/test_pi.py"""
import json, os, re, sys, unittest

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, HERE)
import keys_uinput as ku  # noqa: E402
import server  # noqa: E402

PI_ROMS = ["Advanced Dungeons and Dragons (1982) (Mattel).int", "Armor Battle (1978) (Mattel).int",
           "Astrosmash (1981) (Mattel).int", "B-17 Bomber (1981) (Mattel) [!].int",
           "Bomb Squad (1982) (Mattel) [!].int", "Microsurgeon (1982)(Imagic).bin",
           "Night Stalker (1982) (Mattel).int", "Snafu (1981) (Mattel).int", "Sub Hunt (1981) (Mattel).int",
           "TRON - Deadly Discs (1981)(Mattel).bin", "Utopia (1981) (Mattel).int"]


def norm(s):   # same as index.html's norm()
    return re.sub(r"[^a-z0-9]+", " ", s.lower()).strip()


class Heading(unittest.TestCase):
    def test_eight_directions(self):
        self.assertEqual(ku.heading({"up"}), "n")
        self.assertEqual(ku.heading({"up", "right"}), "ne")
        self.assertEqual(ku.heading({"down", "left"}), "sw")
        self.assertEqual(ku.heading({"left"}), "w")

    def test_centred_and_contradictory(self):
        self.assertIsNone(ku.heading(set()))
        self.assertIsNone(ku.heading({"up", "down"}))
        self.assertEqual(ku.heading({"up", "down", "right"}), "e")


class DiscKeys(unittest.TestCase):
    """A diagonal is one jzIntv key; changing direction releases the old key before pressing the new one."""
    def setUp(self):
        self.events, self._emit = [], ku._emit
        ku._emit = lambda code, down: self.events.append((code, down))
        ku._dirs = {1: set(), 2: set()}; ku._disc_key = {1: None, 2: None}

    def tearDown(self):
        ku._emit = self._emit

    def test_up_then_right_is_n_then_ne(self):
        ku.key("up", True, 1); ku.key("right", True, 1)
        self.assertEqual(self.events, [(ku.KEY["i"], True), (ku.KEY["i"], False), (ku.KEY["o"], True)])

    def test_release_all_lifts_the_disc_key(self):
        ku.key("down", True, 2); ku.key("down", False, 2)
        self.assertEqual(self.events, [(ku.KEY["x"], True), (ku.KEY["x"], False)])

    def test_players_use_separate_keys(self):
        ku.key("5", True, 1); ku.key("5", True, 2)
        self.assertEqual(self.events, [(ku.KEY["kp5"], True), (ku.KEY["5"], True)])

    def test_every_phone_key_is_mapped_for_both_players(self):
        for p in (1, 2):
            self.assertEqual(set(ku.BUTTONS[p]), server.KEYPAD)
            self.assertEqual(len(set(ku.BUTTONS[p].values())), 15)

    def test_unknown_key_raises(self):
        with self.assertRaises(KeyError): ku.key("start", True, 1)


class RomTitles(unittest.TestCase):
    def test_strips_tags_and_extension(self):
        self.assertEqual(server.rom_title("/home/pi/RetroPie/roms/intellivision/B-17 Bomber (1981) (Mattel) [!].int\n"),
                         "B-17 Bomber")
        self.assertEqual(server.rom_title("TRON - Deadly Discs (1981)(Mattel).bin"), "TRON - Deadly Discs")

    def test_every_pi_rom_with_a_card_finds_it(self):
        db = json.load(open(os.path.join(HERE, "overlays.json")))
        titles = [norm(t) for g in db["games"] for t in g["titles"]]
        missing = [r for r in PI_ROMS if not any(t and (t in norm(server.rom_title(r)) or norm(server.rom_title(r)) in t)
                                                 for t in titles)]
        self.assertEqual(missing, ["Armor Battle (1978) (Mattel).int", "Snafu (1981) (Mattel).int"])  # no cards yet


if __name__ == "__main__":
    unittest.main(verbosity=1)
