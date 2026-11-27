#ifndef __RELAY_CONTROLLER_H__
#define __RELAY_CONTROLLER_H__


#include <esp_err.h>
#include <driver/gpio.h>


class RelayController {
private:
     static const gpio_num_t RELAY_NUM = GPIO_NUM_10;
     bool relay_state;

public:
    RelayController();
    ~RelayController();   

    esp_err_t Initialize();
    esp_err_t Open();
    esp_err_t Close();
};

#endif