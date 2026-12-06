"""Model list and per-model request options for the Claude Chat bridge.

The calculator can pick any model the API key can use. Request options differ between model
generations, so `request_options` only sends what the chosen model accepts.
"""
import json
import os
import re

DEFAULT_MODEL = "claude-opus-5-5"
MAX_MODELS = 32  # the calculator keeps at most this many

# Used when the Models API cannot be reached (and in --mock mode): id, display name, max output tokens.
FALLBACK_MODELS = [
    ("claude-fable-5-2", "Claude Fable 5.2", 128000),
    ("claude-opus-5-5", "Claude Opus 5.5", 128000),
    ("claude-sonnet-5-5", "Claude Sonnet 5.5", 128000),
    ("claude-haiku-5-5", "Claude Haiku 5.5", 128000),
    ("claude-fable-5-1", "Claude Fable 5.1", 128000),
    ("claude-fable-5", "Claude Fable 5", 128000),
    ("claude-opus-5", "Claude Opus 5", 128000),
    ("claude-sonnet-5", "Claude Sonnet 5", 128000),
    ("claude-opus-4-8", "Claude Opus 4.8", 128000),
    ("claude-opus-4-7", "Claude Opus 4.7", 128000),
    ("claude-opus-4-6", "Claude Opus 4.6", 128000),
    ("claude-sonnet-4-6", "Claude Sonnet 4.6", 128000),
    ("claude-haiku-4-5", "Claude Haiku 4.5", 64000),
]

# Models that take the server-side refusal fallback (`fallbacks: "default"`).
FALLBACK_CAPABLE = {"claude-fable-5-2", "claude-fable-5-1", "claude-opus-5-5", "claude-opus-5", "claude-sonnet-5-5"}

# Old naming put the version first (claude-3-5-haiku-20241022), new naming puts it last
# (claude-opus-4-5-20251101, claude-sonnet-5-5, claude-fable-5).
_NEW = re.compile(r"^claude-([a-z]+)-(\d+)(?:-(\d{1,2}))?(?:-\d{8})?$")
_OLD = re.compile(r"^claude-(\d+)(?:-(\d{1,2}))?-([a-z]+)(?:-\d{8})?$")


def parse_model_id(model_id):
    """-> (family, version as float, base id without date) or (None, None, model_id)."""
    m = _NEW.match(model_id)
    if m:
        fam, major, minor = m.group(1), int(m.group(2)), int(m.group(3) or 0)
    else:
        m = _OLD.match(model_id)
        if not m:
            return None, None, model_id
        major, minor, fam = int(m.group(1)), int(m.group(2) or 0), m.group(3)
    base = re.sub(r"-\d{8}$", "", model_id)
    return fam, major + minor / 10.0, base


def _effort_levels(fam, ver):
    """Effort levels the model accepts, or None if it takes no effort setting."""
    if fam in ("fable", "mythos") or (ver is not None and ver >= 4.7):
        return ["low", "medium", "high", "xhigh", "max"]
    if ver is not None and ver >= 4.6:
        return ["low", "medium", "high", "max"]
    if fam == "opus" and ver == 4.5:
        return ["low", "medium", "high"]
    return None


def request_options(model_id, effort="low", web=False, fallback=True, max_tokens=16000, model_max=None):
    """Keyword arguments for client.beta.messages.stream() that this model accepts."""
    fam, ver, base = parse_model_id(model_id)
    new_gen = fam in ("fable", "mythos") or (ver is not None and ver >= 4.6)
    if model_max is None:
        model_max = 4096 if (ver is not None and ver < 3.5) else 8192 if (ver is not None and ver < 4) else None
    kw = {"model": model_id, "max_tokens": min(max_tokens, model_max) if model_max else max_tokens}
    levels = _effort_levels(fam, ver)
    if levels and effort:
        if effort not in levels:  # e.g. xhigh on a 4.6 model: closest lower level
            order = ["low", "medium", "high", "xhigh", "max"]
            effort = max((l for l in levels if order.index(l) <= order.index(effort)),
                         key=order.index, default=levels[0])
        kw["output_config"] = {"effort": effort}
    if web:
        kw["tools"] = [{"type": "web_search_20260318" if new_gen else "web_search_20250305",
                        "name": "web_search", "max_uses": 3}]
    if fallback and base in FALLBACK_CAPABLE:
        kw["betas"] = ["server-side-fallback-2026-07-01"]
        kw["fallbacks"] = "default"
    return kw


def short_name(display_name, model_id=""):
    """Name for the calculator header: 'Claude Opus 5.5' -> 'Opus 5.5'."""
    name = (display_name or model_id or "?").strip()
    if name.lower().startswith("claude "):
        name = name[7:]
    return name[:27]


def fallback_list():
    return [{"id": i, "name": short_name(n), "max_tokens": t} for i, n, t in FALLBACK_MODELS]


def fetch_models(client):
    """Models this API key can use, newest first, from the Models API."""
    out = []
    for m in client.models.list():
        mid = getattr(m, "id", "")
        if not mid.startswith("claude-"):
            continue
        out.append({"id": mid, "name": short_name(getattr(m, "display_name", None), mid),
                    "max_tokens": getattr(m, "max_tokens", None)})
        if len(out) >= MAX_MODELS:
            break
    return out


# ---------------------------------------------------------------- remembered choice

def _settings_path():
    return os.path.join(os.path.dirname(os.path.abspath(__file__)), "settings.json")


def load_saved_model(path=None):
    try:
        with open(path or _settings_path(), encoding="utf-8") as f:
            v = json.load(f).get("model")
        return v if isinstance(v, str) and v.startswith("claude-") else None
    except (OSError, ValueError, AttributeError):
        return None


def save_model(model_id, path=None):
    path = path or _settings_path()
    try:
        data = {}
        if os.path.exists(path):
            with open(path, encoding="utf-8") as f:
                data = json.load(f)
        data["model"] = model_id
        with open(path, "w", encoding="utf-8") as f:
            json.dump(data, f, indent=1)
    except (OSError, ValueError):
        pass
