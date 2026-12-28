#include "wifi_board.h"
#include "codecs/no_audio_codec.h"
#include "display/oled_display.h"
#include "dexter_display.h"
#include "dexter_daya.h"
#include "system_reset.h"
#include "application.h"
#include "button.h"
#include "config.h"
#include "mcp_server.h"
#include "lamp_controller.h"
#include "led/single_led.h"
#include "assets/lang_config.h"

#include <esp_log.h>
#include <esp_timer.h>

#include <algorithm>
#include <driver/i2c_master.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_vendor.h>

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
    DexterDisplay* dexter_display_ = nullptr;      // [Raihan] untuk popup volume
    esp_timer_handle_t volume_repeat_timer_ = nullptr;
    int volume_repeat_dir_ = 0;
    int volume_repeat_ticks_ = 0;
    Button boot_button_;
    Button touch_button_;
    Button volume_up_button_;
    Button volume_down_button_;
    Button power_button_;                          // [Raihan] 28 Des
    DayaDexter daya_;                              // [Raihan] 28 Des: tombol POWER + baterai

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
            .scl_speed_hz = 400 * 1000,
            .control_phase_bytes = 1,
            .dc_bit_offset = 6,
            .lcd_cmd_bits = 8,
            .lcd_param_bits = 8,
            .on_color_trans_done = nullptr,
            .user_ctx = nullptr,
            .flags = {
                .dc_low_on_data = 0,
                .disable_control_phase = 0,
            },
        };

        ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c(display_i2c_bus_, &io_config, &panel_io_));

        ESP_LOGI(TAG, "Install SSD1306 driver");
        esp_lcd_panel_dev_config_t panel_config = {};
        panel_config.reset_gpio_num = GPIO_NUM_NC;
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

        dexter_display_ = new DexterDisplay(panel_io_, panel_, DISPLAY_WIDTH, DISPLAY_HEIGHT, DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y);
        display_ = dexter_display_;
    }

    // [Raihan] 9 Des: ubah volume dari tombol + tampilkan popup
    void UbahVolume(int delta) {
        auto codec = GetAudioCodec();
        int volume = std::max(0, std::min(100, codec->output_volume() + delta));
        if (volume != codec->output_volume()) {
            codec->SetOutputVolume(volume);
        }
        if (dexter_display_ != nullptr) {
            dexter_display_->ShowVolume(volume);  // tetap muncul walau sudah mentok 0/100
        } else {
            GetDisplay()->ShowNotification(Lang::Strings::VOLUME + std::to_string(volume));
        }
    }

    void MulaiUbahVolume(int delta) {
        UbahVolume(delta);
        volume_repeat_dir_ = delta;
        volume_repeat_ticks_ = 0;
        if (volume_repeat_timer_ == nullptr) {
            esp_timer_create_args_t args = {};
            args.callback = [](void* arg) { static_cast<CompactWifiBoard*>(arg)->UlangVolume(); };
            args.arg = this;
            args.name = "vol_ulang";
            ESP_ERROR_CHECK(esp_timer_create(&args, &volume_repeat_timer_));
        }
        esp_timer_stop(volume_repeat_timer_);  // boleh gagal kalau memang tidak jalan
        esp_timer_start_periodic(volume_repeat_timer_, 150 * 1000);
    }

    void UlangVolume() {
        if (++volume_repeat_ticks_ >= 3) {  // mulai jalan terus +-450 ms setelah ditekan
            UbahVolume(volume_repeat_dir_);
        }
    }

    void BerhentiUbahVolume() {
        if (volume_repeat_timer_ != nullptr) {
            esp_timer_stop(volume_repeat_timer_);
        }
    }

    void InitializeButtons() {
        boot_button_.OnClick([this]() {
            if (!daya_.BootSiap()) {
                return;  // [Raihan] 28 Des: ini pencetan yang barusan bangunin Dexter dari tidur, bukan perintah
            }
            auto& app = Application::GetInstance();
            if (app.GetDeviceState() == kDeviceStateStarting) {
                EnterWifiConfigMode();
                return;
            }
            app.ToggleChatState();
        });
        // [Raihan] 15 Des malam: tahan BOOT +-1,5 dtk saat musik = ganti tampilan musik (playlist <-> senyum).
        // Klik biasa tetap mulai/akhiri obrolan (klik tidak terpicu setelah tahan lama).
        // [Raihan] 28 Des: waktu Dexter diam, tahan BOOT = popup baterai (persen + tegangan).
        boot_button_.OnLongPress([this]() {
            if (dexter_display_ != nullptr && dexter_display_->GantiModeMusik()) {
                return;
            }
            if (Application::GetInstance().GetDeviceState() == kDeviceStateIdle) {
                daya_.TampilkanBaterai();
            }
        });
        // [Raihan] 9 Des (tombol 21 Des): V+ (GPIO 40) volume naik, V- (GPIO 47) volume turun. Tekan = +-10, tahan = jalan
        // terus tiap 150 ms setelah +-450 ms. Popup volume di muka Dexter. Mic lewat tombol BOOT (klik = mulai/akhiri obrolan).
        volume_up_button_.OnPressDown([this]() { MulaiUbahVolume(10); });
        volume_up_button_.OnPressUp([this]() { BerhentiUbahVolume(); });
        volume_down_button_.OnPressDown([this]() { MulaiUbahVolume(-10); });
        volume_down_button_.OnPressUp([this]() { BerhentiUbahVolume(); });
        // [Raihan] 28 Des: POWER (GPIO 39). Sentuh = popup baterai, tahan 2 dtk = mati.
        power_button_.OnClick([this]() { daya_.SentuhPower(); });
        power_button_.OnLongPress([this]() { daya_.TahanPower(); });
    }

    // 物联网初始化，逐步迁移到 MCP 协议
    void InitializeTools() {
        static LampController lamp(LAMP_GPIO);
    }

public:
    CompactWifiBoard() :
        boot_button_(BOOT_BUTTON_GPIO),
        touch_button_(TOUCH_BUTTON_GPIO),
        volume_up_button_(VOLUME_UP_BUTTON_GPIO, VOLUME_BUTTON_ACTIVE_HIGH),
        volume_down_button_(VOLUME_DOWN_BUTTON_GPIO, VOLUME_BUTTON_ACTIVE_HIGH),
        power_button_(POWER_BUTTON_GPIO, false, 2000) {
        InitializeDisplayI2c();
        InitializeSsd1306Display();
        InitializeButtons();
        InitializeTools();
        daya_.Mulai(dexter_display_, panel_);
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

    // [Raihan] 28 Des: dipakai tool status perangkat, jadi Dexter bisa ditanya "batre lu tinggal berapa?"
    virtual bool GetBatteryLevel(int& level, bool& charging, bool& discharging) override {
        if (!daya_.BacaBaterai(level, charging)) {
            return false;
        }
        discharging = !charging;
        return true;
    }
};

DECLARE_BOARD(CompactWifiBoard);
