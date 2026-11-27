/**
 * @file led_controller.h
 * @brief LED控制器头文件，提供LED灯的开关控制功能
 * 
 * 本文件定义了LedController类，用于控制连接到ESP32 GPIO10引脚的LED灯。
 * 该类基于ESP-IDF的GPIO驱动实现，支持LED灯的初始化、打开、关闭和状态查询。
 * 
 * @author 粤嵌.温工
 * @date 2026-02-24
 * @version 1.0.0
 * 
 * @section 使用说明
 * 
 * 1. 初始化LED控制器：
 *    - 在使用LED控制器之前，必须先调用Initialize()方法进行初始化
 *    - 初始化过程会配置GPIO10为输出模式，并设置初始状态为关闭
 *    - 初始化成功返回ESP_OK，失败返回相应的错误码
 * 
 * 2. 控制LED灯：
 *    - 使用TurnOn()方法打开LED灯，设置GPIO10为低电平
 *    - 使用TurnOff()方法关闭LED灯，设置GPIO10为高电平
 *    - 使用GetState()方法获取LED灯的当前状态
 * 
 * 3. 硬件连接：
 *    - LED灯连接到GPIO10引脚
 *    - LED灯采用低电平点亮方式（GPIO10输出低电平时LED亮）
 *    - 建议在LED电路中串联适当的限流电阻（通常为220Ω-1kΩ）
 * 
 * 4. 注意事项：
 *    - GPIO10引脚在ESP32启动时可能有特殊用途，使用前请确认引脚未被占用
 *    - 避免频繁开关LED灯，以免影响LED寿命
 *    - 在析构函数中会自动关闭LED灯，无需手动关闭
 * 
 * 5. 示例代码：
 *    @code
 *    #include "led_controller.h"
 *    
 *    // 创建LED控制器实例
 *    LedController led_controller;
 *    
 *    // 初始化LED控制器
 *    if (led_controller.Initialize() != ESP_OK) {
 *        ESP_LOGE(TAG, "LED控制器初始化失败");
 *        return;
 *    }
 *    
 *    // 打开LED灯
 *    led_controller.TurnOn();
 *    
 *    // 获取LED灯状态
 *    bool state = led_controller.GetState();
 *    ESP_LOGI(TAG, "LED灯状态: %s", state ? "打开" : "关闭");
 *    
 *    // 关闭LED灯
 *    led_controller.TurnOff();
 *    @endcode
 * 
 * 6. 错误处理：
 *    - ESP_OK：操作成功
 *    - ESP_FAIL：操作失败
 *    - 其他错误码：参考ESP-IDF错误码定义
 * 
 * 7. 性能说明：
 *    - GPIO操作响应时间：微秒级
 *    - 适合实时控制场景
 *    - 功耗：LED灯点亮时约10-20mA，关闭时约0mA
 * 
 * 8. 兼容性：
 *    - 支持ESP32全系列芯片
 *    - 兼容ESP-IDF v4.4及以上版本
 *    - 可与其他GPIO模块同时使用
 */

#ifndef LED_CONTROLLER_H
#define LED_CONTROLLER_H

#include <esp_err.h>
#include <driver/gpio.h>

/**
 * @brief LED控制器类，用于控制LED灯的开关
 * 
 * 该类负责初始化GPIO10引脚为输出模式，并提供LED灯的开关控制方法。
 * 采用低电平点亮方式，即GPIO10输出低电平时LED灯亮，高电平时LED灯灭。
 * 
 * @note GPIO10引脚在ESP32启动时可能有特殊用途，使用前请确认引脚未被占用
 * @note LED灯采用低电平点亮方式，这是为了适配常见的LED驱动电路
 * @note 该类是单例模式，建议在Application类中作为成员变量使用
 */
class LedController {
private:
    /**
     * @brief LED灯连接的GPIO引脚
     * 
     * 使用GPIO_NUM_10作为LED灯的控制引脚
     * 该引脚在ESP32芯片上具有较好的输出驱动能力
     * 
     * @note 如果需要更改LED引脚，请修改此常量
     * @note 确保选择的GPIO引脚未被其他外设占用
     */
    static const gpio_num_t LED_GPIO = GPIO_NUM_10;
    
    /**
     * @brief 初始化状态标志
     * 
     * true：LED控制器已初始化
     * false：LED控制器未初始化
     * 
     * @note 所有操作前都会检查此标志，确保安全
     */
    bool initialized_;
    
    /**
     * @brief LED灯当前状态
     * 
     * true：LED灯打开（GPIO输出低电平）
     * false：LED灯关闭（GPIO输出高电平）
     * 
     * @note 该状态与GPIO输出电平相反，因为采用低电平点亮方式
     */
    bool led_state_;

public:
    /**
     * @brief 构造函数
     * 
     * 初始化LED控制器的成员变量
     * 将初始化状态设置为false，LED状态设置为false（关闭）
     * 
     * @note 构造函数不会自动初始化GPIO，需要显式调用Initialize()方法
     * @note 构造函数是线程安全的
     */
    LedController();
    
    /**
     * @brief 析构函数
     * 
     * 清理LED控制器资源
     * 如果LED控制器已初始化，会自动关闭LED灯
     * 
     * @note 析构函数会自动关闭LED灯，确保硬件处于安全状态
     * @note 析构函数是线程安全的
     */
    ~LedController();
    
    /**
     * @brief 初始化LED控制器
     * 
     * 配置GPIO10引脚为输出模式，并设置初始状态为关闭
     * 初始化过程包括：
     * 1. 禁用GPIO中断
     * 2. 设置GPIO为输出模式
     * 3. 禁用上拉和下拉电阻
     * 4. 设置初始电平为高电平（LED关闭）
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
    esp_err_t Initialize();
    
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
    esp_err_t TurnOn();
    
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
    esp_err_t TurnOff();
    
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
    bool GetState() const;
};

#endif // LED_CONTROLLER_H
