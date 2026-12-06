"""Tests for the bridge (no hardware, no API calls):  python -m unittest test_bridge"""
import os
import random
import re
import sys
import time
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import charmap  # noqa: E402
import claude_bridge as B  # noqa: E402
import models as M  # noqa: E402
import protocol as P  # noqa: E402
import tempfile  # noqa: E402

# keep the tests away from a real bridge/settings.json
_TMP = tempfile.mkdtemp()
M._settings_path = lambda: os.path.join(_TMP, "settings.json")

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


class ProtocolTest(unittest.TestCase):
    def test_crc_vector(self):
        self.assertEqual(P.crc8(b"123456789"), 0xF4)  # same vector as calc/host/test_core.cpp

    def test_roundtrip_with_garbage(self):
        frames = [(P.L_TEXT, b"hello"), (P.L_END, b""), (P.L_TEXT, bytes(range(255)))]
        stream = b"\x00\xa5\x11\x5a\xa5" + b"".join(P.encode(t, p) for t, p in frames)
        d = P.Decoder()
        got = []
        for i in range(0, len(stream), 7):  # arbitrary chunking
            got += d.feed(stream[i:i + 7])
        self.assertEqual(got, frames)

    def test_corrupt_frame_rejected(self):
        f = bytearray(P.encode(P.C_TEXT, b"abc"))
        f[5] ^= 1
        d = P.Decoder()
        self.assertEqual(d.feed(bytes(f) + P.encode(P.C_PING)), [(P.C_PING, b"")])
        self.assertEqual(d.bad, 1)


class WindowsUsbHintTest(unittest.TestCase):
    def test_hints(self):
        import transports as T
        self.assertIn("no CASIO device", T.explain_windows_devices(T.parse_pnp_json("")))
        nodrv = '{"Name":"Unknown","DeviceID":"USB\\\\VID_07CF&PID_6101\\\\1","Service":null,"Status":"Error","ConfigManagerErrorCode":28}'
        self.assertIn("no driver", T.explain_windows_devices(T.parse_pnp_json(nodrv)))
        self.assertIn("6101", T.explain_windows_devices(T.parse_pnp_json(nodrv)))
        storage = '[{"Name":"Mass","DeviceID":"USB\\\\VID_07CF&PID_6102\\\\1","Service":"USBSTOR","Status":"OK","ConfigManagerErrorCode":0}]'
        self.assertIn("USB Flash", T.explain_windows_devices(T.parse_pnp_json(storage)))
        other = '{"Name":"C","DeviceID":"USB\\\\VID_07CF&PID_6101\\\\1","Service":"CASIOUSB","Status":"OK","ConfigManagerErrorCode":0}'
        self.assertIn("replace the driver", T.explain_windows_devices(T.parse_pnp_json(other)))
        self.assertIsNone(T.explain_windows_devices(None))
        self.assertIsNone(T.parse_pnp_json("not json"))


class TextTest(unittest.TestCase):
    def test_charmap_matches_font(self):
        with open(os.path.join(ROOT, "calc", "font_pack.h")) as f:
            src = f.read()
        fonts = dict((name, int(n)) for n, name in re.findall(r"\{\d+, \d+, (\d+), \d+\},  // (\w+)", src))
        self.assertEqual(len(fonts), 5)
        for name, n in fonts.items():
            want = 95 if name in ("font_title", "font_bold") else 95 + len(charmap.EXTRA)
            self.assertEqual(n, want, "regenerate calc/font_pack.h (tools/gen_font.py)")

    def test_to_calc(self):
        self.assertEqual(P.to_calc("a “b” — π"), b'a "b" \x99 \x80')
        self.assertEqual(P.to_calc("café \U0001F600!"), b"caf\x9a !")
        self.assertEqual(P.to_calc("x⁴"), b"x^4")
        self.assertTrue(all(b < 0x7F or b in charmap.BYTE_TO_UNI for b in P.to_calc("∀ℝÅ中")))
        self.assertEqual(P.from_calc(P.to_calc("√2 ≈ 1.41")), "√2 ≈ 1.41")

    def test_markdown_filter_chunking(self):
        src = "# Title\n**Bold** `code` 2*3 x_1\n- a\n  * b\n```py\nprint(1)\n```\nend __x__"
        want = "Title\nBold code 2*3 x_1\n• a\n  • b\nprint(1)\nend x"
        for seed in range(300):
            rnd = random.Random(seed)
            f = P.MarkdownFilter()
            out, i = "", 0
            while i < len(src):
                n = rnd.randint(1, 6)
                out += f.feed(src[i:i + n])
                i += n
            out += f.flush()
            self.assertEqual(out, want, seed)


class FakeTransport:
    def __init__(self):
        self.inbox = bytearray()
        self.sent = bytearray()

    def read(self, timeout_ms=50):
        data, self.inbox = bytes(self.inbox), bytearray()
        if not data:
            time.sleep(timeout_ms / 1000)
        return data

    def write(self, data):
        self.sent += data


class SessionTest(unittest.TestCase):
    def run_session(self, sess, t, until, timeout=10, ack=True):
        dec = P.Decoder()
        frames = []
        end = time.time() + timeout
        while time.time() < end:
            data = t.read(5)
            for ft, pl in sess.dec.feed(data):
                sess.handle(ft, pl)
            sess.pump_answer()
            sess.flush()
            new = dec.feed(bytes(t.sent))
            t.sent.clear()
            frames += new
            text = sum(len(pl) for ft, pl in new if ft == P.L_TEXT)
            if ack and text:
                t.inbox += P.encode(P.C_ACK, bytes([text >> 8, text & 255]))
            if until(frames):
                return frames
        self.fail("timeout; frames: %r" % frames[-5:])

    def test_mock_conversation_and_flow_control(self):
        args = B.parse_args(["--mock", "--mock-delay", "0", "--window", "64"])
        t = FakeTransport()
        s = B.Session(args, t)
        t.inbox += P.encode(P.C_HELLO, b"CPCHAT\x01\x00")
        t.inbox += P.encode(P.C_TEXT, b"What is ") + P.encode(P.C_TEXT, b"\x80?") + P.encode(P.C_SEND)
        frames = self.run_session(s, t, lambda fr: any(f == P.L_END for f, _ in fr))
        self.assertEqual(frames[0], (P.L_HELLO, b"mock bridge"))
        text = b"".join(p for f, p in frames if f == P.L_TEXT)
        self.assertIn(b'You asked: "What is \x80?"', text)
        self.assertNotIn(b"**", text)
        self.assertLessEqual(max(len(p) for f, p in frames if f == P.L_TEXT), 200)
        time.sleep(0.05)
        self.assertEqual([m["role"] for m in s.history], ["user", "assistant"])

        # second turn continues the history
        t.inbox += P.encode(P.C_TEXT, b"again") + P.encode(P.C_SEND)
        self.run_session(s, t, lambda fr: any(f == P.L_END for f, _ in fr))
        time.sleep(0.05)
        self.assertEqual(len(s.history), 4)

        # new chat clears it
        t.inbox += P.encode(P.C_NEW) + P.encode(P.C_PING)
        self.run_session(s, t, lambda fr: any(f == P.L_PONG for f, _ in fr))
        self.assertEqual(s.history, [])

    def test_window_blocks_without_ack(self):
        args = B.parse_args(["--mock", "--mock-delay", "0", "--window", "40"])
        t = FakeTransport()
        s = B.Session(args, t)
        t.inbox += P.encode(P.C_TEXT, b"hi") + P.encode(P.C_SEND)
        dec = P.Decoder()
        sent = 0
        end = time.time() + 1.0
        while time.time() < end:
            for ft, pl in s.dec.feed(t.read(5)):
                s.handle(ft, pl)
            s.pump_answer()
            s.flush()
            sent += sum(len(p) for f, p in dec.feed(bytes(t.sent)) if f == P.L_TEXT)
            t.sent.clear()
        self.assertGreater(sent, 0)
        self.assertLess(sent, 40 + 200)  # stopped at the window (plus at most one chunk)

    def test_cancel(self):
        args = B.parse_args(["--mock", "--mock-delay", "0.05"])
        t = FakeTransport()
        s = B.Session(args, t)
        t.inbox += P.encode(P.C_TEXT, b"long") + P.encode(P.C_SEND)
        self.run_session(s, t, lambda fr: any(f == P.L_TEXT for f, _ in fr))
        t.inbox += P.encode(P.C_CANCEL)
        frames = self.run_session(s, t, lambda fr: any(f == P.L_END for f, _ in fr))
        self.assertIn((P.L_END, b"Stopped"), frames)


class FakeStream:
    def __init__(self, events, final):
        self.events, self.final = events, final

    def __enter__(self):
        return self

    def __exit__(self, *a):
        return False

    def __iter__(self):
        return iter(self.events)

    def get_final_message(self):
        return self.final


class FakeMessages:
    def __init__(self, turns):
        self.turns = list(turns)
        self.calls = []

    def stream(self, **kw):
        self.calls.append(kw)
        return self.turns.pop(0)


class ClaudePathTest(unittest.TestCase):
    """Drives Answerer._claude with a stand-in client (shape of the SDK's streaming events)."""

    def test_stream_pause_turn_and_history(self):
        from types import SimpleNamespace as NS

        def ev_block(t):
            return NS(type="content_block_start", content_block=NS(type=t))

        def ev_text(x):
            return NS(type="content_block_delta", delta=NS(type="text_delta", text=x))

        turn1 = FakeStream([ev_block("thinking"), ev_block("server_tool_use"), ev_text("**Hi** ")],
                           NS(stop_reason="pause_turn", content=["block1"]))
        turn2 = FakeStream([ev_text("there \u03c0")], NS(stop_reason="end_turn", content=["block1", "block2"]))
        fake = FakeMessages([turn1, turn2])
        args = B.parse_args(["--web"])
        t = FakeTransport()
        s = B.Session(args, t)
        s.answer.client = NS(beta=NS(messages=fake))
        t.inbox += P.encode(P.C_TEXT, b"q") + P.encode(P.C_SEND)
        frames = SessionTest.run_session(self, s, t, lambda fr: any(f == P.L_END for f, _ in fr))
        text = b"".join(p for f, p in frames if f == P.L_TEXT)
        self.assertEqual(text, b"Hi there \x80")
        self.assertIn((P.L_STATUS, b"searching the web"), frames)
        kw = fake.calls[0]
        self.assertEqual(kw["model"], B.DEFAULT_MODEL)
        self.assertEqual(kw["fallbacks"], "default")
        self.assertEqual(kw["betas"], ["server-side-fallback-2026-07-01"])
        self.assertEqual(kw["output_config"], {"effort": "low"})
        self.assertEqual(kw["tools"][0]["type"], "web_search_20260318")
        # pause_turn: second call resends the paused assistant content
        self.assertEqual(fake.calls[1]["messages"][-1], {"role": "assistant", "content": ["block1"]})
        time.sleep(0.05)
        self.assertEqual(s.history, [{"role": "user", "content": "q"},
                                     {"role": "assistant", "content": ["block1", "block2"]}])

    def test_api_error_drops_question(self):
        from types import SimpleNamespace as NS

        class Boom:
            def stream(self, **kw):
                raise RuntimeError("network down")

        args = B.parse_args([])
        t = FakeTransport()
        s = B.Session(args, t)
        s.answer.client = NS(beta=NS(messages=Boom()))
        t.inbox += P.encode(P.C_TEXT, b"q") + P.encode(P.C_SEND)
        frames = SessionTest.run_session(self, s, t, lambda fr: any(f == P.L_ERROR for f, _ in fr))
        self.assertIn(b"network down", [p for f, p in frames if f == P.L_ERROR][0])
        time.sleep(0.05)
        self.assertEqual(s.history, [])


class ModelTest(unittest.TestCase):
    def test_parse_ids(self):
        self.assertEqual(M.parse_model_id("claude-opus-5-5"), ("opus", 5.5, "claude-opus-5-5"))
        self.assertEqual(M.parse_model_id("claude-3-5-haiku-20241022"), ("haiku", 3.5, "claude-3-5-haiku"))
        self.assertEqual(M.parse_model_id("claude-sonnet-4-20250514"), ("sonnet", 4.0, "claude-sonnet-4"))
        self.assertEqual(M.parse_model_id("claude-fable-5"), ("fable", 5.0, "claude-fable-5"))

    def test_request_options(self):
        o = M.request_options("claude-opus-5-5", effort="low", web=True)
        self.assertEqual(o["fallbacks"], "default")
        self.assertEqual(o["output_config"], {"effort": "low"})
        self.assertEqual(o["tools"][0]["type"], "web_search_20260318")
        o = M.request_options("claude-haiku-4-5", effort="low", web=True, max_tokens=16000, model_max=64000)
        self.assertNotIn("output_config", o)   # Haiku 4.5 rejects effort
        self.assertNotIn("fallbacks", o)
        self.assertNotIn("betas", o)
        self.assertEqual(o["tools"][0]["type"], "web_search_20250305")
        o = M.request_options("claude-opus-4-6", effort="xhigh")
        self.assertEqual(o["output_config"], {"effort": "high"})  # no xhigh before 4.7
        o = M.request_options("claude-3-haiku-20240307", max_tokens=16000)
        self.assertEqual(o["max_tokens"], 4096)
        o = M.request_options("claude-sonnet-5-5", fallback=False)
        self.assertNotIn("fallbacks", o)

    def test_saved_model(self):
        self.assertIsNone(M.load_saved_model())
        M.save_model("claude-haiku-5-5")
        self.assertEqual(M.load_saved_model(), "claude-haiku-5-5")
        self.assertEqual(B.parse_args([]).model, "claude-haiku-5-5")
        self.assertEqual(B.parse_args(["--model", "claude-opus-5-5"]).model, "claude-opus-5-5")
        os.remove(M._settings_path())

    def test_flatten_history(self):
        from types import SimpleNamespace as NS
        h = [{"role": "user", "content": "q"},
             {"role": "assistant", "content": [NS(type="thinking", thinking=""), NS(type="text", text="a1"),
                                               NS(type="server_tool_use"), NS(type="text", text=" a2")]}]
        self.assertEqual(B.flatten_history(h), [{"role": "user", "content": "q"},
                                                {"role": "assistant", "content": "a1 a2"}])

    def test_list_and_choose_model(self):
        from types import SimpleNamespace as NS
        listed = [NS(id="claude-opus-5-5", display_name="Claude Opus 5.5", max_tokens=128000),
                  NS(id="claude-haiku-4-5", display_name="Claude Haiku 4.5", max_tokens=64000)]
        ev = NS(type="content_block_delta", delta=NS(type="text_delta", text="ok"))
        fake = FakeMessages([FakeStream([ev], NS(stop_reason="end_turn", content=[NS(type="text", text="ok")]))])
        args = B.parse_args([])
        t = FakeTransport()
        s = B.Session(args, t)
        s.history = [{"role": "user", "content": "earlier"},
                     {"role": "assistant", "content": [NS(type="thinking"), NS(type="text", text="before")]}]
        s.answer.client = NS(models=NS(list=lambda: listed), beta=NS(messages=fake))
        t.inbox += P.encode(P.C_MODELS)
        frames = SessionTest.run_session(self, s, t, lambda fr: sum(f == P.L_MODEL for f, _ in fr) == 2)
        entries = [p for f, p in frames if f == P.L_MODEL]
        self.assertEqual(entries[0], bytes([0, 2, 1]) + b"claude-opus-5-5\0Opus 5.5")
        self.assertEqual(entries[1], bytes([1, 2, 0]) + b"claude-haiku-4-5\0Haiku 4.5")
        t.inbox += P.encode(P.C_MODEL, b"claude-haiku-4-5")
        frames = SessionTest.run_session(self, s, t, lambda fr: (P.L_HELLO, b"Haiku 4.5") in fr)
        self.assertEqual(M.load_saved_model(), "claude-haiku-4-5")
        t.inbox += P.encode(P.C_TEXT, b"q") + P.encode(P.C_SEND)
        SessionTest.run_session(self, s, t, lambda fr: any(f == P.L_END for f, _ in fr))
        kw = fake.calls[0]
        self.assertEqual(kw["model"], "claude-haiku-4-5")
        self.assertNotIn("fallbacks", kw)
        self.assertNotIn("output_config", kw)
        self.assertEqual(kw["messages"][1], {"role": "assistant", "content": "before"})  # flattened
        os.remove(M._settings_path())


if __name__ == "__main__":
    unittest.main()
