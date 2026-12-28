// Tombol POWER dan baterai Dexter — lihat dexter_daya.h.

#include "dexter_daya.h"

#include "application.h"
#include "assets/lang_config.h"
#include "audio_codec.h"
#include "board.h"
#include "config.h"
#include "dexter_display.h"

#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_adc/adc_cali_scheme.h>
#include <esp_log.h>
#include <esp_sleep.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>

#define TAG "DayaDexter"

namespace {

// Kata-kata pamit. '|' = ganti halaman (tiap 2,2 detik).
constexpr const char* kPamit = "Dadah...";
constexpr const char* kPamitHabis = "Batre habis...|Cas dulu ya";

constexpr int kDetakMs = 100;
constexpr int kLamaPamit = 16;        // 1,6 detik: mata merem + sambungan ke server ditutup baik-baik
constexpr int kLamaPamitHabis = 44;   // 4,4 detik: dua halaman
constexpr int kJedaPutus = 2;         // layar gelap dulu, 0,2 detik kemudian listrik diputus
constexpr int kTungguTidur = 30;      // 3 detik masih hidup juga = listriknya bukan dari saklar
constexpr int kLepasSiap = 5;         // 0,5 detik
constexpr int kPopupMs = 2500;
constexpr int kPopupPeringatanMs = 5000;

constexpr int kUjiPasangMv = 300;     // pin baterai ditarik turun tapi masih segini = ada pembagi tegangan yang melawan
constexpr int kAdaUsbMv = 900;        // pin charger: nyolok +-1500 mV (sudah kena pull-down internal), dicabut 0

// Dijalankan paling awal, sebelum app_main: tahan listriknya, jadi tombol POWER sudah boleh dilepas.
struct TahanListrik {
    TahanListrik() {
        gpio_set_level(POWER_HOLD_GPIO, 1);
        gpio_set_direction(POWER_HOLD_GPIO, GPIO_MODE_OUTPUT);
    }
} tahan_listrik;

}  // namespace

void DayaDexter::PantauLepas::Detak(bool ditekan) {
    lama = ditekan ? 0 : std::min(lama + 1, 10000);
    siap = siap || lama >= kLepasSiap;
}

void DayaDexter::Mulai(DexterDisplay* layar, esp_lcd_panel_handle_t panel) {
    layar_ = layar;
    panel_ = panel;
    SiapkanAdc();

    esp_timer_create_args_t args = {};
    args.callback = [](void* arg) { static_cast<DayaDexter*>(arg)->Detak(); };
    args.arg = this;
    args.name = "daya";
    args.skip_unhandled_events = true;
    ESP_ERROR_CHECK(esp_timer_create(&args, &timer_));
    ESP_ERROR_CHECK(esp_timer_start_periodic(timer_, kDetakMs * 1000));
}

// ---------------------------------------------------------------------------
// Baterai
// ---------------------------------------------------------------------------

void DayaDexter::SiapkanAdc() {
    adc_oneshot_unit_init_cfg_t unit = {};
    unit.unit_id = ADC_UNIT_1;  // ADC1: tetap jalan walau WiFi nyala (ADC2 rebutan sama WiFi)
    adc_oneshot_chan_cfg_t kanal = {};
    kanal.atten = ADC_ATTEN_DB_12;  // rentang 0-3,1 V
    kanal.bitwidth = ADC_BITWIDTH_DEFAULT;
    if (adc_oneshot_new_unit(&unit, &adc_) != ESP_OK ||
        adc_oneshot_config_channel(adc_, BATTERY_ADC_CHANNEL, &kanal) != ESP_OK ||
        adc_oneshot_config_channel(adc_, USB_ADC_CHANNEL, &kanal) != ESP_OK) {
        ESP_LOGE(TAG, "ADC gagal disiapkan, fitur baterai mati");
        return;
    }
    adc_cali_curve_fitting_config_t kalibrasi = {};
    kalibrasi.unit_id = ADC_UNIT_1;
    kalibrasi.chan = BATTERY_ADC_CHANNEL;
    kalibrasi.atten = ADC_ATTEN_DB_12;
    kalibrasi.bitwidth = ADC_BITWIDTH_DEFAULT;
    if (adc_cali_create_scheme_curve_fitting(&kalibrasi, &kalibrasi_) != ESP_OK) {
        kalibrasi_ = nullptr;  // tetap jalan, cuma kurang teliti
    }

    // Pin charger selalu ditarik turun: kalau kabelnya belum ada, kebaca "charger tidak nyolok", bukan angka acak.
    gpio_pulldown_en(USB_GPIO);

    // Pin baterai ditarik turun sebentar. Pin kosong langsung 0 V; kalau ada baterai di balik 100k, dia bertahan.
    gpio_pulldown_en(BATTERY_GPIO);
    vTaskDelay(pdMS_TO_TICKS(30));
    int uji = BacaMv(BATTERY_ADC_CHANNEL);
    gpio_pulldown_dis(BATTERY_GPIO);
    ada_baterai_ = uji > kUjiPasangMv;
    ESP_LOGI(TAG, "Sensor baterai %s (uji %d mV)", ada_baterai_ ? "terpasang" : "belum terpasang", uji);
}

int DayaDexter::BacaMv(adc_channel_t kanal) const {
    int jumlah = 0;
    int n = 0;
    for (int i = 0; i < 16; i++) {
        int mentah = 0;
        if (adc_oneshot_read(adc_, kanal, &mentah) == ESP_OK) {
            jumlah += mentah;
            n++;
        }
    }
    if (n == 0) {
        return 0;
    }
    int mentah = jumlah / n;
    int mv = 0;
    if (kalibrasi_ == nullptr || adc_cali_raw_to_voltage(kalibrasi_, mentah, &mv) != ESP_OK) {
        mv = mentah * 3100 / 4095;
    }
    return mv;
}

void DayaDexter::PeriksaBaterai() {
    // Pembagi 100k/100k = tegangan di pin separuh tegangan baterai
    int mv = BacaMv(BATTERY_ADC_CHANNEL) * 2 * BATTERY_KOREKSI / 1000;
    bool dicas = BacaMv(USB_ADC_CHANNEL) > kAdaUsbMv;
    KabarBaterai kabar = baterai_.Baca(mv, dicas);

    persen_ = baterai_.Persen();
    dicas_ = baterai_.Dicas();
    if (layar_ != nullptr) {
        layar_->SetBaterai(baterai_.Persen(), baterai_.Milivolt(), baterai_.Dicas());
    }

    int popup_ms = 0;
    switch (kabar) {
        case KabarBaterai::kDicolok:
        case KabarBaterai::kDicabut:
            popup_ms = kPopupMs;
            break;
        case KabarBaterai::kTinggal10:
            bunyi_nanti_ = true;
            popup_ms = kPopupPeringatanMs;
            break;
        case KabarBaterai::kTinggal20:
            popup_ms = kPopupPeringatanMs;
            break;
        case KabarBaterai::kHabis:
            ESP_LOGW(TAG, "Baterai habis (%d mV)", baterai_.Milivolt());
            Matikan(kPamitHabis, kLamaPamitHabis);
            return;
        default:
            break;
    }
    if (popup_ms > 0 && layar_ != nullptr) {
        layar_->ShowBaterai(popup_ms);
    }
    if (dicas) {
        bunyi_nanti_ = false;
    }
    auto& app = Application::GetInstance();
    if (bunyi_nanti_ && app.GetDeviceState() == kDeviceStateIdle) {  // jangan nimpa omongan atau musik
        bunyi_nanti_ = false;
        app.Schedule([&app]() { app.PlaySound(Lang::Sounds::OGG_LOW_BATTERY); });
    }
    if (popup_ms > 0 || detak_ % 300 == 0) {  // log tiap 30 detik, buat dicocokkan sama multimeter
        ESP_LOGI(TAG, "Baterai %d mV (sekarang %d), %d%%%s", baterai_.Milivolt(), mv, baterai_.Persen(),
                 dicas ? ", dicas" : "");
    }
}

bool DayaDexter::BacaBaterai(int& persen, bool& dicas) const {
    persen = persen_;
    dicas = dicas_;
    return persen > 0;
}

// ---------------------------------------------------------------------------
// Tombol POWER
// ---------------------------------------------------------------------------

void DayaDexter::SentuhPower() {
    if (power_lepas_.siap) {
        TampilkanBaterai();
    }
}

void DayaDexter::TampilkanBaterai() {
    if (detak_mati_ >= 0 || layar_ == nullptr) {
        return;
    }
    if (persen_ > 0) {
        layar_->ShowBaterai(kPopupMs);
    } else {
        layar_->ShowNotification("Batre ga kebaca", kPopupMs);
    }
}

void DayaDexter::TahanPower() {
    if (power_lepas_.siap) {
        Matikan(kPamit, kLamaPamit);
    }
}

void DayaDexter::Matikan(const char* pamit, int lama_pamit) {
    if (detak_mati_ >= 0) {
        return;  // sudah dalam perjalanan mati
    }
    ESP_LOGI(TAG, "Matikan: %s", pamit);
    detak_mati_ = 0;
    lama_pamit_ = lama_pamit;
    if (layar_ != nullptr) {
        layar_->Pamit(pamit);
    }
    auto& app = Application::GetInstance();
    app.ResetProtocol();           // task utama menutup sambungan, jadi server tahu Dexter pergi (musik ikut berhenti)
    app.GetAudioService().Stop();  // suara diam sekarang juga
}

void DayaDexter::LanjutMatikan() {
    detak_mati_++;
    if (detak_mati_ == lama_pamit_) {
        Board::GetInstance().GetAudioCodec()->EnableOutput(false);  // ampli diam dulu, biar tidak "jeduk"
        if (panel_ != nullptr && layar_ != nullptr) {
            DisplayLockGuard lock(layar_);
            esp_lcd_panel_disp_on_off(panel_, false);
        }
    } else if (detak_mati_ == lama_pamit_ + kJedaPutus) {
        gpio_set_level(POWER_HOLD_GPIO, 0);  // listrik putus di sini, begitu tombolnya dilepas
    } else if (detak_mati_ >= lama_pamit_ + kJedaPutus + kTungguTidur && power_lepas_.lama >= kTungguTidur &&
               boot_lepas_.lama >= kLepasSiap) {
        Tidur();
    }
}

void DayaDexter::Tidur() {
    // Sampai sini berarti listrik tidak bisa diputus: rangkaian saklarnya belum ada, atau devkit dicolok USB laptop.
    // Tidur dalam (deep sleep); bangunnya lewat Play/Pause, karena GPIO 39 (POWER) tidak bisa membangunkan ESP32-S3.
    ESP_LOGW(TAG, "Listrik tidak putus -> tidur. Bangunin: pencet Play/Pause");
    rtc_gpio_pullup_en(BOOT_BUTTON_GPIO);
    rtc_gpio_pulldown_dis(BOOT_BUTTON_GPIO);
    esp_sleep_enable_ext0_wakeup(BOOT_BUTTON_GPIO, 0);
    esp_deep_sleep_start();
}

// ---------------------------------------------------------------------------

void DayaDexter::Detak() {
    detak_++;
    power_lepas_.Detak(gpio_get_level(POWER_BUTTON_GPIO) == 0);
    boot_lepas_.Detak(gpio_get_level(BOOT_BUTTON_GPIO) == 0);
    if (detak_mati_ >= 0) {
        LanjutMatikan();
    } else if (ada_baterai_ && detak_ % (1000 / kDetakMs) == 0) {
        PeriksaBaterai();
    }
}
