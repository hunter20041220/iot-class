#include "wifi_board.h"
#include "codecs/no_audio_codec.h"
#include "display/oled_display.h"
#include "system_reset.h"
#include "application.h"
#include "button.h"
#include "config.h"
#include "mcp_server.h"
#include "dht11_sensor.h"
#include "mood_lights.h"
#include "rc522_reader.h"
#include "settings.h"
#include "led/single_led.h"
#include "assets/lang_config.h"

#include <esp_log.h>
#include <driver/i2c_master.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_vendor.h>
#include <cJSON.h>

#ifdef SH1106
#include <esp_lcd_panel_sh1106.h>
#endif

#define TAG "CompactWifiBoard"

class CompactWifiBoard : public WifiBoard {
private:
    i2c_master_bus_handle_t display_i2c_bus_;
    esp_lcd_panel_io_handle_t panel_io_ = nullptr;
    esp_lcd_panel_handle_t panel_ = nullptr;
    Display* display_ = nullptr;
    Button boot_button_;
    Button touch_button_;
    Button volume_up_button_;
    Button volume_down_button_;
    MoodLights mood_lights_;
    Dht11Sensor dht11_sensor_;
    Rc522Reader rc522_reader_;
    bool local_hardware_mode_ = false;
    std::string authorized_card_uid_;

    bool TextContainsAny(const std::string& text, const std::initializer_list<const char*> words) const {
        for (auto word : words) {
            if (text.find(word) != std::string::npos) {
                return true;
            }
        }
        return false;
    }

    bool ReadDht11Response(std::string& response) {
        auto status = dht11_sensor_.ReadStatusJson();
        auto root = cJSON_Parse(status.c_str());
        if (root == nullptr) {
            response = "\u8bfb\u53d6DHT11\u5931\u8d25\uff0c\u8bf7\u68c0\u67e5DATA\u5f15\u811a\u548c3V3/GND\u63a5\u7ebf\u3002";
            return true;
        }

        auto ok = cJSON_GetObjectItem(root, "ok");
        if (cJSON_IsTrue(ok)) {
            auto temperature = cJSON_GetObjectItem(root, "temperature_c");
            auto humidity = cJSON_GetObjectItem(root, "humidity_percent");
            if (cJSON_IsNumber(temperature) && cJSON_IsNumber(humidity)) {
                char message[96];
                snprintf(message, sizeof(message),
                         "\u5f53\u524d\u6e29\u5ea6%d\u6444\u6c0f\u5ea6\uff0c\u6e7f\u5ea6%d%%\u3002",
                         temperature->valueint, humidity->valueint);
                response = message;
            }
        } else {
            auto error = cJSON_GetObjectItem(root, "error");
            if (cJSON_IsString(error)) {
                ESP_LOGW(TAG, "DHT11 local read failed: %s", error->valuestring);
                response = "\u8bfb\u53d6DHT11\u5931\u8d25\uff0c\u8bf7\u68c0\u67e5DATA\u5f15\u811a\u548c3V3/GND\u63a5\u7ebf\u3002";
            } else {
                response = "\u8bfb\u53d6DHT11\u5931\u8d25\uff0c\u8bf7\u68c0\u67e5DATA\u5f15\u811a\u548c3V3/GND\u63a5\u7ebf\u3002";
            }
        }

        cJSON_Delete(root);
        if (response.empty()) {
            response = "\u8bfb\u53d6DHT11\u5931\u8d25\uff0c\u8bf7\u68c0\u67e5DATA\u5f15\u811a\u548c3V3/GND\u63a5\u7ebf\u3002";
        }
        return true;
    }

    bool IsDht11Question(const std::string& text) const {
        return TextContainsAny(text, {
            "\xe6\xb8\xa9\xe6\xb9\xbf\xe5\xba\xa6",
            "\xe6\xb8\xa9\xe5\xba\xa6",
            "\xe6\xb9\xbf\xe5\xba\xa6",
            "\xe5\x87\xa0\xe5\xba\xa6",
            "\xe5\xa4\x9a\xe5\xb0\x91\xe5\xba\xa6",
            "\xe7\x8e\xaf\xe5\xa2\x83",
            "\xe5\xae\xa4\xe5\x86\x85",
            "temperature",
            "humidity",
            "sensor",
            "DHT",
            "DHT11",
            "dht11"
        });
    }

    void ShowDht11Reading() {
        std::string response;
        ReadDht11Response(response);
        GetDisplay()->ShowNotification(response.c_str());
    }

    void SetLocalHardwareMode(bool enabled) {
        if (local_hardware_mode_ == enabled) {
            return;
        }

        local_hardware_mode_ = enabled;
        ESP_LOGI(TAG, "Local hardware mode: %s", enabled ? "on" : "off");
        GetDisplay()->ShowNotification(enabled
            ? "\xe5\xb7\xb2\xe8\xbf\x9b\xe5\x85\xa5\xe6\x9c\xac\xe5\x9c\xb0\xe7\xa1\xac\xe4\xbb\xb6\xe6\x8e\xa7\xe5\x88\xb6\xe6\xa8\xa1\xe5\xbc\x8f"
            : "\xe5\xb7\xb2\xe9\x80\x80\xe5\x87\xba\xe6\x9c\xac\xe5\x9c\xb0\xe7\xa1\xac\xe4\xbb\xb6\xe6\x8e\xa7\xe5\x88\xb6\xe6\xa8\xa1\xe5\xbc\x8f");
    }

    void HandleRfidCard(const std::string& uid) {
        ESP_LOGI(TAG, "RFID card detected: %s", uid.c_str());
        if (authorized_card_uid_.empty()) {
            Settings settings("local_hw", true);
            settings.SetString("rfid_uid", uid);
            authorized_card_uid_ = uid;
            SetLocalHardwareMode(true);
            GetDisplay()->ShowNotification("\xe5\xb7\xb2\xe7\xbb\x91\xe5\xae\x9aRFID\xe5\x8d\xa1\xef\xbc\x8c\xe5\xb9\xb6\xe8\xbf\x9b\xe5\x85\xa5\xe6\x9c\xac\xe5\x9c\xb0\xe6\xa8\xa1\xe5\xbc\x8f");
            Application::GetInstance().PlaySound(Lang::Sounds::OGG_SUCCESS);
            ShowDht11Reading();
            return;
        }

        if (uid == authorized_card_uid_) {
            SetLocalHardwareMode(true);
            GetDisplay()->ShowNotification("\xe5\xb7\xb2\xe8\xaf\x86\xe5\x88\xab\xe6\x8e\x88\xe6\x9d\x83RFID\xe5\x8d\xa1");
            Application::GetInstance().PlaySound(Lang::Sounds::OGG_SUCCESS);
            ShowDht11Reading();
        } else {
            ESP_LOGW(TAG, "Unauthorized RFID card: %s", uid.c_str());
            GetDisplay()->ShowNotification("\xe6\x9c\xaa\xe6\x8e\x88\xe6\x9d\x83RFID\xe5\x8d\xa1");
            Application::GetInstance().PlaySound(Lang::Sounds::OGG_EXCLAMATION);
        }
    }

    void InitializeRfid() {
        Settings settings("local_hw");
        authorized_card_uid_ = settings.GetString("rfid_uid", "");
        if (authorized_card_uid_.empty()) {
            ESP_LOGI(TAG, "No RFID card bound yet; first detected card will be authorized");
        } else {
            ESP_LOGI(TAG, "Authorized RFID UID: %s", authorized_card_uid_.c_str());
        }

        bool started = rc522_reader_.Start([this](const std::string& uid) {
            Application::GetInstance().Schedule([this, uid]() {
                HandleRfidCard(uid);
            });
        });
        if (!started) {
            ESP_LOGW(TAG, "RC522 reader did not start");
        }
    }

    void InitializeDisplayI2c() {
        i2c_master_bus_config_t bus_config = {
            .i2c_port = (i2c_port_t)0,
            .sda_io_num = DISPLAY_SDA_PIN,
            .scl_io_num = DISPLAY_SCL_PIN,
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .glitch_ignore_cnt = 7,
            .intr_priority = 0,
            .trans_queue_depth = 0,
            .flags = {
                .enable_internal_pullup = 1,
            },
        };
        ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &display_i2c_bus_));
    }

    void InitializeSsd1306Display() {
        // SSD1306 config
        esp_lcd_panel_io_i2c_config_t io_config = {
            .dev_addr = 0x3C,
            .on_color_trans_done = nullptr,
            .user_ctx = nullptr,
            .control_phase_bytes = 1,
            .dc_bit_offset = 6,
            .lcd_cmd_bits = 8,
            .lcd_param_bits = 8,
            .flags = {
                .dc_low_on_data = 0,
                .disable_control_phase = 0,
            },
            .scl_speed_hz = 400 * 1000,
        };

        ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c_v2(display_i2c_bus_, &io_config, &panel_io_));

        ESP_LOGI(TAG, "Install SSD1306 driver");
        esp_lcd_panel_dev_config_t panel_config = {};
        panel_config.reset_gpio_num = -1;
        panel_config.bits_per_pixel = 1;

        esp_lcd_panel_ssd1306_config_t ssd1306_config = {
            .height = static_cast<uint8_t>(DISPLAY_HEIGHT),
        };
        panel_config.vendor_config = &ssd1306_config;

#ifdef SH1106
        ESP_ERROR_CHECK(esp_lcd_new_panel_sh1106(panel_io_, &panel_config, &panel_));
#else
        ESP_ERROR_CHECK(esp_lcd_new_panel_ssd1306(panel_io_, &panel_config, &panel_));
#endif
        ESP_LOGI(TAG, "SSD1306 driver installed");

        // Reset the display
        ESP_ERROR_CHECK(esp_lcd_panel_reset(panel_));
        if (esp_lcd_panel_init(panel_) != ESP_OK) {
            ESP_LOGE(TAG, "Failed to initialize display");
            display_ = new NoDisplay();
            return;
        }
        ESP_ERROR_CHECK(esp_lcd_panel_invert_color(panel_, false));

        // Set the display to on
        ESP_LOGI(TAG, "Turning display on");
        ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel_, true));

        display_ = new OledDisplay(panel_io_, panel_, DISPLAY_WIDTH, DISPLAY_HEIGHT, DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y);
    }

    void InitializeButtons() {
        boot_button_.OnClick([this]() {
            auto& app = Application::GetInstance();
            if (app.GetDeviceState() == kDeviceStateStarting) {
                EnterWifiConfigMode();
                return;
            }
            app.ToggleChatState();
        });
        touch_button_.OnPressDown([this]() {
            Application::GetInstance().StartListening();
        });
        touch_button_.OnPressUp([this]() {
            Application::GetInstance().StopListening();
        });

        volume_up_button_.OnClick([this]() {
            auto codec = GetAudioCodec();
            auto volume = codec->output_volume() + 10;
            if (volume > 100) {
                volume = 100;
            }
            codec->SetOutputVolume(volume);
            GetDisplay()->ShowNotification(Lang::Strings::VOLUME + std::to_string(volume));
        });

        volume_up_button_.OnLongPress([this]() {
            GetAudioCodec()->SetOutputVolume(100);
            GetDisplay()->ShowNotification(Lang::Strings::MAX_VOLUME);
        });

        volume_down_button_.OnClick([this]() {
            auto codec = GetAudioCodec();
            auto volume = codec->output_volume() - 10;
            if (volume < 0) {
                volume = 0;
            }
            codec->SetOutputVolume(volume);
            GetDisplay()->ShowNotification(Lang::Strings::VOLUME + std::to_string(volume));
        });

        volume_down_button_.OnLongPress([this]() {
            GetAudioCodec()->SetOutputVolume(0);
            GetDisplay()->ShowNotification(Lang::Strings::MUTED);
        });
    }

    // 物联网初始化，逐步迁移到 MCP 协议
public:
    CompactWifiBoard() :
        boot_button_(BOOT_BUTTON_GPIO),
        touch_button_(TOUCH_BUTTON_GPIO),
        volume_up_button_(VOLUME_UP_BUTTON_GPIO),
        volume_down_button_(VOLUME_DOWN_BUTTON_GPIO),
        mood_lights_(MOOD_RED_LED_GPIO, MOOD_GREEN_LED_GPIO, MOOD_YELLOW_LED_GPIO),
        dht11_sensor_(DHT11_DATA_GPIO),
        rc522_reader_(RC522_SPI_HOST, RC522_CS_GPIO, RC522_SCK_GPIO, RC522_MOSI_GPIO, RC522_MISO_GPIO, RC522_RST_GPIO) {
        InitializeDisplayI2c();
        InitializeSsd1306Display();
        InitializeButtons();
        if (ENABLE_RC522_LOCAL_MODE) {
            InitializeRfid();
        }
    }

    virtual Led* GetLed() override {
        static SingleLed led(BUILTIN_LED_GPIO);
        return &led;
    }

    virtual AudioCodec* GetAudioCodec() override {
#ifdef AUDIO_I2S_METHOD_SIMPLEX
        static NoAudioCodecSimplex audio_codec(AUDIO_INPUT_SAMPLE_RATE, AUDIO_OUTPUT_SAMPLE_RATE,
            AUDIO_I2S_SPK_GPIO_BCLK, AUDIO_I2S_SPK_GPIO_LRCK, AUDIO_I2S_SPK_GPIO_DOUT, AUDIO_I2S_MIC_GPIO_SCK, AUDIO_I2S_MIC_GPIO_WS, AUDIO_I2S_MIC_GPIO_DIN);
#else
        static NoAudioCodecDuplex audio_codec(AUDIO_INPUT_SAMPLE_RATE, AUDIO_OUTPUT_SAMPLE_RATE,
            AUDIO_I2S_GPIO_BCLK, AUDIO_I2S_GPIO_WS, AUDIO_I2S_GPIO_DOUT, AUDIO_I2S_GPIO_DIN);
#endif
        return &audio_codec;
    }

    virtual Display* GetDisplay() override {
        return display_;
    }

    virtual void OnEmotionChanged(const std::string& emotion) override {
        if (!local_hardware_mode_) {
            return;
        }
        mood_lights_.OnEmotionChanged(emotion);
    }

    virtual void OnUserTextRecognized(const std::string& text) override {
        if (!local_hardware_mode_) {
            return;
        }
        mood_lights_.OnUserTextRecognized(text);
    }

    virtual bool HandleLocalCommand(const std::string& text, std::string& response) override {
        if (!local_hardware_mode_) {
            return false;
        }

        if (mood_lights_.HandleLocalCommand(text, response)) {
            return true;
        }
        if (IsDht11Question(text)) {
            auto handled = ReadDht11Response(response);
            GetDisplay()->ShowNotification(response.c_str());
            return handled;
        }
        return false;
    }

    virtual std::string GetDeviceStatusJson() override {
        auto status = WifiBoard::GetDeviceStatusJson();
        auto root = cJSON_Parse(status.c_str());
        if (root == nullptr) {
            return status;
        }

        cJSON_AddBoolToObject(root, "local_hardware_mode", local_hardware_mode_);

        if (local_hardware_mode_) {
            auto environment = cJSON_Parse(dht11_sensor_.ReadStatusJson().c_str());
            if (environment != nullptr) {
                cJSON_AddItemToObject(root, "environment", environment);
            }
        }

        auto json_str = cJSON_PrintUnformatted(root);
        std::string result(json_str);
        cJSON_free(json_str);
        cJSON_Delete(root);
        return result;
    }
};

DECLARE_BOARD(CompactWifiBoard);
