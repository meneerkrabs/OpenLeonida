"""Reviewed one-shot Luau recipes. No code, names, hashes or paths from the ZIP."""
from collections import Counter
from contextlib import closing
import csv
import hashlib
import json
from pathlib import Path
import sqlite3
import subprocess

TOOLS = Path(__file__).resolve().parents[1]
# Hash and VISE ABI are independent of gta6.gg names and nparams. A handle or
# vector occupies two slots. Never infer the ABI by counting parameter names.
# alias: hash, ABI, namespace, name, slots, return, gta6.gg parameter signature
NATIVES = {
    "ped": ("0x6471F11FF69D8A77", "->h", "PLAYER", "PLAYER_PED_ID", 0, "Ped", ""),
    "blood": ("0x5A5BA7E8701DD98A", "h->", "PED", "CLEAR_PED_BLOOD_DAMAGE", 2, "void", "Ped ped"),
    "wanted": ("0x6D738559B1B46693", "h->", "PLAYER", "CLEAR_PLAYER_WANTED_LEVEL", 2, "void", "Ped playerPed"),
    "vehicle": ("0xE5D157829F6B52FE", "h,b->h", "PED", "GET_VEHICLE_PED_IS_USING", 3, "Vehicle", "Ped ped, BOOL p1"),
    # gta6.gg has no name; hash + signature and hook_vehicle.inc (wash branch).
    "wash": ("0x64F3F1110638A77E", "h->", "", "", 2, "void", "Entity p0"),
    "engine": ("0x74B9AB107423A466", "h,f32->", "VEHICLE", "SET_VEHICLE_ENGINE_HEALTH", 3, "void",
               "Vehicle vehicle, float health"),
    "flip": ("0xFE1F80AD8D9CCCDA", "h,b,i32,b->b", "VEHICLE", "SET_VEHICLE_ON_GROUND_PROPERLY", 5, "BOOL",
             "Vehicle vehicle, BOOL p1, int p2, BOOL p3"),
    "speed": ("0x95BE623A0D24F67E", "h,b->v3", "ENTITY", "GET_ENTITY_SPEED_VECTOR", 3, "Vector3",
              "Entity entity, BOOL relative"),
    "front": ("0xA44F6468DBED263F", "h->v3", "ENTITY", "GET_ENTITY_FORWARD_VECTOR", 2, "Vector3", "Entity entity"),
    "boost": ("0x91692E90E3664484", "h,v3->", "ENTITY", "SET_ENTITY_VELOCITY", 4, "void", "Entity entity, Vector3 pos"),
    "clear": ("0x29CB6E04F1C0B50D", "->", "GRAPHICS", "CLEAR_TIMECYCLE_MODIFIER", 0, "void", ""),
    "hour": ("0x3D4E6E6637D30DF7", "->i32", "CLOCK", "GET_CLOCK_HOURS", 0, "int", ""),
    "minute": ("0x47DC2440B1E9DDCE", "->i32", "CLOCK", "GET_CLOCK_MINUTES", 0, "int", ""),
    "second": ("0x9D4A0F7F49EFE541", "->i32", "CLOCK", "GET_CLOCK_SECONDS", 0, "int", ""),
    "clock": ("0x04D21127C5AD3A60", "i32,i32,i32,b->", "CLOCK", "SET_CLOCK_TIME", 4, "void",
              "int hour, int minute, int second, BOOL p3"),
    "weather": ("0xECE1B51627A201A3", "->", "MISC", "CLEAR_WEATHER_TYPE_PERSIST", 0, "void", ""),
}


def verify_natives(db=None, index=None):
    expected = {key: tuple(metadata) for key, abi, *metadata in NATIVES.values()}
    with (TOOLS / "game/native_handlers.tsv").open(encoding="utf-8") as f:
        counts = Counter(r["hash"] for r in csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))
    if any(counts[key] != 1 for key in expected):
        raise ValueError("missing or ambiguous native hash in native_handlers.tsv")
    if db:
        with closing(sqlite3.connect(db.resolve().as_uri() + "?mode=ro", uri=True)) as conn:
            for key, metadata in expected.items():
                rows = conn.execute("SELECT ns,name,nparams,ret,signature FROM natives WHERE hash=?",
                                    (key.lower(),)).fetchall()
                if rows != [metadata]:
                    raise ValueError(f"native metadata mismatch for {key}")
    if index:
        manifest = TOOLS / "romp/sdk-native-table/inputs/SHA256SUMS"
        pin = next(line.split()[0] for line in manifest.read_text().splitlines()
                   if line.split()[1] == "gta6_natives.json")
        raw = index.read_bytes()
        # Same unused basis suffix exception as tools/check_nativedb.py.
        if hashlib.sha256(raw).hexdigest() != pin:
            raw = raw.replace(b',"community"],"rows":', b'],"rows":', 1)
        if hashlib.sha256(raw).hexdigest() != pin:
            raise ValueError("native index does not match the pinned gta6.gg input")
        data = json.loads(raw)
        actual = {}
        for h, ns, name, argc, _, _, _, ret, sig, _, _ in data["rows"]:
            key = "0x" + h.upper()
            if key in expected:
                if key in actual:
                    raise ValueError("duplicate native index entry")
                actual[key] = (data["ns"][ns] if ns >= 0 else "", name, argc, ret, sig or "")
        if actual != expected:
            raise ValueError("native index signatures differ from reviewed recipes")


# After an exact pair match, key on table + action + argument.
# These are isolated effects, not surrounding menu state.
RULES = {
    ("kTime", 22, 100): "later",
    ("kTime", 22, 101): "earlier",
    ("kFunAlien", 24, 0): "clear",
    ("kPostFx", 24, 0): "clear",
    ("kSelfLook", 58, 259): "blood",
    ("kWantedRows", 46, 2): "wanted",
    ("kVehicle", 27, 0): "wash",
    ("kVehxRows", 29, 0): "boost",
    ("kVehxRows", 32, 0): "fix",
    ("kVehxRows", 34, 0): "kill",
    ("kVehxRows", 39, 0): "flip",
}


def script(recipe):
    calls = []

    def call(alias, *args):
        key, abi = NATIVES[alias][:2]
        calls.append(dict(hash=key, abi=abi))
        return "vise.native.call(" + ", ".join([json.dumps(key), json.dumps(abi), *args]) + ")"

    # Return a thunk: loading a definition or bytecode never mutates the game.
    lines = ["return function()", "if not vise.native.available() then return false end"]
    if recipe in ("later", "earlier"):  # hook_world.inc: preserve minutes and seconds
        offset = 1 if recipe == "later" else 23
        lines += ["local h = " + call("hour"), "local m = " + call("minute"), "local s = " + call("second"),
                  "if h < 0 or h >= 24 or m < 0 or m >= 60 or s < 0 or s >= 60 then return false end",
                  call("clock", f"(h + {offset}) % 24", "m", "s", "false")]
    elif recipe == "clear":
        lines.append(call("clear"))
    else:
        lines += ["local ped = " + call("ped"), "if not vise.native.handle_valid(ped) then return false end"]
        if recipe in ("blood", "wanted"):
            lines.append(call(recipe, "ped"))
        else:
            lines += ["local car = " + call("vehicle", "ped", "false"),
                      "if not vise.native.handle_valid(car) then return false end"]
            # vehx_effects.c: repair(), case 34, flip() and boost().
            if recipe == "wash":
                lines.append(call("wash", "car"))
            elif recipe in ("fix", "kill"):
                lines.append(call("engine", "car", "1.0" if recipe == "fix" else "0.0"))
            elif recipe == "flip":
                lines.append("if not " + call("flip", "car", "true", "0", "false") + " then return false end")
            elif recipe == "boost":
                lines += ["local x, y, z = " + call("speed", "car", "false"),
                          "local dx, dy, dz = " + call("front", "car"),
                          "local n = dx*dx + dy*dy + dz*dz",
                          "if not (n > 0.5 and n < 1.5) then return false end",
                          call("boost", "car", "x + dx*15", "y + dy*15", "z + dz*15")]
            else:
                raise ValueError("unreviewed recipe")
    return "\n    ".join(lines + ["return true"]) + "\nend\n", calls


def verify_script(dest, basis, key, desc):
    recipe = RULES.get((basis, desc["command"], desc["arg"]))
    if not recipe:
        raise ValueError(f"no approved script for {basis}:{key!r}")
    text, calls = script(recipe)
    path = f"scripts/{recipe}.luau"
    if (desc["source"] != path or desc["calls"] != calls
            or (dest / path).read_bytes() != text.encode("ascii")):
        raise ValueError(f"script drift for {basis}:{key!r}")


def compile_scripts(dest, compiler):
    if compiler is None:
        return
    for script_path in sorted((dest / "scripts").glob("*.luau")):
        proc = subprocess.run([compiler, "--binary", script_path], stdout=subprocess.PIPE)
        # The vendored VISE VM accepts bytecode v14, not Luau error blobs.
        if proc.returncode or len(proc.stdout) < 2 or proc.stdout[0] != 14:
            raise ValueError(f"invalid Luau bytecode for {script_path.name}")
        script_path.with_suffix(".luauc").write_bytes(proc.stdout)


def emit(dest, task, basis):
    route = task["action"]
    if route["type"] != 0 or route["mode"] not in ("auto", "needs_binding"):
        return None
    recipe = RULES.get((basis, route["action"], route["arg"]))
    if not recipe:
        return None
    text, calls = script(recipe)
    source = f"scripts/{recipe}.luau"
    (dest / source).parent.mkdir(exist_ok=True)
    (dest / source).write_text(text, encoding="ascii")
    return dict(op="run_lua_script", source=source, calls=calls, command=route["action"], arg=route["arg"])
