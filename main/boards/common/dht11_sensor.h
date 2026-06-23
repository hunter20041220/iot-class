#ifndef __DHT11_SENSOR_H__
#define __DHT11_SENSOR_H__

#include "mcp_server.h"

#include <driver/gpio.h>
#include <esp_check.h>
#include <esp_log.h>
#include <esp_rom_sys.h>
#include <esp_timer.h>
#include <cstdio>
#include <initializer_list>
#include <string>

class Dht11Sensor {
private:
    static constexpr const char* TAG = "DHT11";

    gpio_num_t data_gpio_;
    int64_t last_read_time_us_ = 0;
    std::string last_status_json_;
    std::string last_success_json_;

    bool WaitForLevel(int level, int timeout_us) {
        int64_t start = esp_timer_get_time();
        while (gpio_get_level(data_gpio_) != level) {
            if (esp_timer_get_time() - start > timeout_us) {
                return false;
            }
        }
        return true;
    }

    int MeasureHighPulse(int timeout_us) {
        int64_t start = esp_timer_get_time();
        while (gpio_get_level(data_gpio_) == 1) {
            int64_t elapsed = esp_timer_get_time() - start;
            if (elapsed > timeout_us) {
                return -1;
            }
        }
        return static_cast<int>(esp_timer_get_time() - start);
    }

    bool ReadRaw(uint8_t data[5], std::string& error) {
        for (int i = 0; i < 5; ++i) {
            data[i] = 0;
        }

        gpio_set_direction(data_gpio_, GPIO_MODE_OUTPUT);
        gpio_set_level(data_gpio_, 0);
        vTaskDelay(pdMS_TO_TICKS(20));
        gpio_set_level(data_gpio_, 1);
        esp_rom_delay_us(30);

        gpio_set_direction(data_gpio_, GPIO_MODE_INPUT);
        gpio_set_pull_mode(data_gpio_, GPIO_PULLUP_ONLY);

        if (!WaitForLevel(0, 100)) {
            error = "DHT11 did not pull data line low";
            return false;
        }
        if (!WaitForLevel(1, 100)) {
            error = "DHT11 response low pulse timed out";
            return false;
        }
        if (!WaitForLevel(0, 100)) {
            error = "DHT11 response high pulse timed out";
            return false;
        }

        for (int bit = 0; bit < 40; ++bit) {
            if (!WaitForLevel(1, 80)) {
                error = "DHT11 data low pulse timed out";
                return false;
            }
            int high_us = MeasureHighPulse(120);
            if (high_us < 0) {
                error = "DHT11 data high pulse timed out";
                return false;
            }
            data[bit / 8] <<= 1;
            if (high_us > 50) {
                data[bit / 8] |= 1;
            }
        }

        uint8_t checksum = data[0] + data[1] + data[2] + data[3];
        if (checksum != data[4]) {
            char buffer[96];
            snprintf(buffer, sizeof(buffer), "DHT11 checksum failed: expected %u got %u", checksum, data[4]);
            error = buffer;
            return false;
        }

        return true;
    }

public:
    explicit Dht11Sensor(gpio_num_t data_gpio, bool register_mcp_tools = false) : data_gpio_(data_gpio) {
        if (data_gpio_ == GPIO_NUM_NC) {
            ESP_LOGW(TAG, "DHT11 is disabled");
            return;
        }

        gpio_config_t config = {
            .pin_bit_mask = (1ULL << data_gpio_),
            .mode = GPIO_MODE_INPUT_OUTPUT_OD,
            .pull_up_en = GPIO_PULLUP_ENABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        ESP_ERROR_CHECK(gpio_config(&config));
        gpio_set_level(data_gpio_, 1);
        ESP_LOGI(TAG, "DHT11 data GPIO=%d", data_gpio_);

        if (!register_mcp_tools) {
            return;
        }

        auto& mcp_server = McpServer::GetInstance();
        auto read_callback = [this](const PropertyList&) -> ReturnValue {
            return ReadStatusJson();
        };

        mcp_server.AddTool("self.dht11.get_status", "读取DHT11温湿度传感器。用户问当前温度、湿度、温湿度是多少时调用。返回temperature_c摄氏温度和humidity_percent湿度百分比。", PropertyList(), read_callback);
        mcp_server.AddTool("self.sensor.get_temperature_humidity", "获取当前环境温度和湿度。传感器是DHT11，DATA接GPIO10。", PropertyList(), read_callback);
        mcp_server.AddTool("self.get_temperature_humidity", "本设备已经连接DHT11温湿度传感器。只要用户询问当前温度、湿度、温湿度、室内温度、环境湿度，就必须调用这个工具读取真实传感器数据。", PropertyList(), read_callback);
        mcp_server.AddTool("self.environment.get_status", "获取当前真实环境状态，包括DHT11测得的摄氏温度temperature_c和湿度humidity_percent。", PropertyList(), read_callback);
        mcp_server.AddTool("self.temperature.get_current", "读取当前真实温度。数据来自DHT11传感器，不要猜测。", PropertyList(), read_callback);
        mcp_server.AddTool("self.humidity.get_current", "读取当前真实湿度。数据来自DHT11传感器，不要猜测。", PropertyList(), read_callback);
    }

    std::string ReadStatusJson() {
        if (data_gpio_ == GPIO_NUM_NC) {
            ESP_LOGW(TAG, "Read failed: not configured");
            return "{\"ok\":false,\"error\":\"DHT11 is not configured\"}";
        }

        auto now = esp_timer_get_time();
        if (!last_status_json_.empty() && now - last_read_time_us_ < 2000000) {
            ESP_LOGI(TAG, "Use cached status");
            return last_status_json_;
        }

        uint8_t data[5];
        std::string error;
        if (!ReadRaw(data, error)) {
            ESP_LOGW(TAG, "Read failed: %s", error.c_str());
            if (!last_success_json_.empty()) {
                ESP_LOGW(TAG, "Use last successful status after read failure");
                last_status_json_ = last_success_json_;
                last_read_time_us_ = now;
                return last_status_json_;
            }
            last_status_json_ = std::string("{\"ok\":false,\"error\":\"") + error + "\"}";
            last_read_time_us_ = now;
            return last_status_json_;
        }

        char buffer[128];
        snprintf(buffer, sizeof(buffer),
                 "{\"ok\":true,\"temperature_c\":%d,\"humidity_percent\":%d}",
                 data[2], data[0]);
        ESP_LOGI(TAG, "Read ok: temperature=%dC humidity=%d%%", data[2], data[0]);
        last_status_json_ = std::string(buffer);
        last_success_json_ = last_status_json_;
        last_read_time_us_ = now;
        return last_status_json_;
    }
};

#endif // __DHT11_SENSOR_H__
