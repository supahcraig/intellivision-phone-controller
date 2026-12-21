"""Host bridge that pushes the running game's title to the touchscreen controller.  python3 -I tests/test_screen_push.py"""
import asyncio, os, sys, unittest

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "bridge"))
from screen_push import encode_title, run  # noqa: E402


class FakeTransport:
    """Records connects and writes; fails the Nth write when told to."""
    def __init__(self, fail_write_at=None):
        self.connects = 0; self.writes = []; self.fail_write_at = fail_write_at; self.closed = 0
    async def connect(self): self.connects += 1; return True
    async def write(self, data):
        if self.fail_write_at is not None and len(self.writes) == self.fail_write_at:
            self.fail_write_at = None; raise ConnectionError("link lost")
        self.writes.append(data)
    async def close(self): self.closed += 1


def games(*titles):
    it = iter(titles)
    return lambda: next(it)


class Encode(unittest.TestCase):
    def test_encode_empty(self):
        self.assertEqual(encode_title(None), b""); self.assertEqual(encode_title(""), b"")

    def test_encode_truncates_64(self):
        self.assertEqual(len(encode_title("x" * 100)), 64)

    def test_encode_cuts_on_character_boundary(self):
        b = encode_title("é" * 40)                 # 80 bytes of 2-byte characters
        self.assertEqual(len(b), 64); b.decode("utf-8")


class Push(unittest.TestCase):
    def test_pushes_on_change_only(self):
        t = FakeTransport()
        asyncio.run(run(poll_s=0, transport=t, game_fn=games("A", "A", "B"), log=lambda *_: None, polls=3))
        self.assertEqual(t.writes, [b"A", b"B"])
        self.assertEqual(t.connects, 1)

    def test_reconnects_after_disconnect(self):
        t = FakeTransport(fail_write_at=1)        # the second write fails once
        asyncio.run(run(poll_s=0, transport=t, game_fn=games("A", "B", "B"), log=lambda *_: None, polls=3, backoff_s=0))
        self.assertEqual(t.connects, 2)
        self.assertEqual(t.writes, [b"A", b"B"])  # the lost title is re-sent after reconnecting

    def test_game_lookup_error_is_skipped(self):
        t = FakeTransport(); calls = iter([Exception("osascript timed out"), "A"])
        def flaky():
            v = next(calls)
            if isinstance(v, Exception): raise v
            return v
        asyncio.run(run(poll_s=0, transport=t, game_fn=flaky, log=lambda *_: None, polls=2))
        self.assertEqual(t.writes, [b"A"])

    def test_no_game_sends_empty_title_once(self):
        # Spec: an empty title means "no game", the controller shows the plain keypad.
        t = FakeTransport()
        asyncio.run(run(poll_s=0, transport=t, game_fn=games(None, None, "A", None), log=lambda *_: None, polls=4))
        self.assertEqual(t.writes, [b"", b"A", b""])


if __name__ == "__main__":
    unittest.main()
