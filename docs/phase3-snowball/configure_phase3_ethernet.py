# Copy only validated library sections, not device or generated hardware settings.
import os
import re
import time
from pathlib import Path
import vitis

ws = Path(os.environ["XU5_VITIS_WORKSPACE"])
domain_dir = ws / "platform/psu_cortexa53_0/standalone_psu_cortexa53_0"
matches = list(domain_dir.rglob("bsp.yaml"))
if len(matches) != 1:
    raise RuntimeError("Application BSP YAML missing or ambiguous: " + repr(matches))
path = matches[0]
template = Path(__file__).resolve().parent.parent / "phase2-release/bsp-library-sections.yaml"
def section(text, key):
    keys = list(re.finditer(r"(?m)^[A-Za-z_][A-Za-z0-9_]*:", text))
    found = [(m.start(), keys[i+1].start() if i+1 < len(keys) else len(text))
             for i,m in enumerate(keys) if m.group() == key + ":"]
    if len(found) != 1:
        raise RuntimeError("Missing or ambiguous YAML section " + key)
    return found[0]
original = path.read_text(encoding="utf-8")
reference = template.read_text(encoding="utf-8")
updated = original
for key in ("lib_info", "lib_config"):
    a,b = section(updated,key)
    c,d = section(reference,key)
    updated = updated[:a] + reference[c:d].rstrip() + "\n" + updated[b:]
backup = path.with_suffix(".yaml.before-phase3")
if not backup.exists():
    backup.write_text(original,encoding="utf-8")
if updated != original:
    path.write_text(updated,encoding="utf-8")
print("PHASE3_BSP_LIBRARY_SECTIONS_IMPORTED",flush=True)
client = vitis.create_client()
try:
    # The preceding Vitis server may take time to release its workspace lock.
    # Retry only that specific transient error; never remove a lock file.
    for attempt in range(24):
        try:
            client.set_workspace(path=ws.as_posix())
            break
        except Exception as exc:
            if "already in use" not in str(exc).lower():
                raise
            if attempt == 23:
                raise RuntimeError("Workspace remains locked; close the Vitis session using this workspace.") from exc
            print("PHASE3_WORKSPACE_LOCK_RETRY", attempt + 1, "/ 24", flush=True)
            time.sleep(5)
    print("PHASE3_WORKSPACE_OPENED", flush=True)
    platform = client.get_component(name="platform")
    domain = platform.get_domain(name="standalone_psu_cortexa53_0")
    result = domain.regenerate()
    print("BSP_REGENERATE_RESULT:",result,flush=True)
    if result is False or (type(result) is int and result != 0):
        raise RuntimeError("BSP regeneration failed")
    if "lwip220" not in str(domain.get_libs()):
        raise RuntimeError("lwip220 not registered")
finally:
    if callable(getattr(client, "dispose", None)):
        client.dispose()
    else:
        client.close()
print("PHASE3_ETHERNET_BSP_READY",flush=True)
