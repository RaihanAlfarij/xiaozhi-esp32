// Layar musik Dexter di OLED SH1106 128x64 (proyek Speaker AI ESP32, Raihan, 15 Des 2026 malam).
//
// Rancangan yang disetujui Raihan: judul, penyanyi, garis waktu 1 px + bulatan kecil, ikon
// sebelumnya / jeda-putar / berikutnya (digambar sendiri di font_ikon_dexter.c), posisi & durasi.
// Datanya dikirim relay lewat subtitle berawalan "#MUSIK" (server/relay/app.js, kirimInfoMusik):
//   "#MUSIK\n<1 main / 0 jeda>\n<durasi ms>\n<posisi ms>\n<judul>\n<penyanyi>"   atau   "#MUSIK\n-" = selesai.
// Relay mengirim info tiap 10 dtk + saat lagu/posisi berubah; di antaranya posisi dihitung sendiri dari tick.
//
// File ini cuma bergantung ke LVGL + std (tanpa ESP-IDF), jadi bisa diuji & dirender di PC.
// Port LVGL monokrom: warna "nyala" & "mati" diberikan pemanggil (hitam = piksel nyala).
#pragma once

#include <lvgl.h>

#include <cstdint>
#include <string>

struct InfoMusik {
    bool main = false;       // true = lagu jalan (posisi maju sendiri), false = jeda / buffering
    uint32_t durasi_ms = 0;  // 0 = belum diketahui
    uint32_t posisi_ms = 0;
    std::string judul;
    std::string penyanyi;
};

enum class PesanMusik { kBukan, kInfo, kSelesai };

// Membaca subtitle. kBukan = bukan pesan musik (subtitle biasa); kInfo = info diisi; kSelesai = "#MUSIK\n-".
PesanMusik UraiPesanMusik(const char* teks, InfoMusik& info);

// "m:ss" atau "j:mm:ss" (lagu >= 1 jam)
std::string FormatWaktu(uint32_t ms);

class LayarMusik {
public:
    // parent = lapisan muka (layar penuh). Teks judul & penyanyi TIDAK diberi font lokal: diwarisi dari
    // layar (font tema bisa diganti saat aset dimuat -> pointer lama menggantung, boot loop 9 Des).
    void Bangun(lv_obj_t* parent, lv_color_t nyala, lv_color_t mati);
    void Pasang(const InfoMusik& info, uint32_t now);  // info baru dari relay, now = lv_tick_get() saat diterima
    void Frame(uint32_t now);                          // tiap frame: posisi berjalan, bulatan, angka
    void Tampil(bool tampil);
    bool Siap() const { return grp_ != nullptr; }

    // Untuk uji: posisi (ms) & x bulatan yang sedang ditampilkan
    uint32_t PosisiSekarang(uint32_t now) const;
    int BulatanX() const { return bulat_x_; }

private:
    lv_obj_t* grp_ = nullptr;
    lv_obj_t* judul_ = nullptr;
    lv_obj_t* penyanyi_ = nullptr;
    lv_obj_t* garis_ = nullptr;
    lv_obj_t* bulat_ = nullptr;
    lv_obj_t* posisi_ = nullptr;
    lv_obj_t* durasi_ = nullptr;
    lv_obj_t* ikon_main_ = nullptr;

    InfoMusik info_;
    uint32_t info_tick_ = 0;
    std::string judul_tampil_;       // label hanya diset kalau teksnya berubah (set ulang = gulir mulai dari awal)
    std::string penyanyi_tampil_;
    std::string posisi_tampil_;
    std::string durasi_tampil_;
    int main_tampil_ = -1;
    int bulat_x_ = -1;
};
