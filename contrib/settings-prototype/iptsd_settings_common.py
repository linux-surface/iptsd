# SPDX-License-Identifier: GPL-2.0-or-later
"""Shared logic of the iptsd settings prototype: option model, config reading, validation."""

import configparser
import glob
import os
import re

DROPIN_NAME = "99-settings-app.conf"

# (section, key, kind)
OPTIONS = [
    ("Touchscreen", "DisableOnPalm", "bool"),
    ("Touchscreen", "DisableOnPalmHoldoff", "ms"),
    ("Touchscreen", "DisableOnStylus", "bool"),
    ("Touchscreen", "DisableOnStylusHoldoff", "ms"),
]

MS_MIN = 0
MS_MAX = 2000

_KINDS = {(s, k): kind for s, k, kind in OPTIONS}


def qualified(section, key):
    return f"{section}.{key}"


def parse_assignment(arg):
    """Parses 'Section.Key=value' into (section, key, normalized value). Raises ValueError."""
    name, sep, raw = arg.partition("=")
    section, dot, key = name.partition(".")

    if not sep or not dot or (section, key) not in _KINDS:
        raise ValueError(f"unknown or malformed option: {arg!r}")

    kind = _KINDS[(section, key)]
    raw = raw.strip().lower()

    if kind == "bool":
        if raw not in ("true", "false"):
            raise ValueError(f"{name}: expected true or false, got {raw!r}")
        return section, key, raw

    if not re.fullmatch(r"\d{1,5}", raw) or not MS_MIN <= int(raw) <= MS_MAX:
        raise ValueError(f"{name}: expected an integer from {MS_MIN} to {MS_MAX}, got {raw!r}")

    return section, key, str(int(raw))


def render_dropin(assignments):
    """Renders a drop-in file from a list of validated (section, key, value) tuples."""
    lines = [
        "# Managed by iptsd-settings. Changes made here will be overwritten.",
        "",
    ]
    for section in dict.fromkeys(s for s, _, _ in assignments):
        lines.append(f"[{section}]")
        lines += [f"{k} = {v}" for s, k, v in assignments if s == section]
        lines.append("")

    return "\n".join(lines)


def read_sample_defaults(etc):
    """Reads the documented defaults from the commented-out options in iptsd.conf."""
    defaults = {}
    section = None

    try:
        with open(os.path.join(etc, "iptsd.conf"), encoding="utf-8") as f:
            for line in f:
                line = line.strip()

                if m := re.fullmatch(r"\[(\w+)\]", line):
                    section = m.group(1)
                elif m := re.fullmatch(r"#\s*(\w+)\s*=\s*(\S+)", line):
                    defaults[(section, m.group(1))] = m.group(2).lower()
    except OSError:
        pass

    return defaults


def read_effective(etc="/etc"):
    """Returns {(section, key): (value, source)} for all options.

    source is 'default' (documented default), 'config' (iptsd.conf / iptsd.d) or 'app'.
    """
    sample = read_sample_defaults(etc)

    files = [os.path.join(etc, "iptsd.conf")]
    files += sorted(glob.glob(os.path.join(etc, "iptsd.d", "*")))

    # Later files override earlier ones, like in iptsd itself.
    values = {}
    for path in files:
        if not os.path.isfile(path):
            continue

        single = configparser.ConfigParser(interpolation=None, strict=False)
        single.optionxform = str
        try:
            single.read(path, encoding="utf-8")
        except configparser.Error:
            continue

        origin = "app" if os.path.basename(path) == DROPIN_NAME else "config"
        for section in single.sections():
            for key, value in single.items(section):
                values[(section, key)] = (value.strip().lower(), origin)

    result = {}
    for section, key, kind in OPTIONS:
        if (section, key) in values:
            value, source = values[(section, key)]
        elif (section, key) in sample:
            value, source = sample[(section, key)], "default"
        else:
            value, source = ("false" if kind == "bool" else "0"), "default"

        result[(section, key)] = (value, source)

    return result
