#!/usr/bin/env python3
"""Check the default Wi-Fi event worker queue, stop, and restart on the host."""

import argparse
import os
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[2]


class BuildEnv:
    def __init__(self, idf, output):
        self.idf = idf
        self.output = output

    def PioPlatform(self):
        return self

    def get_package_dir(self, name):
        assert name == 'framework-espidf'
        return self.idf

    def subst(self, key):
        assert key == '$BUILD_DIR'
        return str(self.output)

    def AppendUnique(self, CPPPATH):
        self.includes = CPPPATH


KERNEL = r'''
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_event.h"
#include "esp_event_internal.h"

#define ESP_LOGD(...) ((void)0)
#define ESP_LOGE(...) abort()
#define configUSE_16_BIT_TICKS 0
#define ESP_TASKD_EVENT_STACK 4096
#define ESP_TASKD_EVENT_PRIO 20
#define pdTRUE 1
#define pdPASS 1
#define portMAX_DELAY UINT32_MAX
#define pdMS_TO_TICKS(ms) (ms)
#ifndef SLIST_FOREACH_SAFE
#define SLIST_FOREACH_SAFE(it, list, field, tmp) \
    for ((it) = SLIST_FIRST(list); (it) && ((tmp) = SLIST_NEXT(it, field), 1); (it) = (tmp))
#endif

typedef uint32_t TickType_t;
struct Queue { esp_event_post_instance_t items[4]; size_t size; };
struct Task { void (*entry)(void*); void* arg; bool live; };
static struct Queue queue;
static struct Task task;
static TaskHandle_t current;
static jmp_buf scheduler;
static TickType_t ticks;
static bool runOnDelay;
static size_t largestFreeBlock = ESP_TASKD_EVENT_STACK;
static bool failTaskCreation;
static size_t heap_caps_get_largest_free_block(unsigned caps) { (void)caps; return largestFreeBlock; }
static const char eventBase[] = "payload", cleanupBase[] = "cleanup";
static const char* const esp_event_handler_cleanup = cleanupBase;
static void esp_event_loop_run_task(void* args);
static esp_err_t esp_event_loop_run(esp_event_loop_handle_t loop, TickType_t wait);

static void schedule(void (*entry)(void*), void* arg) {
    if (!task.live) return;
    current = &task;
    if (setjmp(scheduler) == 0) entry(arg);
    current = NULL;
}
static TaskHandle_t xTaskGetCurrentTaskHandle(void) { return current; }
static TickType_t xTaskGetTickCount(void) { return ticks; }
static void vTaskDelay(TickType_t wait) {
    ticks += wait;
    if (runOnDelay) schedule(esp_event_loop_run_task, task.arg);
}
static void vTaskDelete(TaskHandle_t target) {
    assert(target == NULL && current == &task);
    task.live = false;
    longjmp(scheduler, 1);
}
static void vTaskSuspend(TaskHandle_t target) { (void)target; abort(); }
static int ulTaskNotifyTake(int clear, TickType_t wait) { (void)clear; (void)wait; return 1; }
static void xTaskNotifyGive(TaskHandle_t target) { schedule(target->entry, target->arg); }
static int xTaskCreatePinnedToCore(void (*entry)(void*), const char* name, int stack, void* arg,
                                   int priority, TaskHandle_t* out, int core) {
    (void)name; (void)stack; (void)priority; (void)core;
    assert(!task.live);
    if (failTaskCreation) return 0;
    task = (struct Task){entry, arg, true};
    *out = &task;
    return pdPASS;
}
static int xQueueSendToBack(QueueHandle_t q, const esp_event_post_instance_t* item, TickType_t wait) {
    if (q->size == sizeof(q->items) / sizeof(*q->items)) {
        ticks += wait;
        return 0;
    }
    q->items[q->size++] = *item;
    return pdTRUE;
}
static int xQueueReceive(QueueHandle_t q, esp_event_post_instance_t* item, TickType_t wait) {
    assert(wait == portMAX_DELAY);
    if (!q->size) longjmp(scheduler, 1);
    *item = q->items[0];
    --q->size;
    memmove(q->items, q->items+1, q->size * sizeof(*q->items));
    return pdTRUE;
}
static void xSemaphoreTakeRecursive(SemaphoreHandle_t m, TickType_t wait) { (void)m; (void)wait; }
static void xSemaphoreGiveRecursive(SemaphoreHandle_t m) { (void)m; }
static void post_instance_delete(esp_event_post_instance_t* post) { (void)post; }
static void loop_remove_handler(esp_event_remove_handler_context_t* ctx) { (void)ctx; abort(); }
static void handler_execute(esp_event_loop_instance_t* loop, esp_event_handler_node_t* handler,
                            esp_event_post_instance_t post) {
    (void)loop;
    handler->handler_ctx->handler(post.base, post.id);
}
'''

SCENARIO = r'''
#include "DefaultWifiEvents.c"

static int lastId;
static void receive(esp_event_base_t base, int32_t id) {
    assert(base == eventBase && "stop marker reached the application");
    assert(id == lastId + 1);
    lastId = id;
}
static void enqueue(int32_t id) {
    const esp_event_post_instance_t post = {.base = eventBase, .id = id};
    assert(xQueueSendToBack(&queue, &post, 0) == pdTRUE);
}

int main(void) {
    esp_event_loop_instance_t loop = {.queue = &queue};
    esp_event_loop_node_t node = {0};
    esp_event_handler_instance_context_t context = {.handler = receive};
    esp_event_handler_node_t handler = {.handler_ctx = &context};
    SLIST_INSERT_HEAD(&loop.loop_nodes, &node, next);
    SLIST_INSERT_HEAD(&node.handlers, &handler, next);
    s_default_loop = &loop;
    largestFreeBlock = ESP_TASKD_EVENT_STACK - 1;
    assert(papyrix_start_default_event_worker() == ESP_ERR_NO_MEM);
    assert(!task.live && !loop.task);
    largestFreeBlock = ESP_TASKD_EVENT_STACK;
    failTaskCreation = true;
    assert(papyrix_start_default_event_worker() == ESP_ERR_NO_MEM);
    assert(!task.live && !loop.task);
    failTaskCreation = false;
    assert(papyrix_start_default_event_worker() == ESP_OK);
    largestFreeBlock = 0;
    assert(papyrix_start_default_event_worker() == ESP_OK);
    largestFreeBlock = ESP_TASKD_EVENT_STACK;
    enqueue(1);

    assert(papyrix_stop_default_event_worker() == ESP_ERR_TIMEOUT);
    enqueue(2);
    runOnDelay = true;
    largestFreeBlock = ESP_TASKD_EVENT_STACK - 1;
    assert(papyrix_start_default_event_worker() == ESP_ERR_NO_MEM);
    assert(!task.live && lastId == 1);
    largestFreeBlock = ESP_TASKD_EVENT_STACK;
    assert(papyrix_start_default_event_worker() == ESP_OK);
    assert(task.live && lastId == 2);
    enqueue(3);
    runOnDelay = false;
    assert(papyrix_stop_default_event_worker() == ESP_ERR_TIMEOUT);
    const TickType_t beforeRestart = xTaskGetTickCount();
    assert(papyrix_start_default_event_worker() == ESP_ERR_TIMEOUT);
    assert(xTaskGetTickCount() - beforeRestart == pdMS_TO_TICKS(100));
    enqueue(4);
    runOnDelay = true;
    assert(papyrix_start_default_event_worker() == ESP_OK);
    assert(task.live && lastId == 4);
    assert(papyrix_stop_default_event_worker() == ESP_OK);
    assert(!task.live);

    assert(papyrix_start_default_event_worker() == ESP_OK);
    for (int id = 5; id <= 8; ++id) enqueue(id);
    runOnDelay = false;
    assert(papyrix_stop_default_event_worker() == ESP_ERR_TIMEOUT);
    assert(papyrix_start_default_event_worker() == ESP_OK);
    schedule(esp_event_loop_run_task, &loop);
    assert(lastId == 8);
    runOnDelay = true;
    assert(papyrix_stop_default_event_worker() == ESP_OK);
    assert(!task.live);
    puts("ESP event worker preserves FIFO and restarts after a stop timeout");
}
'''

PUBLIC_TYPES = r'''
#pragma once
#include <stdint.h>
typedef struct Task* TaskHandle_t;
typedef struct Queue* QueueHandle_t;
typedef void* SemaphoreHandle_t;
typedef void* esp_event_loop_handle_t;
typedef const char* esp_event_base_t;
typedef void (*esp_event_handler_t)(esp_event_base_t, int32_t);
typedef int esp_err_t;
enum { ESP_OK, ESP_ERR_NOT_FINISHED, ESP_ERR_INVALID_STATE, ESP_ERR_NO_MEM, ESP_ERR_TIMEOUT };
'''

def function(source, name):
    return re.search(rf'^[^\n]+ {name}\([^\n]+\)\n\{{.*?^\}}', source, re.M | re.S)[0]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--idf', type=Path, default=ROOT / '.pio/packages/framework-espidf')
    parser.add_argument('--stock', action='store_true')
    args = parser.parse_args()
    event = args.idf / 'components/esp_event'
    if not event.is_dir():
        parser.error('Install the pinned ESP-IDF source with: pio pkg install -e default')

    sys.path.insert(0, str(ROOT / 'scripts'))
    from patch_esp_event import prepare

    with TemporaryDirectory() as folder:
        work = Path(folder)
        env = BuildEnv(args.idf, work)
        prepare(env)
        source = (event / 'esp_event.c' if args.stock else work / 'patched-esp-event/esp_event.inc').read_text()
        worker = function(source, 'esp_event_loop_run_task')
        dispatch = function(source, 'esp_event_loop_run')
        (work / 'esp_event.inc').write_text(KERNEL + worker + '\n' + dispatch)
        (work / 'default_event_loop.inc').write_text(
            '#include "esp_event.h"\nstatic esp_event_loop_handle_t s_default_loop;\n')
        (work / 'esp_event.h').write_text(PUBLIC_TYPES)
        (work / 'esp_attr.h').touch()
        (work / 'esp_heap_caps.h').write_text('#pragma once\n#define MALLOC_CAP_8BIT 1\n')
        (work / 'sdkconfig.h').touch()
        case = work / 'test.c'
        exe = work / ('test.exe' if os.name == 'nt' else 'test')
        case.write_text(SCENARIO)
        subprocess.run([os.environ.get('CC', 'cc'), '-std=c17', '-DPAPYRIX_COOPERATIVE_WIFI_EVENT_WORKER=1',
                        '-I', str(work), '-I', str(ROOT / 'src/hal'), '-I', env.includes[1],
                        str(case), '-o', str(exe)], check=True)
        return subprocess.run([str(exe)], cwd=work).returncode


if __name__ == '__main__':
    raise SystemExit(main())
