#!/usr/bin/env python3
"""Static layout audit for AuroraCraft.

The app ships without AndroidX and without an emulator in CI, so a malformed
layout is only discovered when someone installs the APK and it crashes with
"InflateException: You must supply a layout_width attribute".  This script
catches that class of mistake at build time.

Checks performed:
  1. every view element carries an explicit android:layout_width / layout_height
     (or inherits it from a @style, which is resolved from values/*.xml)
  2. no view uses android:layout_weight outside a LinearLayout parent
  3. every @drawable/@string/@style/@anim/@color/@layout reference resolves
  4. no duplicated android:id inside one file

Exit code is non-zero when a problem is found, so build.sh can gate on it.
"""

import glob
import os
import re
import sys
import xml.etree.ElementTree as ET

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RES = os.path.join(ROOT, "app", "res")
ANDROID = "{http://schemas.android.com/apk/res/android}"

VIEW_TAGS = {
    "View", "ViewGroup", "TextView", "EditText", "Button", "ImageButton",
    "ImageView", "ScrollView", "LinearLayout", "FrameLayout", "RelativeLayout",
    "ProgressBar", "SeekBar", "Switch", "CheckBox", "RadioButton", "Space",
}


def load_styles():
    """style name -> set of layout attribute names it supplies."""
    out = {}
    for path in glob.glob(os.path.join(RES, "values", "*.xml")):
        for m in re.finditer(
            r'<style\s+name="([^"]+)"[^>]*>(.*?)</style>',
            open(path, encoding="utf-8").read(), re.S,
        ):
            out[m.group(1)] = set(
                re.findall(r'name="android:(layout_\w+)"', m.group(2))
            )
    return out


def collect_resources():
    """dir name -> set of resource names, for reference validation."""
    table = {}
    for path in glob.glob(os.path.join(RES, "**", "*.*"), recursive=True):
        d = os.path.basename(os.path.dirname(path))
        name = os.path.splitext(os.path.basename(path))[0]
        table.setdefault(d.split("-")[0], set()).add(name)
    # values/ holds strings, colors, styles, attrs, dimens
    for path in glob.glob(os.path.join(RES, "values", "*.xml")):
        src = open(path, encoding="utf-8").read()
        for kind, folder in (("string", "string"), ("color", "color"),
                             ("style", "style"), ("dimen", "dimen")):
            for m in re.finditer(r'<%s\s+name="([^"]+)"' % kind, src):
                table.setdefault(folder, set()).add(m.group(1))
        for m in re.finditer(r'<attr\s+name="([^"]+)"', src):
            table.setdefault("attr", set()).add(m.group(1))
    return table


def audit(path, styles, resources):
    errors = []
    try:
        tree = ET.parse(path)
    except ET.ParseError as exc:
        return ["%s: XML parse error: %s" % (path, exc)]

    base = os.path.basename(path)
    ids = {}
    for elem in tree.iter():
        tag = elem.tag
        if not isinstance(tag, str) or not tag or tag.startswith("{"):
            continue  # comments / namespace nodes
        short = tag.split(".")[-1]
        if short not in VIEW_TAGS and not tag.startswith("com."):
            continue

        line = "line ?"
        attrs = elem.attrib
        style = attrs.get("style", "")
        style_name = style.split("/")[-1] if style.startswith("@style/") else ""
        provided = styles.get(style_name, set())

        for dim in ("layout_width", "layout_height"):
            if ANDROID + dim in attrs:
                continue
            if dim in provided:
                continue
            errors.append(
                "%s: <%s> (%s) is missing android:%s" % (base, short, elem.get(ANDROID + "id", "no id"), dim)
            )

        # resource references
        for key, val in attrs.items():
            if not val.startswith("@") or val.startswith("@android:") or val == "@null":
                continue
            kind, _, name = val[1:].partition("/")
            kind = kind.split("+")[-1]
            if kind in ("id", "string", "drawable", "style", "anim", "color",
                        "layout", "dimen", "interpolator", "mipmap", "attr"):
                folder = {"string": "string", "style": "style", "color": "color",
                          "dimen": "dimen", "interpolator": "interpolator"}.get(kind, kind)
                pool = resources.get(folder, set())
                if name not in pool and kind != "id":
                    errors.append("%s: unresolved reference %s (in <%s>)" % (base, val, short))

        vid = attrs.get(ANDROID + "id")
        if vid:
            if vid in ids:
                errors.append("%s: duplicate id %s" % (base, vid))
            ids[vid] = True

    # weight requires a LinearLayout parent
    def walk(parent):
        for child in list(parent):
            if not isinstance(child.tag, str):
                continue
            if ANDROID + "layout_weight" in child.attrib:
                pshort = parent.tag.split(".")[-1]
                if pshort != "LinearLayout":
                    errors.append(
                        "%s: <%s> uses layout_weight but parent is <%s>"
                        % (base, child.tag.split(".")[-1], pshort)
                    )
            walk(child)

    walk(tree.getroot())
    return errors


def main():
    styles = load_styles()
    resources = collect_resources()
    files = sorted(glob.glob(os.path.join(RES, "layout", "*.xml")))
    errors = []
    for f in files:
        errors.extend(audit(f, styles, resources))
    if errors:
        print("layout audit FAILED (%d issue%s)" % (len(errors), "" if len(errors) == 1 else "s"))
        for e in errors:
            print("  " + e)
        return 1
    print("layout audit ok: %d files, every view has explicit bounds" % len(files))
    return 0


if __name__ == "__main__":
    sys.exit(main())
