"""One primary gate per blocked menu item, not per scanner reference or native."""
from collections import Counter


BLOCKERS = ("native_missing", "handler_missing", "behavior_unknown", "ui_model_search", "pose_data", "other")


def counts(rows):
    # retired: a v0.6 row a later release removed; kept as history, absent from the menu.
    statuses = Counter(ported=0, blocked=0, open=0, retired=0)
    gates = dict.fromkeys(BLOCKERS, 0)
    for row in rows:
        status, gate = row["status"], row.get("blocker", "")
        valid_gate = gate in gates if status == "blocked" else gate == ""
        if status not in statuses or not valid_gate:
            raise ValueError(f"invalid v0.6 status/blocker at ref {row.get('ref')}: {status!r}/{gate!r}")
        statuses[status] += 1
        if gate:
            gates[gate] += 1
    return dict(statuses, total=sum(statuses.values()), blockers=gates)


def breakdown(stats):
    return "Primary blockers: " + ", ".join(f"`{key}` {n}" for key, n in stats["blockers"].items()) + "."
