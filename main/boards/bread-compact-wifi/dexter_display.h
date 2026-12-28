// Muka Dexter di OLED SH1106 128x64 (proyek Speaker AI ESP32, Raihan).
//
// Turunan OledDisplay: UI bawaan xiaozhi tetap dibangun dan dipakai untuk layar teknis
// (menyambung, setelan WiFi, kode aktivasi, error, notifikasi). Lapisan muka ditumpuk
// di atasnya dan menutup layar penuh saat perangkat diam / dengerin / mikir / ngomong.
//
// Catatan port LVGL monokrom (esp_lvgl_port, RGB565): warna HITAM = piksel NYALA,
// PUTIH = piksel mati. Layar dirender & dikirim penuh (1 KB) tiap refresh.
#pragma once

#include "display/oled_display.h"
#include "device_state.h"
#include "dexter_musik.h"

#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

class AudioCodec;

class DexterDisplay : public OledDisplay {
public:
    DexterDisplay(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_handle_t panel, int width,
                  int height, bool mirror_x, bool mirror_y);
    ~DexterDisplay() override;

    void SetupUI() override;
    void SetStatus(const char* status) override;
    bool SetEmotion(const char* emotion) override;
    void SetChatMessage(const char* role, const char* content) override;
    void ClearChatMessages() override;
    using LvglDisplay::ShowNotification;
    void ShowNotification(const char* notification, int duration_ms = 3000) override;
    void UpdateStatusBar(bool update_all = false) override;

    // Popup volume di tepi kanan (bar tipis + ikon speaker). Dipanggil tombol volume; perubahan volume dari
    // sumber lain (mis. tool MCP lewat suara) terdeteksi sendiri tiap frame.
    void ShowVolume(int volume);

    // [Raihan] 15 Des malam: tahan BOOT saat musik = ganti tampilan musik. 22 Des: muter playlist -> senyum -> lirik.
    // Diingat sampai speaker dimatikan. Di luar musik tidak melakukan apa-apa (hasil false).
    bool GantiModeMusik();

    // [Raihan] 28 Des: baterai & tombol POWER. Hitungannya di dexter_daya.cc, di sini cuma digambar.
    // persen 0 = belum ada baterai yang kebaca (ikon & popup hilang). Boleh dipanggil dari task mana pun.
    void SetBaterai(int persen, int milivolt, bool dicas);
    void ShowBaterai(int lama_ms);     // popup baterai turun dari atas layar
    void Pamit(const char* teks);      // teks pamit + mata merem, sebelum listrik diputus ('|' = ganti halaman)

private:
    // kTeknis = layar teknis Dexter (boot, setel WiFi, aktivasi, update, peringatan, notifikasi)
    // kMusik = layar musik (15 Des malam): judul, penyanyi, garis waktu, ikon, posisi/durasi (dexter_musik.h)
    // kLirik = mode lirik (22 Des): baris sekarang + baris berikut (dexter_musik.h, LayarLirik)
    enum class Face { kTeknis, kDiam, kDengerin, kMikir, kNgomong, kMusik, kLirik };
    enum class ModeMusik { kPlaylist, kSenyum, kLirik };
    enum class Mood { kNetral, kMikir, kSenyum };

    // Posisi & ukuran terakhir yang dipasang ke objek, supaya LVGL tidak digambar ulang
    // kalau nilainya sama.
    struct Box {
        int x = -1000;
        int y = -1000;
        int w = -1;
        int h = -1;
        int r = -1;
    };

    void BuildFace();
    void BuildVolume();
    void BuildBaterai();
    void SusunLayarTeknis(DeviceState state, bool notif);
    void PasangHalaman(const std::vector<std::string>& halaman);
    std::vector<std::string> Santai(const std::string& asli, int& mata) const;
    std::vector<std::string> Bungkus(const std::string& teks) const;
    bool NotifAktif(DeviceState state) const;
    void TampilkanVolume(int volume, uint32_t now);
    void AnimasiVolume(uint32_t now);
    void AnimasiBaterai(uint32_t now);
    void Refresh();                   // pilih muka dari keadaan perangkat (lock dipegang)
    void ApplyFace(Face face);
    void ApplyVisibility();
    void UpdateClock(bool animate);
    void FinishRoll();
    void SetContrast(uint8_t value);
    void ScheduleBlink(uint32_t now);
    int BlinkHeight(uint32_t now, int full_h);
    void OnFrame();
    static void FrameCb(lv_timer_t* timer);

    bool Senyum() const;              // mata senyum saat ngomong (emosi ceria, atau mode senyum saat musik)
    static Mood MoodFrom(const char* emotion);
    static void Show(lv_obj_t* obj, bool show);
    static void SetBox(lv_obj_t* obj, Box& cache, int cx, int cy, int w, int h, int r);
    static void SetPos(lv_obj_t* obj, Box& cache, int x, int y);

    esp_lcd_panel_io_handle_t io_ = nullptr;

    lv_obj_t* root_ = nullptr;         // lapisan muka, layar penuh
    lv_obj_t* idle_grp_ = nullptr;     // jam + mata tidur (digeser anti burn-in)
    lv_obj_t* cell_[4] = {};
    lv_obj_t* digit_now_[4] = {};
    lv_obj_t* digit_in_[4] = {};
    lv_obj_t* colon_[2] = {};
    lv_obj_t* sleep_eye_[2] = {};
    lv_obj_t* eye_[2] = {};
    lv_obj_t* smile_[2] = {};
    lv_obj_t* dot_[3] = {};
    lv_obj_t* wifi_off_ = nullptr;
    lv_timer_t* frame_timer_ = nullptr;

    Face face_ = Face::kDiam;  // bukan kTeknis supaya Refresh pertama memanggil ApplyFace
    Mood mood_ = Mood::kNetral;
    DeviceState last_state_ = kDeviceStateUnknown;
    bool alert_active_ = false;
    int64_t notif_until_us_ = 0;
    int notif_state_ = -1;             // DeviceState saat notifikasi muncul
    std::string notif_text_;
    std::string tek_status_;           // status terakhir (SetStatus)
    std::string tek_pesan_;            // pesan sistem terakhir (SetChatMessage "system")
    lv_obj_t* tek_label_ = nullptr;
    std::vector<std::string> halaman_;  // teks layar teknis, bergantian
    size_t halaman_idx_ = 0;
    uint32_t halaman_mulai_ = 0;
    int tek_h_ = 3;                    // tinggi mata layar teknis sekarang (3 = merem)
    int tek_target_h_ = 3;
    bool wifi_off_flag_ = false;
    // Setter cuma mencatat; Refresh dikerjakan di task LVGL (OnFrame). Pemanggil setter bisa task sistem
    // bertumpukan kecil (event WiFi: sys_evt 4 KB) — boot loop build kelima 9 Des.
    bool perlu_refresh_ = false;
    uint8_t contrast_ = 0;             // 0 = belum pernah diset

    bool clock_valid_ = false;
    int clock_min_ = -1;
    int digits_[4] = {0, 0, 0, 0};
    uint8_t roll_mask_ = 0;
    uint32_t roll_start_ = 0;
    int shift_step_ = 0;

    uint32_t face_start_ = 0;
    uint32_t next_blink_ = 0;
    uint32_t blink_start_ = 0;
    bool blinking_ = false;
    int dots_shown_ = -1;

    Box eye_box_[2];
    Box smile_box_[2];
    Box idle_box_;

    // Popup volume (anak layar, di atas muka & UI bawaan)
    lv_obj_t* vol_grp_ = nullptr;
    lv_obj_t* vol_fill_ = nullptr;
    lv_obj_t* vol_icon_ = nullptr;
    Box vol_grp_box_;
    Box vol_fill_box_;
    std::atomic<AudioCodec*> codec_{nullptr};  // diisi dari task utama setelah codec siap
    int vol_seen_ = -1;      // volume terakhir yang terbaca (-1 = belum ada patokan)
    int vol_target_ = 0;     // volume yang sedang ditampilkan bar
    int vol_fill_h_ = 0;     // tinggi isi bar sekarang (px, bergerak ke target)
    int vol_x_ = 0;          // posisi x popup sekarang
    int vol_muted_ = -1;     // ikon yang terpasang: 1 bisu, 0 speaker
    bool vol_tampil_ = false;
    uint32_t vol_until_ = 0; // popup tampil sampai tick ini

    // Layar musik (15 Des malam). Info datang dari task utama (SetChatMessage "#MUSIK..."), dipasang di task LVGL.
    LayarMusik musik_;
    InfoMusik musik_info_;
    uint32_t musik_tick_ = 0;    // lv_tick saat info diterima (posisi dihitung maju dari sini)
    bool musik_baru_ = false;    // info baru belum dipasang ke layar
    bool musik_ada_ = false;     // musik sedang jalan (ada info, perangkat "bicara")
    ModeMusik mode_musik_ = ModeMusik::kPlaylist;  // tahan BOOT: playlist -> senyum -> lirik (bawaan playlist)
    // Mode lirik (22 Des). Baris datang dari task utama (SetChatMessage "#LIRIK..."), dipasang di task LVGL.
    LayarLirik lirik_;
    InfoLirik lirik_info_;
    bool lirik_baru_ = false;    // baris baru belum dipasang ke layar
    bool lirik_ada_ = false;     // lagu ini punya lirik dan barisnya sudah datang (false = tampil layar playlist)

    // Baterai (28 Des). Angkanya ditulis task lain (dexter_daya.cc), digambar di OnFrame.
    std::atomic<int> bat_persen_{0};
    std::atomic<int> bat_mv_{0};
    std::atomic<bool> bat_dicas_{false};
    // Ikon kecil: muka diam, layar playlist, layar lirik. Satu gambar, pindah tempat sesuai muka.
    lv_obj_t* bat_ikon_ = nullptr;
    lv_obj_t* bat_ikon_isi_ = nullptr;
    lv_obj_t* bat_ikon_petir_ = nullptr;
    Box bat_ikon_box_;
    Box bat_ikon_isi_box_;
    // Popup (anak layar, di atas muka)
    lv_obj_t* bat_grp_ = nullptr;
    lv_obj_t* bat_kiri_ = nullptr;     // gambar baterai + tegangan
    lv_obj_t* bat_isi_ = nullptr;
    lv_obj_t* bat_angka_ = nullptr;
    lv_obj_t* bat_tanda_ = nullptr;    // "%"
    lv_obj_t* bat_volt_ = nullptr;
    lv_obj_t* bat_petir_ = nullptr;
    Box bat_grp_box_;
    Box bat_isi_box_;
    std::string bat_angka_teks_;       // label diset ulang cuma kalau teksnya berubah
    std::string bat_volt_teks_;
    int bat_y_ = 0;
    bool bat_tampil_ = false;
    uint32_t bat_until_ = 0;           // popup tampil sampai tick ini

    // Pamit sebelum mati (28 Des)
    bool pamit_ = false;
    std::string pamit_teks_;
};
