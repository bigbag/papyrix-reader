"""Make the default C3 event worker stop after a queue marker."""

import hashlib
from pathlib import Path


EVENT_SOURCE_SHA256 = "30b9d6bf74d47ee2c2a5015866b3d01c1a04be404b2952f75108864c03cd8016"
DEFAULT_SOURCE_SHA256 = "40fbab2aa5e910ca74c82322bce6047f2205516f3d0d197866edae2bddb5d1b2"


def prepare(env):
    event = Path(env.PioPlatform().get_package_dir("framework-espidf")) / "components/esp_event"
    source = (event / "esp_event.c").read_text(encoding="utf-8")
    default = (event / "default_event_loop.c").read_text(encoding="utf-8")
    if (hashlib.sha256(source.encode()).hexdigest(), hashlib.sha256(default.encode()).hexdigest()) != (
        EVENT_SOURCE_SHA256, DEFAULT_SOURCE_SHA256
    ):
        raise RuntimeError("ESP-IDF event source changed; review the C3 default loop lifecycle")

    source = source.replace(
        "        err = esp_event_loop_run(event_loop, portMAX_DELAY);\n",
        """        err = esp_event_loop_run(event_loop, portMAX_DELAY);
        if (err == ESP_ERR_NOT_FINISHED) {
            esp_event_loop_instance_t* loop = args;
            __atomic_store_n(&loop->task, NULL, __ATOMIC_RELEASE);
            vTaskDelete(NULL);
            return;
        }
""",
    ).replace(
        "    while (xQueueReceive(loop->queue, &post, remaining_ticks) == pdTRUE) {\n",
        """    while (xQueueReceive(loop->queue, &post, remaining_ticks) == pdTRUE) {
        if (post.base == stopEvent) {
            return ESP_ERR_NOT_FINISHED;
        }
""",
    ).replace(
        "    // Find the task that currently executes the loop. It is safe to query loop->task since it is\n"
        "    // not mutated since loop creation. ENSURE THIS REMAINS TRUE.\n"
        "    if (loop->task == NULL) {",
        "    TaskHandle_t worker = __atomic_load_n(&loop->task, __ATOMIC_ACQUIRE);\n"
        "    if (worker == NULL) {",
    ).replace(
        "        if (loop->task != xTaskGetCurrentTaskHandle()) {",
        "        if (worker != xTaskGetCurrentTaskHandle()) {",
    ).replace("esp_err_t esp_event_isr_post_to(", "esp_err_t EVENT_ISR_ATTR esp_event_isr_post_to(")
    default = default.replace("esp_err_t esp_event_isr_post(", "esp_err_t EVENT_ISR_ATTR esp_event_isr_post(")

    output = Path(env.subst("$BUILD_DIR")) / "patched-esp-event"
    output.mkdir(parents=True, exist_ok=True)
    for name, content in (("esp_event.inc", source), ("default_event_loop.inc", default)):
        path = output / name
        if not path.exists() or path.read_text(encoding="utf-8") != content:
            path.write_text(content, encoding="utf-8")
    env.AppendUnique(CPPPATH=[str(output), str(event / "private_include")])


if "Import" in globals():
    Import("env")  # noqa: F821
    prepare(env)  # noqa: F821
