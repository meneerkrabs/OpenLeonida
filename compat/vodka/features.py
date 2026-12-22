"""Project SDK declarations and local definitions, never platform availability."""
from pathlib import Path
import re

root = Path(__file__).parent
signature = r"^\w+[ *]+(\w+)\("
names = set(re.findall(signature, (root / "vicehook.h").read_text(), re.M))
names.remove("ViceHookOnLoad")  # The optional plugin entry, not an import.
assert len(names) == 306, len(names)
origins = {name: path.stem for path in root.glob("*.c")
           for name in re.findall(signature, path.read_text(), re.M)}
for name in sorted(names):
    owner = origins.get(name)
    gate = "AVAILABLE" if owner else "ABSENT"
    if owner in {"world", "garage", "stock", "looks"}:
        gate = "WORLD"
    elif owner == "story" and name != "gameStoryKnown":
        gate = "STORY"
    elif owner == "palette":
        gate = "PALETTE"
    elif name == "gameImageSet":
        gate = "PENDING"
    elif name in {"memRead", "memWrite", "getGameBase", "getGameImage", "hookInstall", "hookRemove"}:
        gate = "ARENA"
    elif name in {"nativeInit", "nativeCall", "nativePush64"}:
        gate = "NATIVES"
    elif name in {"captureScreen", "textureReplace", "createTexture", "supportBundle"}:
        gate = "FILES"
    print(f'{{"{name}", {gate}}},')
