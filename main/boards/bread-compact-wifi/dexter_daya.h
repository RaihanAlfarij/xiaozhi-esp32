// Daya Dexter: tombol POWER dan baterai (proyek Speaker AI ESP32, Raihan, 28 Des 2026).
//
// Cara kerja saklarnya:
//   Tombol POWER ditahan -> MOSFET Q1 kebuka -> listrik 5V masuk -> ESP32 nyala. Hal pertama yang dikerjakan firmware
//   (sebelum app_main) adalah bikin GPIO 8 HIGH: transistor Q2 ikut menahan Q1, jadi tombolnya boleh dilepas.
//   Mau mati: GPIO 8 LOW -> Q2 lepas -> Q1 nutup -> listrik putus.
//
// Tombol POWER:  sentuh = popup baterai  |  tahan 2 detik = "Dadah..." lalu mati (atau tidur, lihat Tidur()).
// Tombol BOOT / Play-Pause: tahan 1,5 detik waktu Dexter diam = popup baterai juga (diatur di compact_wifi_board.cc).
// Baterai:       dibaca tiap 1 detik dari GPIO 9, charger dicek dari GPIO 10. Hitungan persennya di dexter_baterai.h.
//
// Aman di-flash SEBELUM rangkaiannya disolder: kalau pembagi tegangan baterai belum ada, fitur baterai diam sendiri.
// Semua fungsi di sini jalan di task esp_timer (tumpukan kecil): jangan taruh kerjaan berat di dalamnya.
#pragma once

#include "dexter_baterai.h"

#include <esp_adc/adc_cali.h>
#include <esp_adc/adc_oneshot.h>
#include <esp_lcd_panel_ops.h>
#include <esp_timer.h>

#include <atomic>

class DexterDisplay;

class DayaDexter {
public:
    // Dipanggil sekali dari konstruktor papan, setelah layar dan tombol siap. layar boleh nullptr (OLED gagal).
    void Mulai(DexterDisplay* layar, esp_lcd_panel_handle_t panel);

    void SentuhPower();  // sentuh sebentar
    void TahanPower();   // tahan 2 detik
    void TampilkanBaterai();  // popup persen + tegangan (juga dipanggil dari tahan BOOT)

    // Tombol yang masih ditahan sejak Dexter nyala (POWER buat nyalain, Play/Pause buat bangunin) diabaikan sampai
    // sempat dilepas, biar satu pencetan tidak kebaca dua kali.
    bool BootSiap() const { return boot_lepas_.siap; }

    // Untuk Board::GetBatteryLevel (dipakai tool "status perangkat", jadi Dexter bisa jawab soal baterainya).
    bool BacaBaterai(int& persen, bool& dicas) const;

private:
    struct PantauLepas {
        int lama = 0;       // sudah berapa detak (100 ms) tombolnya tidak ditekan
        bool siap = false;  // sudah pernah dilepas 0,5 detik sejak nyala
        void Detak(bool ditekan);
    };

    void SiapkanAdc();
    int BacaMv(adc_channel_t kanal) const;
    void Detak();             // tiap 100 ms
    void PeriksaBaterai();    // tiap 1 detik
    void Matikan(const char* pamit, int lama_pamit);
    void LanjutMatikan();
    [[noreturn]] void Tidur();

    DexterDisplay* layar_ = nullptr;
    esp_lcd_panel_handle_t panel_ = nullptr;
    esp_timer_handle_t timer_ = nullptr;
    adc_oneshot_unit_handle_t adc_ = nullptr;
    adc_cali_handle_t kalibrasi_ = nullptr;

    Baterai baterai_;
    bool ada_baterai_ = false;       // pembagi tegangan baterai terpasang (dicek sekali waktu nyala)
    bool bunyi_nanti_ = false;       // peringatan 10% menunggu Dexter diam dulu
    std::atomic<int> persen_{0};
    std::atomic<bool> dicas_{false};

    PantauLepas power_lepas_;
    PantauLepas boot_lepas_;
    int detak_ = 0;
    int detak_mati_ = -1;            // -1 = lagi nyala; 0, 1, 2, ... = sudah berapa detak sejak mulai mati
    int lama_pamit_ = 0;
};
