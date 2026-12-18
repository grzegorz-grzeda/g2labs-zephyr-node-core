#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Turn a saved Configuration page into the POST body a browser would send.

    curl -s -u admin:<password> http://<host prefix>-<Device ID>.local/ > form.html
    scripts/web_form.py form.html > body.txt
    curl -u admin:<password> -X POST --data-binary @body.txt \\
         -H 'Origin: http://<host prefix>-<Device ID>.local' \\
         http://<host prefix>-<Device ID>.local/save

The Origin must name the host as curl addresses it (same-origin check). Password fields stay
empty, so the Node keeps its stored secrets. Selects post the selected option's value (its text
when it has no value). The body has no trailing newline (a browser sends none; a stray one
breaks the last field).
"""
import html
import re
import sys
import urllib.parse


def form_fields(page):
    # The main form only: the token form (id=tk) carries the CSRF token again.
    page = page.split("<form id=tk", 1)[0]
    fields = {}
    for m in re.finditer(r"<input ([^>]*)>", page):
        attrs = m.group(1)
        name = re.search(r"name=(\w+)", attrs)
        if not name or name.group(1) == "_t":  # tab radio buttons
            continue
        val = re.search(r'value=("([^"]*)"|([^ >]+))', attrs)
        value = (val.group(2) if val.group(2) is not None else val.group(3)) if val else ""
        fields[name.group(1)] = "" if "type=password" in attrs else html.unescape(value)
    for m in re.finditer(r"<select name=(\w+)>(.*?)</select>", page):
        value = ""
        for opt in re.finditer(r"<option([^>]*)>([^<]*)", m.group(2)):
            attrs, text = opt.group(1), opt.group(2)
            if not re.search(r"\bselected\b", attrs):
                continue
            val = re.search(r'value=("([^"]*)"|([^ >]+))', attrs)
            if val:
                value = val.group(2) if val.group(2) is not None else val.group(3)
            else:
                value = text
            value = html.unescape(value)
            break
        fields[m.group(1)] = value
    return fields


if __name__ == "__main__":
    with open(sys.argv[1], encoding="utf-8") as f:
        sys.stdout.write(urllib.parse.urlencode(form_fields(f.read())))
