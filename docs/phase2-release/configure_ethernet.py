import os
import vitis

client = vitis.create_client()
try:
    client.set_workspace(
        path=os.environ["XU5_VITIS_WORKSPACE"]
    )

    platform = client.get_component(name="platform")

    domain = platform.get_domain(
        name="standalone_psu_cortexa53_0"
    )

    result = domain.regenerate()
    print("BSP_REGENERATE_RESULT:", result, flush=True)

    if result is False or (
        type(result) is int and result != 0
    ):
        raise RuntimeError("BSP regeneration failed")

    libs = domain.get_libs()
    print("CONFIGURED_LIBRARIES:", libs, flush=True)

    if "lwip220" not in str(libs):
        raise RuntimeError("lwip220 is not registered")

    print("ETHERNET_BSP_READY", flush=True)

finally:
    client.close()
