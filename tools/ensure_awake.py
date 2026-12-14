#!/usr/bin/env python3
"""Wees zeker dat de PS5 wakker is voordat je iets met de payload-keten doet.

De console valt na verloop van tijd in ruststand. Alle poorten weigeren dan en de helper lijkt
dood, terwijl ping gewoon antwoordt. Dit script controleert consoles_status, wekt via
power_wake als de console in rust staat, en wacht tot hij wakker is.

Gebruik:  python3 tools/ensure_awake.py 192.168.178.73
"""
import json, sys, time, urllib.request

ENGINE = "http://127.0.0.1:19113/mcp"

def call(name, args, timeout=120):
    body = json.dumps({"jsonrpc": "2.0", "id": 1, "method": "tools/call",
                       "params": {"name": name, "arguments": args}}).encode()
    req = urllib.request.Request(ENGINE, data=body,
                                 headers={"Content-Type": "application/json",
                                          "Accept": "application/json, text/event-stream"})
    r = json.load(urllib.request.urlopen(req, timeout=timeout))
    return r["result"].get("structuredContent") or {}

def ensure_awake(console):
    st = call("consoles_status", {"console": console})
    body = st.get("body") or {}
    power = body.get("power")
    err0 = str(body.get("error") or "")
    if not err0 and not power:
        return "awake", False          # normale status: geen fout, geen rust-veld
    if power and power != "rest":
        return power, False
    err = str(body.get("error") or "")
    if power == "rest" or "console_rest_mode" in err:
        call("power_wake", {"console": console})
        for _ in range(12):
            time.sleep(6)
            st = call("consoles_status", {"console": console})
            body = st.get("body") or {}
            if body.get("power") and body.get("power") != "rest":
                return body.get("power"), True
            if "console_rest_mode" not in str(body.get("error") or "") and body.get("power") is None:
                return "awake?", True
        return "rest", True
    return power or "onbekend", False

if __name__ == "__main__":
    console = sys.argv[1] if len(sys.argv) > 1 else "192.168.178.73"
    print(ensure_awake(console))
