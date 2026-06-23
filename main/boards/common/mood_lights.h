#ifndef __MOOD_LIGHTS_H__
#define __MOOD_LIGHTS_H__

#include "mcp_server.h"

#include <driver/gpio.h>
#include <esp_check.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <string>

class MoodLights {
private:
    static constexpr const char* TAG = "MoodLights";

    gpio_num_t red_gpio_;
    gpio_num_t green_gpio_;
    gpio_num_t yellow_gpio_;
    bool yellow_power_ = false;

    void ConfigureOutput(gpio_num_t gpio_num) {
        if (gpio_num == GPIO_NUM_NC) {
            return;
        }

        gpio_config_t config = {
            .pin_bit_mask = (1ULL << gpio_num),
            .mode = GPIO_MODE_OUTPUT,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        ESP_ERROR_CHECK(gpio_config(&config));
        gpio_set_level(gpio_num, 0);
    }

    void Set(gpio_num_t gpio_num, bool on) {
        if (gpio_num != GPIO_NUM_NC) {
            gpio_set_level(gpio_num, on ? 1 : 0);
        }
    }

    bool IsHappyEmotion(const std::string& emotion) const {
        return emotion == "happy" || emotion == "laughing" || emotion == "funny" ||
               emotion == "loving" || emotion == "confident" || emotion == "delicious";
    }

    bool IsSadEmotion(const std::string& emotion) const {
        return emotion == "sad" || emotion == "crying" || emotion == "sleepy" ||
               emotion == "silly";
    }

    bool ContainsAny(const std::string& text, const std::initializer_list<const char*> words) const {
        for (auto word : words) {
            if (text.find(word) != std::string::npos) {
                return true;
            }
        }
        return false;
    }

    std::string GetYellowStateJson() const {
        return yellow_power_ ? "{\"power\":true}" : "{\"power\":false}";
    }

    void SetYellow(bool on) {
        yellow_power_ = on;
        Set(yellow_gpio_, on);
        ESP_LOGI(TAG, "Yellow LED %s on GPIO %d", on ? "on" : "off", yellow_gpio_);
    }

    ReturnValue TurnYellowOn() {
        SetYellow(true);
        return true;
    }

    ReturnValue TurnYellowOff() {
        SetYellow(false);
        return true;
    }

public:
    MoodLights(gpio_num_t red_gpio, gpio_num_t green_gpio, gpio_num_t yellow_gpio, bool register_mcp_tools = false)
        : red_gpio_(red_gpio), green_gpio_(green_gpio), yellow_gpio_(yellow_gpio) {
        ConfigureOutput(red_gpio_);
        ConfigureOutput(green_gpio_);
        ConfigureOutput(yellow_gpio_);
        ESP_LOGI(TAG, "GPIO red=%d green=%d yellow=%d", red_gpio_, green_gpio_, yellow_gpio_);

        if (!register_mcp_tools) {
            return;
        }

        auto& mcp_server = McpServer::GetInstance();
        mcp_server.AddTool("self.yellow_light.get_state", "获取黄色LED灯当前是否打开，返回 power=true/false", PropertyList(), [this](const PropertyList&) -> ReturnValue {
            return GetYellowStateJson();
        });

        mcp_server.AddTool("self.yellow_light.turn_on", "打开黄色LED灯。当用户说打开黄灯、打开黄色灯时调用。", PropertyList(), [this](const PropertyList&) -> ReturnValue {
            return TurnYellowOn();
        });

        mcp_server.AddTool("self.yellow_light.turn_off", "关闭黄色LED灯。当用户说关闭黄灯、关掉黄色灯时调用。", PropertyList(), [this](const PropertyList&) -> ReturnValue {
            return TurnYellowOff();
        });

        mcp_server.AddTool("self.led.turn_on_yellow", "打开黄灯。控制接在GPIO18上的黄色LED。", PropertyList(), [this](const PropertyList&) -> ReturnValue {
            return TurnYellowOn();
        });

        mcp_server.AddTool("self.led.turn_off_yellow", "关闭黄灯。控制接在GPIO18上的黄色LED。", PropertyList(), [this](const PropertyList&) -> ReturnValue {
            return TurnYellowOff();
        });
    }

    void OnEmotionChanged(const std::string& emotion) {
        ESP_LOGI(TAG, "Emotion changed: %s", emotion.c_str());
        if (IsHappyEmotion(emotion)) {
            Set(red_gpio_, true);
            Set(green_gpio_, false);
        } else if (IsSadEmotion(emotion)) {
            Set(red_gpio_, false);
            Set(green_gpio_, true);
        } else {
            Set(red_gpio_, false);
            Set(green_gpio_, false);
        }
    }

    void OnUserTextRecognized(const std::string& text) {
        ESP_LOGI(TAG, "User text: %s", text.c_str());
        if (ContainsAny(text, {"打开黄灯", "开黄灯", "打开黄色灯", "开黄色灯", "黄灯打开"})) {
            SetYellow(true);
        } else if (ContainsAny(text, {"关闭黄灯", "关黄灯", "关掉黄灯", "关闭黄色灯", "关掉黄色灯", "黄灯关闭"})) {
            SetYellow(false);
        }

        if (ContainsAny(text, {"开心", "高兴", "快乐", "兴奋", "开心了", "很爽"})) {
            ESP_LOGI(TAG, "Local happy keyword matched");
            Set(red_gpio_, true);
            Set(green_gpio_, false);
        } else if (ContainsAny(text, {"伤心", "难过", "悲伤", "不开心", "沮丧", "想哭"})) {
            ESP_LOGI(TAG, "Local sad keyword matched");
            Set(red_gpio_, false);
            Set(green_gpio_, true);
        }
    }
    bool HandleLocalCommand(const std::string& text, std::string& response) {
        if (ContainsAny(text, {
            "\xe6\x89\x93\xe5\xbc\x80\xe9\xbb\x84\xe7\x81\xaf",
            "\xe5\xbc\x80\xe9\xbb\x84\xe7\x81\xaf",
            "\xe6\x89\x93\xe5\xbc\x80\xe9\xbb\x84\xe8\x89\xb2\xe7\x81\xaf",
            "\xe5\xbc\x80\xe9\xbb\x84\xe8\x89\xb2\xe7\x81\xaf",
            "\xe9\xbb\x84\xe7\x81\xaf\xe6\x89\x93\xe5\xbc\x80"
        })) {
            SetYellow(true);
            response = "\xe5\xb7\xb2\xe6\x89\x93\xe5\xbc\x80\xe9\xbb\x84\xe7\x81\xaf\xe3\x80\x82";
            return true;
        }

        if (ContainsAny(text, {
            "\xe5\x85\xb3\xe9\x97\xad\xe9\xbb\x84\xe7\x81\xaf",
            "\xe5\x85\xb3\xe9\xbb\x84\xe7\x81\xaf",
            "\xe5\x85\xb3\xe6\x8e\x89\xe9\xbb\x84\xe7\x81\xaf",
            "\xe5\x85\xb3\xe9\x97\xad\xe9\xbb\x84\xe8\x89\xb2\xe7\x81\xaf",
            "\xe9\xbb\x84\xe7\x81\xaf\xe5\x85\xb3\xe9\x97\xad"
        })) {
            SetYellow(false);
            response = "\xe5\xb7\xb2\xe5\x85\xb3\xe9\x97\xad\xe9\xbb\x84\xe7\x81\xaf\xe3\x80\x82";
            return true;
        }

        if (ContainsAny(text, {
            "\xe5\xbc\x80\xe5\xbf\x83",
            "\xe9\xab\x98\xe5\x85\xb4",
            "\xe5\xbf\xab\xe4\xb9\x90",
            "\xe5\x85\xb4\xe5\xa5\x8b",
            "\xe5\x96\x9c\xe6\x82\xa6",
            "\xe5\xbe\x88\xe7\x88\xbd"
        })) {
            ESP_LOGI(TAG, "Local happy command matched");
            Set(red_gpio_, true);
            Set(green_gpio_, false);
            response = "\xe6\x84\x9f\xe5\x8f\x97\xe5\x88\xb0\xe5\xbc\x80\xe5\xbf\x83\xe4\xba\x86\xef\xbc\x8c\xe7\xba\xa2\xe7\x81\xaf\xe5\xb7\xb2\xe6\x89\x93\xe5\xbc\x80\xe3\x80\x82";
            return true;
        }

        if (ContainsAny(text, {
            "\xe4\xbc\xa4\xe5\xbf\x83",
            "\xe9\x9a\xbe\xe8\xbf\x87",
            "\xe6\x82\xb2\xe4\xbc\xa4",
            "\xe4\xb8\x8d\xe5\xbc\x80\xe5\xbf\x83",
            "\xe6\xb2\xae\xe4\xb8\xa7",
            "\xe6\x83\xb3\xe5\x93\xad"
        })) {
            ESP_LOGI(TAG, "Local sad command matched");
            Set(red_gpio_, false);
            Set(green_gpio_, true);
            response = "\xe6\x84\x9f\xe5\x8f\x97\xe5\x88\xb0\xe4\xbc\xa4\xe5\xbf\x83\xe4\xba\x86\xef\xbc\x8c\xe7\xbb\xbf\xe7\x81\xaf\xe5\xb7\xb2\xe6\x89\x93\xe5\xbc\x80\xe3\x80\x82";
            return true;
        }

        return false;
    }
};

#endif // __MOOD_LIGHTS_H__
