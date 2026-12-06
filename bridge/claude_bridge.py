#!/usr/bin/env python3
"""Laptop side of Claude Chat for the Casio fx-CP400.

The calculator sends the question over USB (or serial); this program asks Claude through
the Anthropic API and streams the answer back, token by token.

    python claude_bridge.py                 # USB, Claude Opus 5.5
    python claude_bridge.py --model claude-sonnet-5-5
    python claude_bridge.py --probe         # list CASIO USB devices and endpoints
    python claude_bridge.py --mock          # no API calls, canned answers (test the link)
    python claude_bridge.py --transport tcp # talk to the host simulator (calc/host)
    python claude_bridge.py --transport serial --port COM5   # 3-pin link cable

Credentials: `ant auth login` or ANTHROPIC_API_KEY (see docs/SETUP.md).
"""
import argparse
import os
import queue
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import models as M  # noqa: E402
import protocol as P  # noqa: E402
from transports import (CASIO_VID, SerialTransport, TcpTransport, TransportClosed,  # noqa: E402
                        TransportUnavailable, UsbTransport, describe_usb)

DEFAULT_MODEL = M.DEFAULT_MODEL

SYSTEM_PROMPT = """\
You are Claude, chatting with someone through a Casio fx-CP400 graphing calculator. Their \
messages are typed on a small touch keyboard, so expect short questions and typos. Your answer \
streams onto a 320x528 screen that fits about 36 characters per line and 20 lines.

How to write for this screen:
- Plain text only: no Markdown (no **bold**, headings, tables, or code fences), no LaTeX, no emoji.
- Write math inline, e.g. x^2 + 3x - 4 = 0, sqrt(2), (a+b)/c, sin(x), f'(x). You may use these \
symbols, which the calculator can display: π √ ° ² ³ ≤ ≥ ≠ \
≈ × ÷ θ ∞ Δ ± → α β λ μ σ Σ ∫.
- Lead with the answer, then give only the explanation that is needed. Use short paragraphs, and \
start list items with "- ". For worked math, put one step per line.
- Be friendly and direct."""


def log(*a):
    print(time.strftime("%H:%M:%S"), *a, flush=True)


# ---------------------------------------------------------------- answer generation (worker thread)

class Answerer:
    """Produces one answer in a background thread; events go to self.events."""

    def __init__(self, args):
        self.args = args
        self.client = None
        self.events = queue.Queue()
        self.cancel = threading.Event()
        self.thread = None
        self.final_content = None

    def _client(self):
        if self.client is None:
            try:
                import anthropic
            except ImportError:
                raise RuntimeError("anthropic is not installed: pip install anthropic")
            self.client = anthropic.Anthropic()
        return self.client

    def busy(self):
        return self.thread is not None and self.thread.is_alive()

    def start(self, history, on_done):
        self.cancel = threading.Event()
        self.events = queue.Queue()
        self.thread = threading.Thread(target=self._run, args=(history, on_done, self.cancel, self.events),
                                       daemon=True)
        self.thread.start()

    def stop(self):
        self.cancel.set()

    # -- worker
    def _run(self, history, on_done, cancel, events):
        md = P.MarkdownFilter()
        parts = []

        def emit_text(t):
            parts.append(t)
            clean = md.feed(t)
            if clean:
                events.put(("text", clean))

        result = None
        failed = False
        self.final_content = None
        try:
            if self.args.mock:
                self._mock(history, emit_text, cancel)
            else:
                result = self._claude(history, emit_text, cancel, events)
            tail = md.flush()
            if tail:
                events.put(("text", tail))
            note = "Stopped" if cancel.is_set() else ""
            if result == "refusal":
                note = "Claude declined to answer this one."
            elif result == "max_tokens":
                note = "(answer cut off - too long)"
            events.put(("end", note))
        except Exception as e:  # report every failure on the calculator
            failed = True
            events.put(("error", self._describe_error(e)))
        finally:
            on_done("".join(parts), cancel.is_set(), failed)

    def _describe_error(self, e):
        name = e.__class__.__name__
        try:
            import anthropic
            if isinstance(e, anthropic.AuthenticationError):
                return "API key missing or invalid. Run `ant auth login` or set ANTHROPIC_API_KEY on the laptop."
            if isinstance(e, anthropic.PermissionDeniedError):
                return "This API key cannot use that model."
            if isinstance(e, anthropic.NotFoundError):
                return f"Model not found: {self.args.model}"
            if isinstance(e, anthropic.RateLimitError):
                return "Rate limited by the API. Wait a moment and try again."
            if isinstance(e, anthropic.APIStatusError):
                return f"API error {e.status_code}: {getattr(e, 'message', str(e))[:150]}"
            if isinstance(e, anthropic.APIConnectionError):
                return "Laptop cannot reach the Anthropic API (internet?)."
        except ImportError:
            pass
        log("error:", repr(e))
        return f"{name}: {str(e)[:160]}"

    def _mock(self, history, emit_text, cancel):
        q = history[-1]["content"] if history else ""
        reply = (f"You asked: \"{q}\"\n\n"
                 "This is a **mock answer** from the bridge, so no API call was made. "
                 "It streams word by word to show how a real reply looks.\n\n"
                 "Some math: x² + 2x + 1 = (x + 1)², √2 ≈ 1.414, πr², 30°.\n"
                 "- first point\n- second point\n\nRun without --mock to talk to Claude.")
        for word in reply.split(" "):
            if cancel.is_set():
                return
            emit_text(word + " ")
            time.sleep(self.args.mock_delay)

    def _claude(self, history, emit_text, cancel, events):
        client = self._client()
        a = self.args
        messages = list(history)
        kwargs = M.request_options(a.model, effort=a.effort, web=a.web, fallback=not a.no_fallback,
                                   max_tokens=a.max_tokens, model_max=a.model_max_tokens)
        kwargs["system"] = a.system
        api = client.beta.messages

        for _ in range(4):  # loop only for pause_turn (long server-tool turns)
            try:
                manager = api.stream(messages=messages, **kwargs)
            except TypeError:
                if "fallbacks" not in kwargs:
                    raise
                # an older SDK without the `fallbacks` keyword: send it as a raw body field
                kwargs.setdefault("extra_body", {})["fallbacks"] = kwargs.pop("fallbacks")
                manager = api.stream(messages=messages, **kwargs)
            with manager as stream:
                for event in stream:
                    if cancel.is_set():
                        return "cancelled"
                    et = event.type
                    if et == "content_block_start":
                        bt = event.content_block.type
                        if bt == "server_tool_use":
                            events.put(("status", "searching the web"))
                        elif bt == "thinking":
                            events.put(("status", "thinking"))
                    elif et == "content_block_delta" and event.delta.type == "text_delta":
                        emit_text(event.delta.text)
                final = stream.get_final_message()
            if final.stop_reason == "pause_turn":
                messages = messages + [{"role": "assistant", "content": final.content}]
                continue
            self.final_content = final.content
            return final.stop_reason
        return "end_turn"


# ---------------------------------------------------------------- session with one calculator

def flatten_history(history):
    """Text-only copy of the conversation, so it can continue on a different model
    (thinking and server-tool blocks of one model are not valid input for every other model)."""
    out = []
    for msg in history:
        content = msg["content"]
        if not isinstance(content, str):
            parts = []
            for block in content:
                btype = getattr(block, "type", None) or (block.get("type") if isinstance(block, dict) else None)
                if btype == "text":
                    parts.append(getattr(block, "text", None) or (block.get("text", "") if isinstance(block, dict) else ""))
            content = "".join(parts).strip() or "(no answer)"
        out.append({"role": msg["role"], "content": content})
    return out


class Session:
    def __init__(self, args, transport):
        self.args = args
        self.t = transport
        self.dec = P.Decoder()
        self.history = []          # Anthropic messages
        self.pending_user = bytearray()
        self.answer = Answerer(args)
        self.unacked = 0
        self.last_ack = time.time()
        self.outbuf = bytearray()
        self.lock = threading.Lock()
        self.streaming = False
        self.awaiting_record = False
        self.models = None          # cached model list (dicts: id, name, max_tokens)
        self.models_loading = False
        self.models_wanted = False  # the calculator is waiting for the list

    def send(self, ftype, payload=b""):
        self.outbuf += P.encode(ftype, payload)

    def flush(self):
        if self.outbuf:
            data = bytes(self.outbuf)
            self.outbuf.clear()
            if self.args.hexdump:
                log(">>", data.hex(" "))
            self.t.write(data)

    # -- answer bookkeeping
    def _answer_done(self, text, cancelled, failed):
        # runs on the worker thread: record the assistant turn for the next question
        with self.lock:
            final = self.answer.final_content
            if failed and not text:
                # forget the unanswered question so the history stays user/assistant alternating
                if self.history and self.history[-1]["role"] == "user":
                    self.history.pop()
            elif not cancelled and final is not None:
                self.history.append({"role": "assistant", "content": final})
            elif text:
                self.history.append({"role": "assistant", "content": text})
            else:
                self.history.append({"role": "assistant", "content": "(no answer)"})
            self.answer.final_content = None

    def handle(self, ftype, payload):
        if ftype == P.C_HELLO:
            fresh = len(payload) < 8 or payload[7] == 0
            if fresh and self.history:
                log("calculator started a new conversation")
                self._reset()
            self.send(P.L_HELLO, P.to_calc(self.args.display_name))
            log("calculator connected" + (" (new chat)" if fresh else " (continuing chat)"))
        elif ftype == P.C_PING:
            self.send(P.L_PONG)
        elif ftype == P.C_TEXT:
            self.pending_user += payload
        elif ftype == P.C_SEND:
            question = P.from_calc(bytes(self.pending_user)).strip()
            self.pending_user.clear()
            if self.answer.busy():
                if self.streaming:  # still answering: stop it; otherwise let it record its answer
                    self.answer.stop()
                self.answer.thread.join(timeout=5)
            if not question:
                self.send(P.L_ERROR, b"Empty message")
                return
            log("you   >", question)
            with self.lock:
                self.history.append({"role": "user", "content": question})
                hist = list(self.history)
            self.unacked = 0
            self.last_ack = time.time()
            self.streaming = True
            print(time.strftime("%H:%M:%S"), "claude>", end=" ", flush=True)
            self.answer.start(hist, self._answer_done)
        elif ftype == P.C_NEW:
            self._reset()
            log("new chat")
        elif ftype == P.C_CANCEL:
            if self.answer.busy():
                self.answer.stop()
                log("answer stopped by the calculator")
        elif ftype == P.C_MODELS:
            self.models_wanted = True
            if self.models is None and not self.models_loading:
                self.models_loading = True
                threading.Thread(target=self._load_models, daemon=True).start()
        elif ftype == P.C_MODEL:
            self._choose_model(payload.decode("ascii", "replace").strip("\0 "))
        elif ftype == P.C_ACK:
            if len(payload) >= 2:
                self.unacked = max(0, self.unacked - ((payload[0] << 8) | payload[1]))
                self.last_ack = time.time()

    # -- model selection
    def _load_models(self):
        """Worker thread: fetch the model list once (the Models API, or the built-in list)."""
        models = None
        if not self.args.mock:
            try:
                models = M.fetch_models(self.answer._client())
                log(f"{len(models)} models available to this API key")
            except Exception as e:  # no network, old SDK, no key: offer the built-in list
                log("could not list models from the API, using the built-in list:", self.answer._describe_error(e))
        if not models:
            models = M.fallback_list()
        if not any(m["id"] == self.args.model for m in models):
            models.insert(0, {"id": self.args.model, "name": self.args.display_name, "max_tokens": None})
        self.models = models[:M.MAX_MODELS]
        self.models_loading = False

    def send_models(self):
        if not self.models_wanted or self.models is None:
            return
        self.models_wanted = False
        n = len(self.models)
        for i, m in enumerate(self.models):
            self.send(P.L_MODEL, P.model_entry(i, n, m["id"] == self.args.model, m["id"], m["name"]))

    def _choose_model(self, model_id):
        if not model_id.startswith("claude-"):
            self.send(P.L_ERROR, b"Unknown model")
            return
        entry = next((m for m in (self.models or []) if m["id"] == model_id), None)
        self.args.model = model_id
        self.args.model_max_tokens = entry["max_tokens"] if entry else None
        name = entry["name"] if entry else model_id
        self.args.display_name = f"{name} (mock)" if self.args.mock else name
        with self.lock:
            self.history = flatten_history(self.history)
        if not self.args.mock:
            M.save_model(model_id)
        self.send(P.L_HELLO, P.to_calc(self.args.display_name))
        log(f"model changed to {model_id} (used from the next question)")

    def _reset(self):
        if self.answer.busy():
            self.answer.stop()
            self.answer.thread.join(timeout=5)
        with self.lock:
            self.history = []
        self.pending_user.clear()
        self.streaming = False

    def pump_answer(self):
        """Move worker output to the calculator, respecting its receive window."""
        self.send_models()
        if not self.streaming:
            return
        # if ACKs stop arriving, do not stall forever
        if self.unacked >= self.args.window and time.time() - self.last_ack > 3:
            log("(no ACK from calculator for 3 s, continuing)")
            self.unacked = 0
            self.last_ack = time.time()
        q = self.answer.events
        while self.unacked < self.args.window:
            try:
                kind, value = q.get_nowait()
            except queue.Empty:
                return
            if kind == "text":
                data = P.to_calc(value)
                print(value, end="", flush=True)
                for i in range(0, len(data), 200):
                    part = data[i:i + 200]
                    self.send(P.L_TEXT, part)
                    self.unacked += len(part)
            elif kind == "status":
                self.send(P.L_STATUS, P.to_calc(value))
            elif kind == "end":
                print(flush=True)
                if value:
                    log("note:", value)
                self.send(P.L_END, P.to_calc(value))
                self.streaming = False
                return
            elif kind == "error":
                print(flush=True)
                log("error:", value)
                self.send(P.L_ERROR, P.to_calc(value))
                self.streaming = False
                return

    def run(self):
        while True:
            data = self.t.read(20 if self.streaming else 50)
            if data:
                if self.args.hexdump:
                    log("<<", data.hex(" "))
                for ftype, payload in self.dec.feed(data):
                    self.handle(ftype, payload)
            self.pump_answer()
            self.flush()


# ---------------------------------------------------------------- main

def parse_args(argv=None):
    ap = argparse.ArgumentParser(description="Claude chat bridge for the Casio fx-CP400")
    ap.add_argument("--transport", choices=["usb", "serial", "tcp"], default="usb")
    ap.add_argument("--port", help="serial port for --transport serial (COM5, /dev/ttyUSB0)")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--tcp-port", type=int, default=7878, help="port for --transport tcp")
    ap.add_argument("--usb-vid", type=lambda s: int(s, 16), default=CASIO_VID, help="hex, default 07cf")
    ap.add_argument("--usb-pid", type=lambda s: int(s, 16), default=None, help="hex, default: any")
    ap.add_argument("--usb-interface", type=int, default=None)
    ap.add_argument("--probe", action="store_true", help="list CASIO USB devices and exit")
    ap.add_argument("--model", default=None,
                    help="model id (default: the one last picked on the calculator, else claude-opus-5-5)")
    ap.add_argument("--effort", default="low", choices=["low", "medium", "high", "xhigh", "max"],
                    help="reasoning effort (low = fastest answers)")
    ap.add_argument("--max-tokens", type=int, default=16000)
    ap.add_argument("--web", action="store_true", help="let Claude search the web")
    ap.add_argument("--no-fallback", action="store_true",
                    help="do not send the server-side refusal fallback option")
    ap.add_argument("--system-file", help="replace the system prompt with this file's text")
    ap.add_argument("--mock", action="store_true", help="canned answers, no API calls")
    ap.add_argument("--mock-delay", type=float, default=0.04)
    ap.add_argument("--window", type=int, default=512, help="max unacknowledged answer bytes in flight")
    ap.add_argument("--hexdump", action="store_true", help="log every byte on the link")
    a = ap.parse_args(argv)
    a.system = open(a.system_file, encoding="utf-8").read() if a.system_file else SYSTEM_PROMPT
    a.model = a.model or os.environ.get("CPCHAT_MODEL") or M.load_saved_model() or DEFAULT_MODEL
    a.model_max_tokens = None
    pretty = {m["id"]: m["name"] for m in M.fallback_list()}
    a.display_name = "mock bridge" if a.mock else pretty.get(a.model, a.model)
    return a


def make_transport(a):
    if a.transport == "usb":
        return UsbTransport(a.usb_vid, a.usb_pid, a.usb_interface)
    if a.transport == "serial":
        return SerialTransport(a.port, a.baud)
    return TcpTransport(a.tcp_port)


def main(argv=None):
    a = parse_args(argv)
    if a.probe:
        print(describe_usb())
        return
    if not a.mock:
        try:
            import anthropic  # noqa: F401
        except ImportError:
            sys.exit("anthropic is not installed: pip install -r requirements.txt (or use --mock)")
    log(f"Claude Chat bridge - model {a.model if not a.mock else '(mock)'}, transport {a.transport}")
    t = make_transport(a)
    last_msg = None
    while True:
        try:
            desc = t.open()
        except TransportUnavailable as e:
            if str(e) != last_msg:
                log("waiting:", e)
                last_msg = str(e)
            time.sleep(1)
            continue
        last_msg = None
        log("link up:", desc)
        session = Session(a, t)
        try:
            session.run()
        except TransportClosed as e:
            log("link lost:", e)
            session._reset()
        finally:
            t.close()
        time.sleep(0.5)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print()
