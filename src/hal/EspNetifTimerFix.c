#if PAPYRIX_TARGET_XTEINK_C3
#include <sdkconfig.h>

#if CONFIG_LWIP_IRAM_OPTIMIZATION
#error Review ESP-NETIF IRAM placement before enabling this backport.
#endif

#define ESP_NETIF_COMPONENT_BUILD 1
#include "esp_netif_lwip.inc"
#endif
