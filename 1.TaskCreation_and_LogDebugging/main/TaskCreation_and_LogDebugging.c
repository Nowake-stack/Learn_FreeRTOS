#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

/* ============================================================================
 * FreeRTOS 命名前缀速查（看函数名/参数名即可知类型）
 * ----------------------------------------------------------------------------
 * 函数前缀（返回值）：v = void | x = BaseType_t/句柄 | ux = UBaseType_t(无符号整数)
 * 参数前缀（类型）：  pv = void* 指针 | pc = char* 字符串 | x/ux = 整数或句柄
 * ============================================================================
 * 常用任务 (Task) API（需包含 freertos/FreeRTOS.h 和 freertos/task.h）
 * ----------------------------------------------------------------------------
 * 1. 创建并绑核运行任务：
 *    BaseType_t xTaskCreatePinnedToCore(
 *        pvTaskCode,     // 任务函数名，格式固定为 void func(void *pvParameters)
 *        pcName,         // 任务名称字符串（调试用），如 "Task_A"
 *        usStackDepth,   // 任务栈大小（ESP-IDF 单位为字节 Byte，用日志建议 >=2048）
 *        pvParameters,   // 传入任务函数的参数指针，不用填 NULL
 *        uxPriority,     // 优先级（数字越大越高；0=空闲任务，app_main=1，常用 1~10）
 *        pvCreatedTask,  // 传出任务句柄地址 (&handle)，用于后续删/挂起；不用填 NULL
 *        xCoreID         // 绑定核心：0=Core0，1=Core1，tskNO_AFFINITY=自动分配
 *    );                  // 返回值：pdPASS 成功
 *    注：标准 xTaskCreate() 等价于去掉 xCoreID（默认不绑核）。
 *
 * 2. 阻塞延时（让出 CPU，避免触发看门狗）：
 *    void vTaskDelay(pdMS_TO_TICKS(ms));
 *    注：参数单位是 Tick（ESP-IDF 默认 1 Tick = 10ms），用 pdMS_TO_TICKS() 换算毫秒。
 *
 * 3. 状态查询（参数 xTask 填 NULL 表示查询当前任务自身）：
 *    - xPortGetCoreID()                   : 返回当前运行的 CPU 核心 (0 或 1)
 *    - uxTaskPriorityGet(NULL)            : 返回当前任务优先级
 *    - uxTaskGetStackHighWaterMark(NULL)  : 返回历史最小剩余栈字节数（越近 0 越危险）
 * ============================================================================ */

static const char *TAG = "LEARN_TASK";

/* ============================================================================
 * ESP_LOGx 日志宏说明（需包含 #include "esp_log.h"）
 * ----------------------------------------------------------------------------
 * 1. 用法：ESP_LOGI(TAG, "格式字符串", 参数...);   // 与 printf 相同，自动换行
 *    输出格式：I (开机毫秒数) TAG: 日志内容
 *
 * 2. 日志等级（按严重程度从高到低，默认输出到 Info 级）：
 *    - ESP_LOGE(TAG, ...) : Error   错误（红色）
 *    - ESP_LOGW(TAG, ...) : Warn    警告（黄色）
 *    - ESP_LOGI(TAG, ...) : Info    信息（绿色）
 *    - ESP_LOGD(TAG, ...) : Debug   调试（白色，默认隐藏）
 *    - ESP_LOGV(TAG, ...) : Verbose 详尽（白色，默认隐藏）
 *
 * 3. 输出链路：ESP-IDF 启动时已将标准输出自动绑定到 UART0 (115200 bps)，
 *    通过板载 USB 转串口芯片输出到电脑串口监视器（无需手动初始化串口）。
 *
 * 4. 注意事项：禁止在硬件中断服务函数 (ISR) 中调用 ESP_LOGx 或 printf！
 * ============================================================================ */

// 任务 1：每 1000ms 打印一次
void task_a(void *pvParameters)
{
    int count = 0;
    while (1) {
        // xPortGetCoreID() 获取当前运行的 CPU 核心 (0 或 1)
        // uxTaskGetStackHighWaterMark(NULL) 查看历史最小剩余栈空间（字节）
        // 参数：任务句柄（填 NULL 查自己）
        ESP_LOGI(TAG, "[Task A] count=%d | Core=%d | MinFreeStack=%u bytes",
                 count++, xPortGetCoreID(), (unsigned int)uxTaskGetStackHighWaterMark(NULL));

        // 阻塞延时 1000ms：期间主动让出 CPU，不会触发看门狗
        vTaskDelay(pdMS_TO_TICKS(1000));
         /*参数 xTicksToDelay：要延时的 系统节拍数（Tick），不是毫秒！
          配合 pdMS_TO_TICKS(ms)：把毫秒自动换算成 Tick（ESP-IDF 默认 1 Tick = 10ms，所以 pdMS_TO_TICKS(1000) = 100 个 Tick）。
          注意：如果传入小于 10ms（比如 pdMS_TO_TICKS(5)），换算结果可能是 0，不会延时；需要毫秒级以下延时时用硬件定时器或 esp_rom_delay_us。*/
    }
}

// 任务 2：每 500ms 打印一次
void task_b(void *pvParameters)
{
    int count = 0;
    while (1) {
        ESP_LOGI(TAG, "[Task B] count=%d | Core=%d | MinFreeStack=%u bytes",
                 count++, xPortGetCoreID(), (unsigned int)uxTaskGetStackHighWaterMark(NULL));
        vTaskDelay(pdMS_TO_TICKS(500)); //阻塞延时
        /*参数 xTicksToDelay：要延时的 系统节拍数（Tick），不是毫秒！
          配合 pdMS_TO_TICKS(ms)：把毫秒自动换算成 Tick（ESP-IDF 默认 1 Tick = 10ms，所以 pdMS_TO_TICKS(1000) = 100 个 Tick）。
          注意：如果传入小于 10ms（比如 pdMS_TO_TICKS(5)），换算结果可能是 0，不会延时；需要毫秒级以下延时时用硬件定时器或 esp_rom_delay_us。*/
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "app_main 启动! 当前运行在 Core=%d, 优先级=%u",
             xPortGetCoreID(), (unsigned int)uxTaskPriorityGet(NULL));

    // 创建任务 A，绑定到 Core 0，栈 3072 字节，优先级 2
    xTaskCreatePinnedToCore(task_a, "Task_A", 3072, NULL, 2, NULL, 0);

    // 创建任务 B，绑定到 Core 1，栈 3072 字节，优先级 2
    xTaskCreatePinnedToCore(task_b, "Task_B", 3072, NULL, 2, NULL, 1);

    ESP_LOGI(TAG, "两个任务创建完毕,app_main 即将退出（子任务会继续运行）");
}