"""Generate C MenuItem initializers and a dispatch adapter, never untrusted C tokens."""
from pathlib import Path
import shutil

HERE = Path(__file__).parent


def string(value):
    body = "".join(chr(n) if 32 <= n < 127 and chr(n) not in '\\"?' else f"\\{n:03o}"
                   for n in value.encode("utf-8"))
    return f'"{body}"'


def initializer(t):
    a = t["action"]
    if a["mode"] == "auto":
        mode = {"fixed": "PG_FIXED", "selected_row": "PG_SELECTED", "live_widget": "PG_WIDGET",
                "selected_variant": "PG_VARIANT"}[a["argument"]]
        fields = f".type={a['type']}, .page={a['target']}, .action={a['action']}, .arg={a['arg']}"
    elif a["mode"] == "display":
        mode, fields = "PG_DISPLAY", ".type=5, .text=g_settings_status"
    elif a["mode"] == "parameterized":
        mode, fields = "PG_BIND", f".type={a['type']}, .page={a['target'] or 0}"
    else:
        mode = "PG_DISABLED"
        fields = '.type=5, .text="' + a["mode"] + '"'
    first, second = a["allowed_args"] if mode == "PG_VARIANT" else (0, 0)
    extra = f", .allowed_args={{{first}, {second}}}"
    source = a["source"] if a["source"] is not None else -1
    return (f"    {{{source}, {mode}, {string(t['page'])}, {string(t['key'])}, "
            f"{{{fields}, .label={string(t['label'])}}}{extra}}},")


def emit(dest, spec):
    table = "\n".join(map(initializer, spec["items"]))
    header = (HERE / "menu_rows.h").read_text().replace("/* ROWS */", table)
    (dest / "menu_rows.h").write_text(header, encoding="ascii")
    shutil.copyfile(HERE / "dispatch_test.c", dest / "test_dispatch.c")