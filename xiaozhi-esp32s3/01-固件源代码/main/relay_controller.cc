#include "relay_controller.h"

RelayController::RelayController()
{
    relay_state=false;
    printf("[RelayController]:RelayController()\r\n");

}

RelayController::~RelayController()
{
    
    printf("[RelayController]:~RelayController()\r\n");

}

esp_err_t RelayController::Initialize()
{
    gpio_config_t gpio;
    gpio.intr_type = GPIO_INTR_DISABLE;  // 禁用中断
    gpio.mode = GPIO_MODE_OUTPUT;        // 设置为输出模式
    gpio.pin_bit_mask = (1ULL << RELAY_NUM);  // 配置GPIO10引脚，使用位掩码指定引脚
    gpio.pull_down_en = GPIO_PULLDOWN_DISABLE;  // 禁用下拉电阻
    gpio.pull_up_en = GPIO_PULLUP_DISABLE;      // 禁用上拉电阻

    // gpio初始化引脚
    gpio_config(&gpio);

    // IO10引脚输出高电平，继电器关闭
    gpio_set_level(RELAY_NUM, 1);

    printf("[RelayController]:Initialize()\r\n");

    return ESP_OK;
}

esp_err_t RelayController::Open()
{
    gpio_set_level(RELAY_NUM, 0);

    printf("[RelayController]:Open()\r\n");

    return ESP_OK;

}

esp_err_t RelayController::Close()
{
    gpio_set_level(RELAY_NUM, 1);

    printf("[RelayController]:Close()\r\n");

    return ESP_OK;

}