"""Character set shared by the calculator font and the laptop bridge.

The calculator font covers printable ASCII (0x20-0x7E) plus the extra glyphs
below, which travel over the link as single bytes 0x80 and up. Everything else
is transliterated to ASCII by the bridge before it is sent.

tools/gen_font.py reads EXTRA to build calc/font_data.h, so the byte values
here and on the calculator always match. Append new symbols at the end only.
"""

# byte value -> unicode character (rendered on the calculator)
EXTRA = [
    "π",  # 0x80 pi
    "√",  # 0x81 square root
    "°",  # 0x82 degree
    "²",  # 0x83 superscript 2
    "³",  # 0x84 superscript 3
    "≤",  # 0x85 <=
    "≥",  # 0x86 >=
    "≠",  # 0x87 !=
    "≈",  # 0x88 approx
    "•",  # 0x89 bullet
    "×",  # 0x8A times
    "÷",  # 0x8B divide
    "θ",  # 0x8C theta
    "∞",  # 0x8D infinity
    "Δ",  # 0x8E Delta
    "±",  # 0x8F plus-minus
    "→",  # 0x90 right arrow
    "α",  # 0x91 alpha
    "β",  # 0x92 beta
    "λ",  # 0x93 lambda
    "μ",  # 0x94 mu
    "σ",  # 0x95 sigma
    "Σ",  # 0x96 Sigma
    "∫",  # 0x97 integral
    "…",  # 0x98 ellipsis
    "—",  # 0x99 em dash
    "é",  # 0x9A e acute
    "€",  # 0x9B euro
    "£",  # 0x9C pound
    "←",  # 0x9D left arrow
    "↔",  # 0x9E left-right arrow
    "∂",  # 0x9F partial derivative
    "φ",  # 0xA0 phi
    "ω",  # 0xA1 omega
    "Ω",  # 0xA2 Omega
    "ε",  # 0xA3 epsilon
    "¹",  # 0xA4 superscript 1
    "ⁿ",  # 0xA5 superscript n
    "∈",  # 0xA6 element of
    "∑",  # 0xA7 n-ary summation (shown like Sigma)
]

EXTRA_BASE = 0x80

UNI_TO_BYTE = {ch: EXTRA_BASE + i for i, ch in enumerate(EXTRA)}
UNI_TO_BYTE["∑"] = UNI_TO_BYTE["Σ"]  # prefer the Sigma glyph
BYTE_TO_UNI = {EXTRA_BASE + i: ch for i, ch in enumerate(EXTRA)}

# Common characters that are not in the font, mapped to ASCII.
TRANSLIT = {
    "‘": "'", "’": "'", "‚": "'", "‛": "'",
    "“": '"', "”": '"', "„": '"', "′": "'", "″": '"',
    "–": "-", "−": "-", "‐": "-", "‑": "-",
    " ": " ", " ": " ", " ": " ", " ": " ", " ": " ", " ": " ",
    "​": "", "‌": "", "‍": "", "﻿": "", "️": "",
    "⁰": "^0", "⁴": "^4", "⁵": "^5", "⁶": "^6", "⁷": "^7",
    "⁸": "^8", "⁹": "^9", "⁺": "^+", "⁻": "^-", "ⁱ": "^i",
    "₀": "_0", "₁": "_1", "₂": "_2", "₃": "_3", "₄": "_4",
    "₅": "_5", "₆": "_6", "₇": "_7", "₈": "_8", "₉": "_9",
    "½": "1/2", "¼": "1/4", "¾": "3/4", "⅓": "1/3", "⅔": "2/3",
    "⋅": "*", "·": "*", "∗": "*", "∙": "*",
    "⇒": "=>", "⟹": "=>", "⇔": "<=>", "⟺": "<=>", "↦": "->",
    "⟶": "->", "≡": "==", "∝": "~", "∣": "|", "∥": "||",
    "∩": " and ", "∪": " or ", "∧": " and ", "∨": " or ", "¬": "not ",
    "∀": "for all ", "∃": "exists ", "∅": "{}", "∉": " not in ",
    "⊂": " subset ", "⊆": " subseteq ", "∇": "nabla ",
    "∛": "cbrt", "…": "...",
    "✓": "v", "✔": "v", "✗": "x", "✘": "x",
    "●": "*", "▪": "-", "◦": "-", "‣": "-", "⁃": "-",
    "™": "(TM)", "©": "(c)", "®": "(R)",
    "γ": "gamma", "δ": "delta", "ζ": "zeta", "η": "eta",
    "ι": "iota", "κ": "kappa", "ν": "nu", "ξ": "xi",
    "ρ": "rho", "τ": "tau", "υ": "upsilon", "χ": "chi", "ψ": "psi",
    "Γ": "Gamma", "Θ": "Theta", "Λ": "Lambda", "Ξ": "Xi",
    "Π": "Pi", "Φ": "Phi", "Ψ": "Psi",
    "ℂ": "C", "ℝ": "R", "ℤ": "Z", "ℕ": "N", "ℚ": "Q",
}
