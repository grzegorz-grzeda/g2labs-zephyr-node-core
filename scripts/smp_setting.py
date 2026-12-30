#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Write one setting of a Node over SMP/UDP (port 1337), optionally restart it.

    scripts/smp_setting.py HOST KEY VALUE [--reset]

HOST is the Node's address or name (e.g. its .local mDNS name). KEY is a Field's key (e.g.
port, stored as app/port) or the full name of a module Field kept under node/ (e.g.
node/roam_rssi). Only Fields flagged NODE_FF_SMP_WRITABLE are accepted, never a secret; the Node checks
the value with the Field's own rules and applies it at once. Some Fields (NODE_FF_REBOOT) take
effect only after a restart: --reset. Needs smpclient (pip install smpclient).
"""
import argparse
import asyncio

TREES = ("app", "node")


def setting_name(key):
    """The settings name for KEY: "app/<key>", or KEY itself when it names its tree."""
    tree, sep, rest = key.partition("/")
    if sep:
        if tree not in TREES or not rest:
            raise SystemExit(f"{key}: not app/<key> or node/<key>")
        return key
    return f"app/{key}"


async def run(host, key, value, reset):
    from smpclient import SMPClient
    from smpclient.generics import error, success
    from smpclient.requests.os_management import ResetWrite
    from smpclient.requests.settings_management import WriteSetting
    from smpclient.transport.udp import SMPUDPTransport

    name = setting_name(key)
    async with SMPClient(SMPUDPTransport(), host, timeout_s=10) as client:
        rsp = await client.request(WriteSetting(name=name, val=value.encode()))
        if error(rsp):
            hint = "" if "/" in key else f" (a module Field may need node/{key})"
            raise SystemExit(f"refused: {rsp}{hint}")
        print(f"{name} = {value} set")
        if reset:
            rsp = await client.request(ResetWrite())
            print("restarting" if success(rsp) else f"reset failed: {rsp}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("host", help="the Node's IP address or host name")
    ap.add_argument("key", help="a Field key (app/), or node/<key> for a module Field")
    ap.add_argument("value")
    ap.add_argument("--reset", action="store_true", help="restart the Node afterwards")
    a = ap.parse_args()
    asyncio.run(run(a.host, a.key, a.value, a.reset))


if __name__ == "__main__":
    main()
