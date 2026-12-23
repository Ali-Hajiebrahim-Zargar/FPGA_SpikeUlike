import os
import re
import time
import shutil
import hashlib
from pathlib import Path
import vitis

ws = Path(os.environ["XU5_VITIS_WORKSPACE"])
old_ws = Path(os.environ["PHASE2_REFERENCE_WORKSPACE"])
source = Path(os.environ["PHASE3_FIRMWARE_SOURCE"])
bsp = ws / "platform/psu_cortexa53_0/standalone_psu_cortexa53_0/bsp"

phy = bsp / (
    "libsrc/lwip220/src/lwip-2.2.0/"
    "contrib/ports/xilinx/netif/xemacpsif_physpeed.c"
)

uart_drivers = [
    bsp / "libsrc/uartps/src/xuartps_hw.c",
    ws / (
        "platform/zynqmp_fsbl/zynqmp_fsbl_bsp/"
        "libsrc/uartps/src/xuartps_hw.c"
    )
]

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest().upper()

def verify_patches():
    expected = (
        "8258C184250C98F576E69EEA9148F89DD"
        "34B356BF48A8C3E097266716CD32648"
    )

    if sha(phy) != expected:
        raise RuntimeError("Enclustra PHY patch mismatch")

    for path in uart_drivers:
        text = path.read_text(encoding="latin-1")

        if not re.search(
            r"void\s+outbyte\s*\(\s*char\s+c\s*\)"
            r"\s*\{\s*\(void\)c;\s*\}", text
        ):
            raise RuntimeError("UART TX patch missing: " + str(path))

        if not re.search(
            r"char\s+inbyte\s*\(\s*void\s*\)"
            r"\s*\{\s*return\s+0\s*;\s*\}", text
        ):
            raise RuntimeError("UART RX patch missing: " + str(path))

    print("ETHERNET_AND_UART_PATCHES_VERIFIED", flush=True)

def build(component, label):
    result = component.build()
    print(label, result, flush=True)

    if result != 0:
        raise RuntimeError(label + " failed")

verify_patches()

client = vitis.create_client()

try:
    # Bounded retries for delayed workspace-lock release.
    for attempt in range(12):
        try:
            client.set_workspace(path=ws.as_posix())
            break
        except Exception as exc:
            if "already in use" not in str(exc).lower():
                raise

            if attempt == 11:
                raise RuntimeError(
                    "Workspace remains locked. "
                    "Close the Vitis session using this workspace."
                ) from exc

            print(
                "WORKSPACE_LOCK_RETRY",
                attempt + 1,
                "/ 12",
                flush=True
            )
            time.sleep(5)

    print("WORKSPACE_OPENED", flush=True)

    platform = client.get_component(name="platform")

    domain = platform.get_domain(
        name="standalone_psu_cortexa53_0"
    )

    if "lwip220" not in str(domain.get_libs()):
        raise RuntimeError("lwIP registration lost")

    print("========== BUILD PLATFORM ==========", flush=True)

    build(platform, "PLATFORM_BUILD_RESULT")

    verify_patches()

    export = ws / "platform/export/platform"
    include = export / "sw/standalone_psu_cortexa53_0/include"

    old_include = (
        old_ws /
        "platform/export/platform/sw/standalone_psu_cortexa53_0/include"
    )

    def macro(path, name):
        pattern = (
            r"(?m)^\s*#define[ \t]+"
            + re.escape(name)
            + r"\b[ \t]*([^\r\n]*)"
        )
        match = re.search(
            pattern, path.read_text(encoding="latin-1")
        )
        return match.group(1).strip() if match else None

    for name in [
        "NO_SYS", "LWIP_DHCP", "LWIP_IPV4",
        "LWIP_IPV6", "LWIP_UDP", "LWIP_TCP"
    ]:
        old_value = macro(old_include / "lwipopts.h", name)
        new_value = macro(include / "lwipopts.h", name)

        if old_value != new_value:
            raise RuntimeError(
                "lwIP configuration mismatch: "
                + name
                + " OLD=" + str(old_value)
                + " NEW=" + str(new_value)
            )

    print("LWIP_CONFIGURATION_MATCH", flush=True)

    fsbl = export / "sw/boot/fsbl.elf"
    xpfm = export / "platform.xpfm"

    for path in [fsbl, xpfm]:
        if not path.is_file():
            raise RuntimeError("Missing platform artifact: " + str(path))

    print("========== CREATE APPLICATION ==========", flush=True)

    app_src = ws / "lwip_echo_server/src"

    if not (app_src / "app.yaml").is_file():
        client.create_app_component(
            name="lwip_echo_server",
            platform=xpfm.as_posix(),
            domain="standalone_psu_cortexa53_0",
            template="empty_application"
        )

    if not app_src.is_dir():
        raise RuntimeError("Application directory missing")

    # Import Phase2 firmware; retain new component metadata.
    firmware = source / "lwip_echo_server/src"

    for path in firmware.iterdir():
        if path.name in ("app.yaml", ".clangd"):
            continue

        destination = app_src / path.name

        if path.is_dir():
            shutil.copytree(
                path, destination, dirs_exist_ok=True
            )
        else:
            shutil.copy2(path, destination)

    hello = app_src / "helloworld.c"

    if hello.is_file() and not (firmware / hello.name).exists():
        hello.unlink()

    config_template = app_src / "platform_config.h.in"

    if not config_template.is_file():
        shutil.copy2(
            old_ws /
            "lwip_echo_server/src/platform_config.h.in",
            config_template
        )

    if not (app_src / "phase2_waveform_upload.h").is_file():
        raise RuntimeError("Phase2 waveform source missing")

    linker = (app_src / "lscript.ld").read_text()

    if not re.search(
        r"__waveform_ddr_start\s*=\s*0x40000000", linker
    ):
        raise RuntimeError("DDR reservation missing")

    print("========== REMOVE APPLICATION UART ==========", flush=True)

    platform_c = app_src / "platform.c"
    text = platform_c.read_text(encoding="latin-1")

    text = re.sub(
        r"(?ms)^[ \t]*#ifdef[ \t]+STDOUT_IS_16550\b"
        r".*?^[ \t]*#endif[^\r\n]*",
        "",
        text
    )

    platform_c.write_text(text, encoding="latin-1")

    for path in app_src.glob("*.c"):
        text = path.read_text(encoding="latin-1")

        text, count = re.subn(
            r"\b(?:xil_printf|print)\s*\(",
            "PHASE2_NO_LOG(",
            text
        )

        if count:
            text = (
                "#define PHASE2_NO_LOG(...) ((void)0)\n"
                + text
            )

            path.write_text(text, encoding="latin-1")

        if re.search(r"\bXUart\w+\s*\(", text):
            raise RuntimeError(
                "Direct UART application call: " + str(path)
            )

    print("APPLICATION_UART_REMOVED", flush=True)

    if "if (SourceId > 0x0AU)" not in (app_src / "echo.c").read_text(encoding="latin-1"):
        raise RuntimeError("SNBL UDP command gate missing")
    print("PHASE3_SNBL_FIRMWARE_SOURCE_VERIFIED", flush=True)
    print("========== BUILD APPLICATION ==========", flush=True)

    app = client.get_component(name="lwip_echo_server")
    build(app, "APPLICATION_BUILD_RESULT")

    elf = ws / "lwip_echo_server/build/lwip_echo_server.elf"

    if not elf.is_file():
        raise RuntimeError("Application ELF missing")

    verify_patches()

    print("ELF_SHA256=" + sha(elf), flush=True)
    print("FSBL_SHA256=" + sha(fsbl), flush=True)

finally:
    if callable(getattr(client, "dispose", None)):
        client.dispose()
    else:
        client.close()

print("PHASE3_VITIS_BUILD_PASS", flush=True)
