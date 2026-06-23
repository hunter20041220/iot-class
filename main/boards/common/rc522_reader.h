#ifndef __RC522_READER_H__
#define __RC522_READER_H__

#include <driver/gpio.h>
#include <driver/spi_master.h>
#include <esp_err.h>
#include <esp_log.h>
#include <esp_rom_sys.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <cstdio>
#include <functional>
#include <string>
#include <utility>
#include <vector>

class Rc522Reader {
private:
    static constexpr const char* TAG = "RC522";

    static constexpr uint8_t CommandReg = 0x01;
    static constexpr uint8_t ComIrqReg = 0x04;
    static constexpr uint8_t DivIrqReg = 0x05;
    static constexpr uint8_t ErrorReg = 0x06;
    static constexpr uint8_t Status2Reg = 0x08;
    static constexpr uint8_t FIFODataReg = 0x09;
    static constexpr uint8_t FIFOLevelReg = 0x0A;
    static constexpr uint8_t ControlReg = 0x0C;
    static constexpr uint8_t BitFramingReg = 0x0D;
    static constexpr uint8_t ModeReg = 0x11;
    static constexpr uint8_t TxControlReg = 0x14;
    static constexpr uint8_t TxASKReg = 0x15;
    static constexpr uint8_t CRCResultRegH = 0x21;
    static constexpr uint8_t CRCResultRegL = 0x22;
    static constexpr uint8_t TModeReg = 0x2A;
    static constexpr uint8_t TPrescalerReg = 0x2B;
    static constexpr uint8_t TReloadRegH = 0x2C;
    static constexpr uint8_t TReloadRegL = 0x2D;
    static constexpr uint8_t VersionReg = 0x37;

    static constexpr uint8_t PCD_Idle = 0x00;
    static constexpr uint8_t PCD_CalcCRC = 0x03;
    static constexpr uint8_t PCD_Transceive = 0x0C;
    static constexpr uint8_t PCD_SoftReset = 0x0F;

    static constexpr uint8_t PICC_CMD_REQA = 0x26;
    static constexpr uint8_t PICC_CMD_CT = 0x88;
    static constexpr uint8_t PICC_CMD_SEL_CL1 = 0x93;
    static constexpr uint8_t PICC_CMD_SEL_CL2 = 0x95;

    spi_host_device_t host_;
    gpio_num_t cs_gpio_;
    gpio_num_t sck_gpio_;
    gpio_num_t mosi_gpio_;
    gpio_num_t miso_gpio_;
    gpio_num_t rst_gpio_;
    spi_device_handle_t spi_ = nullptr;
    TaskHandle_t task_handle_ = nullptr;
    std::function<void(const std::string&)> on_card_;
    std::string last_uid_;
    std::string last_error_;
    int64_t last_seen_us_ = 0;
    int64_t last_debug_us_ = 0;
    bool initialized_ = false;

    esp_err_t WriteRegister(uint8_t reg, uint8_t value) {
        uint8_t tx[2] = {
            static_cast<uint8_t>((reg << 1) & 0x7E),
            value
        };
        spi_transaction_t trans = {};
        trans.length = 16;
        trans.tx_buffer = tx;
        return spi_device_polling_transmit(spi_, &trans);
    }

    uint8_t ReadRegister(uint8_t reg) {
        uint8_t tx[2] = {
            static_cast<uint8_t>(((reg << 1) & 0x7E) | 0x80),
            0
        };
        uint8_t rx[2] = {};
        spi_transaction_t trans = {};
        trans.length = 16;
        trans.tx_buffer = tx;
        trans.rx_buffer = rx;
        if (spi_device_polling_transmit(spi_, &trans) != ESP_OK) {
            return 0;
        }
        return rx[1];
    }

    void SetBitMask(uint8_t reg, uint8_t mask) {
        WriteRegister(reg, ReadRegister(reg) | mask);
    }

    void ClearBitMask(uint8_t reg, uint8_t mask) {
        WriteRegister(reg, ReadRegister(reg) & static_cast<uint8_t>(~mask));
    }

    void ResetChip() {
        if (rst_gpio_ != GPIO_NUM_NC) {
            gpio_config_t config = {};
            config.pin_bit_mask = (1ULL << rst_gpio_);
            config.mode = GPIO_MODE_OUTPUT;
            config.pull_up_en = GPIO_PULLUP_DISABLE;
            config.pull_down_en = GPIO_PULLDOWN_DISABLE;
            config.intr_type = GPIO_INTR_DISABLE;
            gpio_config(&config);
            gpio_set_level(rst_gpio_, 0);
            vTaskDelay(pdMS_TO_TICKS(50));
            gpio_set_level(rst_gpio_, 1);
            vTaskDelay(pdMS_TO_TICKS(50));
        }

        WriteRegister(CommandReg, PCD_SoftReset);
        vTaskDelay(pdMS_TO_TICKS(50));
    }

    void AntennaOn() {
        uint8_t value = ReadRegister(TxControlReg);
        if ((value & 0x03) != 0x03) {
            SetBitMask(TxControlReg, 0x03);
        }
    }

    void InitChip() {
        ResetChip();
        WriteRegister(TModeReg, 0x8D);
        WriteRegister(TPrescalerReg, 0x3E);
        WriteRegister(TReloadRegL, 30);
        WriteRegister(TReloadRegH, 0);
        WriteRegister(TxASKReg, 0x40);
        WriteRegister(ModeReg, 0x3D);
        AntennaOn();
    }

    bool IsUsableVersion(uint8_t version) const {
        return version != 0x00 && version != 0xFF;
    }

    bool Transceive(const uint8_t* send_data, size_t send_len, std::vector<uint8_t>& back_data,
                    int& valid_bits, uint8_t tx_last_bits = 0) {
        back_data.clear();
        valid_bits = 0;

        WriteRegister(CommandReg, PCD_Idle);
        ClearBitMask(Status2Reg, 0x08);
        WriteRegister(ComIrqReg, 0x7F);
        WriteRegister(FIFOLevelReg, 0x80);
        WriteRegister(BitFramingReg, tx_last_bits);

        for (size_t i = 0; i < send_len; ++i) {
            WriteRegister(FIFODataReg, send_data[i]);
        }

        WriteRegister(CommandReg, PCD_Transceive);
        SetBitMask(BitFramingReg, 0x80);

        bool completed = false;
        uint8_t irq = 0;
        for (int i = 0; i < 2000; ++i) {
            irq = ReadRegister(ComIrqReg);
            if (irq & 0x30) {
                completed = true;
                break;
            }
            if (irq & 0x01) {
                break;
            }
            esp_rom_delay_us(50);
        }

        ClearBitMask(BitFramingReg, 0x80);
        if (!completed) {
            char buffer[96];
            snprintf(buffer, sizeof(buffer), "transceive timeout irq=0x%02X err=0x%02X fifo=%u",
                     irq, ReadRegister(ErrorReg), ReadRegister(FIFOLevelReg));
            last_error_ = buffer;
            return false;
        }

        uint8_t error = ReadRegister(ErrorReg);
        if (error & 0x13) {
            char buffer[64];
            snprintf(buffer, sizeof(buffer), "error reg=0x%02X irq=0x%02X", error, irq);
            last_error_ = buffer;
            return false;
        }

        uint8_t fifo_level = ReadRegister(FIFOLevelReg);
        uint8_t last_bits = ReadRegister(ControlReg) & 0x07;
        valid_bits = last_bits ? (fifo_level - 1) * 8 + last_bits : fifo_level * 8;

        back_data.reserve(fifo_level);
        for (uint8_t i = 0; i < fifo_level; ++i) {
            back_data.push_back(ReadRegister(FIFODataReg));
        }
        last_error_.clear();
        return true;
    }

    bool CalculateCrc(const uint8_t* data, size_t length, uint8_t& crc_l, uint8_t& crc_h) {
        WriteRegister(CommandReg, PCD_Idle);
        WriteRegister(DivIrqReg, 0x04);
        WriteRegister(FIFOLevelReg, 0x80);

        for (size_t i = 0; i < length; ++i) {
            WriteRegister(FIFODataReg, data[i]);
        }

        WriteRegister(CommandReg, PCD_CalcCRC);
        for (int i = 0; i < 500; ++i) {
            if (ReadRegister(DivIrqReg) & 0x04) {
                WriteRegister(CommandReg, PCD_Idle);
                crc_l = ReadRegister(CRCResultRegL);
                crc_h = ReadRegister(CRCResultRegH);
                return true;
            }
            esp_rom_delay_us(50);
        }

        WriteRegister(CommandReg, PCD_Idle);
        return false;
    }

    bool RequestA() {
        std::vector<uint8_t> response;
        int valid_bits = 0;
        uint8_t command = PICC_CMD_REQA;
        if (!Transceive(&command, 1, response, valid_bits, 0x07)) {
            return false;
        }
        if (valid_bits != 16) {
            char buffer[80];
            snprintf(buffer, sizeof(buffer), "REQA invalid bits=%d bytes=%u",
                     valid_bits, static_cast<unsigned>(response.size()));
            last_error_ = buffer;
            return false;
        }
        return true;
    }

    bool Anticoll(uint8_t cascade_command, std::vector<uint8_t>& result) {
        uint8_t command[2] = {cascade_command, 0x20};
        int valid_bits = 0;
        if (!Transceive(command, sizeof(command), result, valid_bits) || result.size() != 5 || valid_bits != 40) {
            char buffer[96];
            snprintf(buffer, sizeof(buffer), "anticoll invalid bits=%d bytes=%u",
                     valid_bits, static_cast<unsigned>(result.size()));
            last_error_ = buffer;
            return false;
        }

        uint8_t bcc = result[0] ^ result[1] ^ result[2] ^ result[3];
        if (bcc != result[4]) {
            char buffer[80];
            snprintf(buffer, sizeof(buffer), "anticoll bcc mismatch expected=0x%02X got=0x%02X", bcc, result[4]);
            last_error_ = buffer;
            return false;
        }
        return true;
    }

    bool Select(uint8_t cascade_command, const std::vector<uint8_t>& serial_part, uint8_t& sak) {
        if (serial_part.size() != 5) {
            return false;
        }

        uint8_t buffer[9] = {
            cascade_command,
            0x70,
            serial_part[0],
            serial_part[1],
            serial_part[2],
            serial_part[3],
            serial_part[4],
            0,
            0
        };

        if (!CalculateCrc(buffer, 7, buffer[7], buffer[8])) {
            return false;
        }

        std::vector<uint8_t> response;
        int valid_bits = 0;
        if (!Transceive(buffer, sizeof(buffer), response, valid_bits) || response.empty()) {
            return false;
        }

        sak = response[0];
        return true;
    }

    bool ReadUid(std::vector<uint8_t>& uid) {
        uid.clear();
        if (!RequestA()) {
            return false;
        }

        std::vector<uint8_t> cl1;
        if (!Anticoll(PICC_CMD_SEL_CL1, cl1)) {
            return false;
        }

        uint8_t sak = 0;
        if (!Select(PICC_CMD_SEL_CL1, cl1, sak)) {
            return false;
        }

        if (cl1[0] == PICC_CMD_CT || (sak & 0x04)) {
            uid.push_back(cl1[1]);
            uid.push_back(cl1[2]);
            uid.push_back(cl1[3]);

            std::vector<uint8_t> cl2;
            if (!Anticoll(PICC_CMD_SEL_CL2, cl2)) {
                return false;
            }
            if (!Select(PICC_CMD_SEL_CL2, cl2, sak)) {
                return false;
            }
            uid.insert(uid.end(), cl2.begin(), cl2.begin() + 4);
        } else {
            uid.insert(uid.end(), cl1.begin(), cl1.begin() + 4);
        }

        return !uid.empty();
    }

    static std::string FormatUid(const std::vector<uint8_t>& uid) {
        char buffer[4];
        std::string result;
        for (size_t i = 0; i < uid.size(); ++i) {
            if (i > 0) {
                result.push_back(':');
            }
            snprintf(buffer, sizeof(buffer), "%02X", uid[i]);
            result += buffer;
        }
        return result;
    }

    void PollLoop() {
        while (true) {
            std::vector<uint8_t> uid;
            auto now = esp_timer_get_time();
            if (ReadUid(uid)) {
                auto uid_text = FormatUid(uid);
                if ((uid_text != last_uid_ || now - last_seen_us_ > 2000000) && on_card_) {
                    ESP_LOGI(TAG, "Card UID: %s", uid_text.c_str());
                    on_card_(uid_text);
                }
                last_uid_ = uid_text;
                last_seen_us_ = now;
                vTaskDelay(pdMS_TO_TICKS(800));
            } else {
                if (now - last_seen_us_ > 3000000) {
                    last_uid_.clear();
                }
                if (now - last_debug_us_ > 2000000) {
                    ESP_LOGI(TAG, "Waiting for card: %s version=0x%02X irq=0x%02X err=0x%02X fifo=%u",
                             last_error_.empty() ? "no response" : last_error_.c_str(),
                             ReadRegister(VersionReg), ReadRegister(ComIrqReg),
                             ReadRegister(ErrorReg), ReadRegister(FIFOLevelReg));
                    last_debug_us_ = now;
                }
                vTaskDelay(pdMS_TO_TICKS(200));
            }
        }
    }

    static void PollTask(void* arg) {
        static_cast<Rc522Reader*>(arg)->PollLoop();
    }

public:
    Rc522Reader(spi_host_device_t host, gpio_num_t cs_gpio, gpio_num_t sck_gpio,
                gpio_num_t mosi_gpio, gpio_num_t miso_gpio, gpio_num_t rst_gpio)
        : host_(host),
          cs_gpio_(cs_gpio),
          sck_gpio_(sck_gpio),
          mosi_gpio_(mosi_gpio),
          miso_gpio_(miso_gpio),
          rst_gpio_(rst_gpio) {
    }

    bool Start(std::function<void(const std::string&)> on_card) {
        on_card_ = std::move(on_card);

        spi_bus_config_t bus_config = {};
        bus_config.mosi_io_num = mosi_gpio_;
        bus_config.miso_io_num = miso_gpio_;
        bus_config.sclk_io_num = sck_gpio_;
        bus_config.quadwp_io_num = GPIO_NUM_NC;
        bus_config.quadhd_io_num = GPIO_NUM_NC;
        bus_config.max_transfer_sz = 32;

        esp_err_t ret = spi_bus_initialize(host_, &bus_config, SPI_DMA_CH_AUTO);
        if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
            ESP_LOGW(TAG, "SPI bus init failed: %s", esp_err_to_name(ret));
            return false;
        }

        spi_device_interface_config_t device_config = {};
        device_config.clock_speed_hz = 1000 * 1000;
        device_config.mode = 0;
        device_config.spics_io_num = cs_gpio_;
        device_config.queue_size = 1;

        ret = spi_bus_add_device(host_, &device_config, &spi_);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "SPI add device failed: %s", esp_err_to_name(ret));
            return false;
        }

        InitChip();
        uint8_t version = ReadRegister(VersionReg);
        ESP_LOGI(TAG, "Version register: 0x%02X", version);
        if (!IsUsableVersion(version)) {
            ESP_LOGW(TAG, "RC522 not detected; skip polling");
            return false;
        }

        if (xTaskCreate(PollTask, "rc522_poll", 4096, this, 4, &task_handle_) != pdPASS) {
            ESP_LOGW(TAG, "Create poll task failed");
            return false;
        }

        initialized_ = true;
        return true;
    }

    bool initialized() const {
        return initialized_;
    }
};

#endif // __RC522_READER_H__
