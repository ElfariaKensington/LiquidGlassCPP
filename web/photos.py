"""Build an offline image bundle without changing the encoded photos."""
import base64
import json
from pathlib import Path
import sys

photos = {
    path.stem: "data:image/webp;base64," + base64.b64encode(path.read_bytes()).decode("ascii")
    for path in sorted(Path(__file__).with_name("photos").glob("*.webp"))
}
Path(sys.argv[1]).write_text("const travelImages = " + json.dumps(photos) + ";\n", encoding="utf-8")
