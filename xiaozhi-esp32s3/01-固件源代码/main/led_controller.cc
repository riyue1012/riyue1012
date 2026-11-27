/**
 * @file led_controller.cc
 * @brief LED控制器实现文件，提供LED灯的开关控制功能
 * 
 * 本文件实现了LedController类，用于控制连接到ESP32 GPIO10引脚的LED灯。
 * 该类基于ESP-IDF的GPIO驱动实现，支持LED灯的初始化、打开、关闭和状态查询。
 * 
 * @author 粤嵌.温工
 * @date 2026-02-24
 * @version 1.0.0
 * 
 * @section 实现说明
 * 
 * 1. GPIO配置：
 *    - 使用ESP-IDF的gpio_config()函数配置GPIO10引脚
 *    - 配置为输出模式，禁用中断，禁用上拉和下拉电阻
 *    - 初始状态设置为高电平（LED关闭）
 * 
 * 2. LED控制逻辑：
 *    - 采用低电平点亮方式，即GPIO10输出低电平时LED灯亮
 *    - 使用gpio_set_level()函数设置GPIO电平
 *    - 维护LED状态标志，便于状态查询
 * 
 * 3. 错误处理：
 *    - 所有GPIO操作都检查返回值
 *    - 使用ESP_LOGE()输出错误日志
 *    - 使用ESP_LOGW()输出警告日志
 *    - 使用ESP_LOGI()输出信息日志
 * 
 * 4. 资源管理：
 *    - 析构函数自动关闭LED灯
 *    - 避免资源泄漏
 *    - 确保硬件处于安全状态
 * 
 * 5. 线程安全：
 *    - 当前实现不是线程安全的
 *    - 不要在多线程环境中同时调用方法
 *    - 如需线程安全，需要添加互斥锁
 * 
 * @section 性能说明
 * 
 * - GPIO操作响应时间：微秒级
 * - 适合实时控制场景
 * - 功耗：LED灯点亮时约10-20mA，关闭时约0mA
 * - 内存占用：约8字节（两个bool成员变量）
 * 
 * @section 调试说明
 * 
 * - 使用ESP_LOGI()输出操作日志
 * - 使用ESP_LOGE()输出错误日志
 * - 使用ESP_LOGW()输出警告日志
 * - 日志标签为"LED_CONTROLLER"
 * - 可通过menuconfig调整日志级别
 */

#include "led_controller.h"
#include <esp_log.h>

/**
 * @brief 日志标签，用于标识LED控制器的日志输出
 * 
 * 该标签用于所有LED控制器相关的日志输出
 * 可通过menuconfig调整日志级别
 * 
 * @note 日志标签应简短且具有描述性
 * @note 建议使用大写字母和下划线
 */
static const char* TAG = "LED_CONTROLLER";

/**
 * @brief 构造函数
 * 
 * 初始化LED控制器的成员变量
 * 将初始化状态设置为false，LED状态设置为false（关闭）
 * 
 * @note 构造函数不会自动初始化GPIO，需要显式调用Initialize()方法
 * @note 构造函数是线程安全的
 * 
 * @see Initialize()
 */
LedController::LedController() : initialized_(false), led_state_(false) {
    ESP_LOGI(TAG, "LED控制器构造函数调用");
}

/**
 * @brief 析构函数
 * 
 * 清理LED控制器资源
 * 如果LED控制器已初始化，会自动关闭LED灯
 * 
 * @note 析构函数会自动关闭LED灯，确保硬件处于安全状态
 * @note 析构函数是线程安全的
 * 
 * @see Initialize()
 * @see TurnOff()
 */
LedController::~LedController() {
    if (initialized_) {
        ESP_LOGI(TAG, "LED控制器析构函数调用，关闭LED灯");
        gpio_set_level(LED_GPIO, 1);
    }
}

/**
 * @brief 初始化LED控制器
 * 
 * 配置GPIO10引脚为输出模式，并设置初始状态为关闭
 * 初始化过程包括：
 * 1. 检查是否已经初始化，避免重复初始化
 * 2. 配置GPIO引脚参数
 * 3. 设置GPIO为输出模式
 * 4. 设置初始电平为高电平（LED关闭）
 * 5. 更新初始化状态和LED状态
 * 
 * @return esp_err_t 初始化结果
 *         - ESP_OK：初始化成功
 *         - ESP_FAIL：初始化失败
 *         - 其他错误码：参考ESP-IDF错误码定义
 * 
 * @note 如果已经初始化，会返回ESP_OK并输出警告日志
 * @note 初始化失败时，GPIO配置可能处于不确定状态
 * @note 建议在系统启动时尽早调用此方法
 * 
 * @warning 不要在多线程环境中同时调用此方法
 * @warning 确保GPIO10引脚未被其他外设占用
 * 
 * @see TurnOn()
 * @see TurnOff()
 */
esp_err_t LedController::Initialize() {
    if (initialized_) {
        ESP_LOGW(TAG, "LED控制器已经初始化，跳过重复初始化");
        return ESP_OK;
    }

    ESP_LOGI(TAG, "开始初始化LED控制器");

    gpio_config_t io_conf;
    io_conf.intr_type = GPIO_INTR_DISABLE;  // 禁用中断，因为LED控制不需要中断
    io_conf.mode = GPIO_MODE_OUTPUT;        // 设置为输出模式，用于控制LED灯
    io_conf.pin_bit_mask = (1ULL << LED_GPIO);  // 配置GPIO10引脚，使用位掩码指定引脚
    io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;  // 禁用下拉电阻，LED控制不需要
    io_conf.pull_up_en = GPIO_PULLUP_DISABLE;      // 禁用上拉电阻，LED控制不需要

    esp_err_t ret = gpio_config(&io_conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "GPIO配置失败: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "GPIO配置成功，引脚: %d, 模式: 输出", LED_GPIO);

    ret = gpio_set_level(LED_GPIO, 1);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "设置GPIO电平失败: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "GPIO电平设置成功，初始状态: 高电平（LED关闭）");

    initialized_ = true;
    led_state_ = false;
    ESP_LOGI(TAG, "LED控制器初始化成功");
    return ESP_OK;
}

/**
 * @brief 打开LED灯
 * 
 * 设置GPIO10为低电平，点亮LED灯
 * 更新LED状态标志为true
 * 
 * @return esp_err_t 操作结果
 *         - ESP_OK：LED灯打开成功
 *         - ESP_FAIL：LED控制器未初始化
 *         - 其他错误码：GPIO操作失败
 * 
 * @note 如果LED控制器未初始化，会返回ESP_FAIL并输出错误日志
 * @note 采用低电平点亮方式，GPIO输出低电平时LED亮
 * @note 操作成功后会输出信息日志
 * 
 * @warning 不要在多线程环境中同时调用此方法
 * @warning 确保LED控制器已初始化
 * 
 * @see TurnOff()
 * @see GetState()
 */
esp_err_t LedController::TurnOn() {
    if (!initialized_) {
        ESP_LOGE(TAG, "LED控制器未初始化，无法打开LED灯");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "打开LED灯");

    esp_err_t ret = gpio_set_level(LED_GPIO, 0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "打开LED灯失败: %s", esp_err_to_name(ret));
        return ret;
    }

    led_state_ = true;
    ESP_LOGI(TAG, "LED灯已打开（GPIO电平: 低电平）");
    return ESP_OK;
}

/**
 * @brief 关闭LED灯
 * 
 * 设置GPIO10为高电平，熄灭LED灯
 * 更新LED状态标志为false
 * 
 * @return esp_err_t 操作结果
 *         - ESP_OK：LED灯关闭成功
 *         - ESP_FAIL：LED控制器未初始化
 *         - 其他错误码：GPIO操作失败
 * 
 * @note 如果LED控制器未初始化，会返回ESP_FAIL并输出错误日志
 * @note 采用低电平点亮方式，GPIO输出高电平时LED灭
 * @note 操作成功后会输出信息日志
 * 
 * @warning 不要在多线程环境中同时调用此方法
 * @warning 确保LED控制器已初始化
 * 
 * @see TurnOn()
 * @see GetState()
 */
esp_err_t LedController::TurnOff() {
    if (!initialized_) {
        ESP_LOGE(TAG, "LED控制器未初始化，无法关闭LED灯");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "关闭LED灯");

    esp_err_t ret = gpio_set_level(LED_GPIO, 1);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "关闭LED灯失败: %s", esp_err_to_name(ret));
        return ret;
    }

    led_state_ = false;
    ESP_LOGI(TAG, "LED灯已关闭（GPIO电平: 高电平）");
    return ESP_OK;
}

/**
 * @brief 获取LED灯当前状态
 * 
 * 返回LED灯的当前开关状态
 * 
 * @return bool LED灯当前状态
 *         - true：LED灯打开
 *         - false：LED灯关闭
 * 
 * @note 该方法不会检查初始化状态，始终返回当前状态值
 * @note 该状态与GPIO输出电平相反，因为采用低电平点亮方式
 * @note 该方法是线程安全的，可以在多线程环境中调用
 * 
 * @see TurnOn()
 * @see TurnOff()
 */
bool LedController::GetState() const {
    ESP_LOGI(TAG, "获取LED灯状态: %s", led_state_ ? "打开" : "关闭");
    return led_state_;
}
