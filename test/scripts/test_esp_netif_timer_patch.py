#!/usr/bin/env python3
"""Check that ESP-NETIF destroys only the timer that its interface owns."""

import argparse
import os
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[2]

FIXTURE = r'''
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#define LWIP_IPV4 1
#define ESP_DHCPS 0
#define ESP_OK 0
typedef int esp_err_t;
struct netif { bool timer_running; void *ip_info, *ip_info_old, *if_key, *if_desc, *lwip_netif, *hostname; };
typedef struct netif esp_netif_t;
typedef struct { esp_netif_t *esp_netif; } esp_netif_api_msg_t;
enum { ESP_NETIF_STOPPED };
static struct { void *callback_fn; } netif_callback;
static esp_netif_t sta = {.timer_running = true}, other = {.timer_running = true};
static bool freed;
static void esp_netif_ip_lost_timer(void *arg) { (void)arg; }
static void unrelated_timer(void *arg) { (void)arg; }
static struct { void (*callback)(void *); void *arg; bool pending; } timers[] = {
    {esp_netif_ip_lost_timer, &sta, true},
    {esp_netif_ip_lost_timer, &other, true},
    {unrelated_timer, &sta, true},
};
static void sys_untimeout(void (*callback)(void *), void *arg) {
    if (freed) abort();
    for (size_t i = 0; i < sizeof(timers) / sizeof(*timers); ++i) {
        if (timers[i].callback == callback && timers[i].arg == arg) timers[i].pending = false;
    }
}
static void release(void *ptr) { if (ptr == &sta) freed = true; }
#define free release
static void esp_netif_remove_from_list_unsafe(esp_netif_t *netif) { (void)netif; }
static int esp_netif_get_nr_of_ifs(void) { return 1; }
static void netif_remove_ext_callback(void *callback) { (void)callback; }
static void esp_netif_lwip_remove(esp_netif_t *netif) { (void)netif; }
static void esp_netif_destroy_related(esp_netif_t *netif) { (void)netif; }
static void esp_netif_update_default_netif(esp_netif_t *netif, int reason) { (void)netif; (void)reason; }
'''

CHECK = r'''
int main(void) {
    esp_netif_api_msg_t request = {&sta};
    if (esp_netif_destroy_api(&request) != ESP_OK || !freed || timers[0].pending ||
        !timers[1].pending || !timers[2].pending) {
        fputs("ESP-NETIF must cancel the owned timer before it frees the interface\n", stderr);
        return 1;
    }
    return 0;
}
'''


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--idf", type=Path, default=ROOT / ".pio/packages/framework-espidf")
    parser.add_argument("--stock", action="store_true")
    args = parser.parse_args()
    source = (args.idf / "components/esp_netif/lwip/esp_netif_lwip.c").read_text(encoding="utf-8")
    if not args.stock:
        sys.path.insert(0, str(ROOT / "scripts"))
        from patch_esp_netif import patch_source

        source = patch_source(source)
    destructor = re.search(r"^static esp_err_t esp_netif_destroy_api\(esp_netif_api_msg_t \*msg\)\n\{.*?^\}", source, re.M | re.S)
    with TemporaryDirectory() as folder:
        case = Path(folder) / "stop.c"
        exe = Path(folder) / "stop"
        case.write_text(FIXTURE + destructor[0] + CHECK, encoding="utf-8")
        subprocess.run([os.environ.get("CC", "cc"), "-std=c17", str(case), "-o", str(exe)], check=True)
        return subprocess.run([str(exe)]).returncode


if __name__ == "__main__":
    raise SystemExit(main())
