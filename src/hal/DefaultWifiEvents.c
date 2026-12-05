#if PAPYRIX_COOPERATIVE_WIFI_EVENT_WORKER
#include <esp_attr.h>
#include <esp_heap_caps.h>
#include <sdkconfig.h>

#if CONFIG_ESP_EVENT_POST_FROM_IRAM_ISR
#define EVENT_ISR_ATTR IRAM_ATTR
#else
#define EVENT_ISR_ATTR
#endif

static const char stopEvent[] = "papyrix_event_worker_stop";

#include "default_event_loop.inc"
#include "esp_event.inc"

static bool stopQueued;

static void restartWorker(void* loop) {
  ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
  esp_event_loop_run_task(loop);
}

esp_err_t papyrix_stop_default_event_worker(void) {
  esp_event_loop_instance_t* loop = s_default_loop;
  if (!loop) return ESP_OK;
  TaskHandle_t task = __atomic_load_n(&loop->task, __ATOMIC_ACQUIRE);
  if (!task) return ESP_OK;
  if (task == xTaskGetCurrentTaskHandle()) return ESP_ERR_INVALID_STATE;

  // Keep the registrations. Dispatch the earlier events before the worker stops.
  const TickType_t started = xTaskGetTickCount();
  const TickType_t timeout = pdMS_TO_TICKS(100);
  if (!stopQueued) {
    const esp_event_post_instance_t post = {.base = stopEvent};
    if (xQueueSendToBack(loop->queue, &post, timeout) != pdTRUE) return ESP_ERR_TIMEOUT;
    stopQueued = true;
  }
  while (__atomic_load_n(&loop->task, __ATOMIC_ACQUIRE)) {
    if (xTaskGetTickCount() - started >= timeout) return ESP_ERR_TIMEOUT;
    vTaskDelay(1);
  }
  stopQueued = false;
  return ESP_OK;
}

esp_err_t papyrix_start_default_event_worker(void) {
  esp_event_loop_instance_t* loop = s_default_loop;
  if (!loop) return ESP_OK;
  if (stopQueued) {
    const esp_err_t result = papyrix_stop_default_event_worker();
    if (result != ESP_OK) return result;
  } else if (__atomic_load_n(&loop->task, __ATOMIC_ACQUIRE)) {
    return ESP_OK;
  }

  stopQueued = false;
  if (heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < ESP_TASKD_EVENT_STACK) return ESP_ERR_NO_MEM;
  TaskHandle_t task;
  if (xTaskCreatePinnedToCore(restartWorker, "sys_evt", ESP_TASKD_EVENT_STACK, loop, ESP_TASKD_EVENT_PRIO, &task, 0) !=
      pdPASS) {
    return ESP_ERR_NO_MEM;
  }
  __atomic_store_n(&loop->task, task, __ATOMIC_RELEASE);
  xTaskNotifyGive(task);
  return ESP_OK;
}
#endif
