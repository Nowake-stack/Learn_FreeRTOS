/*
 * ============================================================================
 * FreeRTOS 实验 02：队列（Queue）—— 跨核生产者 & 消费者模型
 * ============================================================================
 *
 * 【本实验核心 API 速查（需包含 #include "freertos/queue.h"）】
 *
 * 1. xQueueCreate(uxQueueLength, uxItemSize)
 *    - 作用：在动态内存（Heap）中创建一个 FIFO（先进先出）队列
 *    - 参数1 uxQueueLength ：队列长度（最多能缓存多少条消息）
 *    - 参数2 uxItemSize    ：每条消息占用的字节数（通常用 sizeof(数据类型)）
 *    - 返回值              ：成功返回队列句柄（QueueHandle_t）；内存不足返回 NULL
 *
 * 2. xQueueSend(xQueue, pvItemToQueue, xTicksToWait)
 *    - 作用：向队列【尾部】写入一条消息（底层按值拷贝，发完后原变量可放心修改）
 *    - 参数1 xQueue        ：目标队列句柄
 *    - 参数2 pvItemToQueue ：指向待发送数据的指针（传地址，如 &data）
 *    - 参数3 xTicksToWait  ：如果队列已满，最多阻塞等待多久（单位 Tick）：
 *                            * 0                ：不等待，满了立刻返回失败
 *                            * pdMS_TO_TICKS(n) ：最多等 n 毫秒
 *                            * portMAX_DELAY    ：死等，直到队列腾出空位
 *    - 返回值              ：pdPASS（发送成功） / errQUEUE_FULL（超时仍满，发送失败）
 *
 * 3. xQueueReceive(xQueue, pvBuffer, xTicksToWait)
 *    - 作用：从队列【头部】取出一条消息（取出后该消息会从队列中删除）
 *    - 参数1 xQueue        ：目标队列句柄
 *    - 参数2 pvBuffer      ：接收数据的缓冲区指针（传地址，如 &rx_data）
 *    - 参数3 xTicksToWait  ：如果队列为空，最多阻塞等待多久（消费者常用 portMAX_DELAY）
 *    - 返回值              ：pdPASS（接收成功） / pdFALSE（超时仍为空）
 *
 * 【注意】以上函数只能在“任务”中调用；如果在中断（ISR）里操作队列，
 *         必须换用带 FromISR 后缀的版本（如 xQueueSendFromISR）。
 * ============================================================================
 */

#include <stdio.h>
#include "freertos/FreeRTOS.h" // FreeRTOS 核心头文件（必须放在 task.h / queue.h 之前）
#include "freertos/task.h"     // 任务管理 API（xTaskCreatePinnedToCore、vTaskDelay 等）
#include "freertos/queue.h"    // 队列管理 API（xQueueCreate、xQueueSend、xQueueReceive 等）
#include "esp_log.h"           // ESP-IDF 日志系统（ESP_LOGI / ESP_LOGW / ESP_LOGE）

// 日志标签，串口打印时会自动显示为：I (毫秒时间戳) LEARN_QUEUE: ...
static const char *TAG = "LEARN_QUEUE";

/*
 * 1. 定义任务间传递的数据包结构体
 *    队列不仅可以传 int/float，还可以直接传递自定义结构体。
 *    因为队列是“值拷贝”，结构体不宜过大（一般几十字节以内），
 *    如果数据很大（如几 KB 的图片/缓冲），通常改为传递指针。
 */
typedef struct {
    int   id;           // 数据包序号（用于观察顺序和是否丢包）
    float temperature;  // 模拟温度值（°C）
    float humidity;     // 模拟湿度值（%）
} sensor_data_t;

/*
 * 2. 定义全局队列句柄（QueueHandle_t 本质是一个指针）
 *    加 static 限制仅当前 .c 文件可见；生产者与消费者通过同一个句柄访问队列。
 */
static QueueHandle_t sensor_queue = NULL;

/*
 * ============================================================================
 * 生产者任务（绑定在 Core 0）
 * 职责：每隔 1 秒生成一条模拟温湿度数据，发送到队列尾部
 * ============================================================================
 */
void sensor_task(void *pvParameters)
{
    // 初始化本地结构体变量（存放在 sensor_task 自己的任务栈中）
    sensor_data_t data = {
        .id = 0,
        .temperature = 25.0f,
        .humidity = 60.0f
    };

    while (1) {
        // 模拟传感器数值变化
        data.id++;
        data.temperature += 0.5f;
        data.humidity    -= 0.2f;

        /*
         * 将 data 的内容【拷贝】一份写入 sensor_queue 队尾：
         * - 参数1：sensor_queue       -> 目标队列句柄
         * - 参数2：&data              -> 必须传变量地址（void *），内核会按 sizeof(sensor_data_t) 拷贝
         * - 参数3：pdMS_TO_TICKS(100) -> 若队列已满，当前任务进入阻塞态最多等 100ms
         *                                若 100ms 内消费者腾出空位则写入并返回 pdPASS；
         *                                若超时仍满则返回 errQUEUE_FULL（不会死等卡死采集任务）
         */
        if (xQueueSend(sensor_queue, &data, pdMS_TO_TICKS(100)) == pdPASS) {
            ESP_LOGI(TAG, "[生产者 Core=%d] 已发送 #%d (温度=%.1f, 湿度=%.1f)",
                     xPortGetCoreID(), data.id, data.temperature, data.humidity);
        } else {
            // ESP_LOGW 为黄色警告日志，方便在串口中一眼发现队列满/丢包现象
            ESP_LOGW(TAG, "[生产者] 队列已满，#%d 发送失败!", data.id);
        }

        // 阻塞延时 1000ms（期间主动让出 Core 0 给其他任务和空闲任务喂狗）
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

/*
 * ============================================================================
 * 消费者任务（绑定在 Core 1）
 * 职责：阻塞等待队列中的新数据，一旦有数据到达立刻被唤醒并打印处理
 * ============================================================================
 */
void process_task(void *pvParameters)
{
    // 用于存放从队列中取出来的数据副本
    sensor_data_t rx_data;

    while (1) {
        /*
         * 从 sensor_queue 队头读取一条数据到 rx_data 中（读完后该条数据从队列移除）：
         * - 参数1：sensor_queue  -> 目标队列句柄
         * - 参数2：&rx_data      -> 接收缓冲区地址，内核会把队列里的字节拷贝到这里
         * - 参数3：portMAX_DELAY -> 无限期阻塞等待：
         *                           * 队列空时，任务自动进入【阻塞态】休眠，0% CPU 占用，
         *                             Core 1 空闲任务正常喂狗，所以无需额外写 vTaskDelay；
         *                           * 一旦生产者调用 xQueueSend 写入数据，本任务立刻被唤醒！
         */
        if (xQueueReceive(sensor_queue, &rx_data, portMAX_DELAY) == pdPASS) {
            ESP_LOGI(TAG, "  ---> [消费者 Core=%d] 收到 #%d | 温度=%.1f°C, 湿度=%.1f%%",
                     xPortGetCoreID(), rx_data.id, rx_data.temperature, rx_data.humidity);

            /*
             * 【进阶小实验】
             * 跑通原版后，取消下面这行注释重新烧录：
             * 模拟消费者处理很慢（2.5 秒才处理一条，而生产者 1 秒发一条），
             * 可以观察队列先缓存满 5 条，随后生产者触发 "队列已满，发送失败!" 警告。
             */
            vTaskDelay(pdMS_TO_TICKS(2500));
        }
    }
}

/*
 * ============================================================================
 * 入口函数 app_main（ESP-IDF 自动创建的主任务，默认运行在 Core 0，优先级 1）
 * ============================================================================
 */
void app_main(void)
{
    /*
     * 3. 创建队列（注意：一定要在创建使用该队列的任务【之前】先创建队列！）
     *    - 长度 = 5                     -> 最多同时缓存 5 条未消费的数据
     *    - 单条大小 = sizeof(sensor_data_t) -> 每条占 12 字节（int 4B + float 4B + float 4B）
     */
    sensor_queue = xQueueCreate(5, sizeof(sensor_data_t));
    if (sensor_queue == NULL) {
        // ESP_LOGE 为红色错误日志；养成检查返回值的习惯，防止对 NULL 句柄操作导致重启
        ESP_LOGE(TAG, "队列创建失败（内存不足）!");
        return;
    }

    /*
     * 4. 创建生产者任务与消费者任务，分别绑定到不同核心实现真正并行
     *    参数依次为：(任务函数, 任务名, 栈大小[字节], 传入参数, 优先级, 任务句柄, 绑定核心0/1)
     */
    xTaskCreatePinnedToCore(sensor_task,  "Sensor_Task",  3072, NULL, 2, NULL, 0); // Core 0
    xTaskCreatePinnedToCore(process_task, "Process_Task", 3072, NULL, 2, NULL, 1); // Core 1

    // app_main 执行完毕后会自动删除自身，已创建的 sensor_task 和 process_task 继续运行
}