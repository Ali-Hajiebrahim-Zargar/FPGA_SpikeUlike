# Copy only validated library sections, not device or generated hardware settings.
import os
import re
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
path.with_suffix(".yaml.before-phase3").write_text(original,encoding="utf-8")
path.write_text(updated,encoding="utf-8")
print("PHASE3_BSP_LIBRARY_SECTIONS_IMPORTED",flush=True)
client = vitis.create_client()
try:
    client.set_workspace(path=ws.as_posix())
    platform = client.get_component(name="platform")
    domain = platform.get_domain(name="standalone_psu_cortexa53_0")
    result = domain.regenerate()
    print("BSP_REGENERATE_RESULT:",result,flush=True)
    if result is False or (type(result) is int and result != 0):
        raise RuntimeError("BSP regeneration failed")
    if "lwip220" not in str(domain.get_libs()):
        raise RuntimeError("lwip220 not registered")
finally:
    client.close()
print("PHASE3_ETHERNET_BSP_READY",flush=True)
