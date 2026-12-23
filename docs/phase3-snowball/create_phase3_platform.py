# Vitis 2025.1 Python CLI; separate invocation from BSP regeneration.
import os
from pathlib import Path
import vitis

ws = Path(os.environ["XU5_VITIS_WORKSPACE"])
xsa = Path(os.environ["PHASE3_XSA"])
if not xsa.is_file() or ws.exists():
    raise RuntimeError("Missing XSA or workspace already exists")
client = vitis.create_client()
try:
    client.set_workspace(path=ws.as_posix())
    client.create_platform_component(
        name="platform", hw_design=xsa.as_posix(),
        cpu="psu_cortexa53_0", os="standalone",
        domain_name="standalone_psu_cortexa53_0",
        architecture="64-bit", compiler="gcc")
finally:
    if callable(getattr(client, "dispose", None)):
        client.dispose()
    else:
        client.close()
domain = ws / "platform/psu_cortexa53_0/standalone_psu_cortexa53_0"
matches = list(domain.rglob("bsp.yaml"))
if len(matches) != 1:
    raise RuntimeError("Expected one application BSP yaml: " + repr(matches))
print("PHASE3_PLATFORM_CREATED", flush=True)
