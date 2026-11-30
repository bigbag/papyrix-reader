"""Cancel the IP-loss timer in the C3 ESP-NETIF destructor."""

import hashlib
from pathlib import Path

SDK_REVISION = "esp-idf: release/v5.5 87912cd291"
SOURCE_SHA256 = "9a17ad33f5be792e3d78b21405bac00095957d7d3e6ccd6f76471b426da74137"
DECLARATION = "static void esp_netif_internal_dhcpc_cb(struct netif *netif);\n"
DESTROY = "#if ESP_DHCPS\n    dhcps_delete(esp_netif->dhcps);\n#endif\n    free(esp_netif);"
CANCEL = """#if LWIP_IPV4
    if (esp_netif->timer_running) {
        sys_untimeout(esp_netif_ip_lost_timer, esp_netif);
    }
#endif
"""


def patch_source(source):
    if hashlib.sha256(source.encode("utf-8")).hexdigest() != SOURCE_SHA256:
        raise RuntimeError("ESP-NETIF differs from the pinned C3 SDK; review the IP-loss timer backport")
    declaration = DECLARATION + "static void esp_netif_ip_lost_timer(void *arg);\n"
    destroy = DESTROY.replace("    free(esp_netif);", CANCEL + "    free(esp_netif);")
    return source.replace(DECLARATION, declaration, 1).replace(DESTROY, destroy, 1)


def prepare(env):
    platform = env.PioPlatform()
    lib_root = Path(platform.get_package_dir("framework-arduinoespressif32-libs"))
    versions = (lib_root / "esp32c3/versions.txt").read_text(encoding="utf-8")
    if SDK_REVISION not in versions.splitlines():
        raise RuntimeError("Arduino C3 SDK changed; review the ESP-NETIF backport")
    netif = Path(platform.get_package_dir("framework-espidf")) / "components/esp_netif"
    source = netif / "lwip/esp_netif_lwip.c"
    generated = Path(env.subst("$BUILD_DIR")) / "patched-esp-netif/esp_netif_lwip.inc"
    patched = patch_source(source.read_text(encoding="utf-8"))
    generated.parent.mkdir(parents=True, exist_ok=True)
    if not generated.exists() or generated.read_text(encoding="utf-8") != patched:
        generated.write_text(patched, encoding="utf-8")
    env.AppendUnique(CPPPATH=[str(generated.parent), str(source.parent), str(netif / "private_include")])


if "Import" in globals():
    Import("env")  # noqa: F821
    prepare(env)  # noqa: F821
