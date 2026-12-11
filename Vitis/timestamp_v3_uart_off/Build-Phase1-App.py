# Run using Vitis 2025.1 CLI after final BSP generation and patching.
import os
import vitis

client = vitis.create_client()
try:
    client.set_workspace(path=os.environ.get("XU5_VITIS_WORKSPACE", "C:/v3p1vitis"))
    component = client.get_component(name="lwip_echo_server")
    result = component.build()
    print("PHASE1_APP_BUILD_RESULT =", result, flush=True)
    if result != 0:
        raise RuntimeError("Build failed: " + str(result))
finally:
    client.close()
