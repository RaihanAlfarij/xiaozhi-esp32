// Layar musik Dexter — lihat dexter_musik.h.

#include "dexter_musik.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

extern "C" {
LV_FONT_DECLARE(font_musik_dexter);
}

namespace {

// Tata letak 128x64 (font teks tema 14 px, tinggi baris 16; font_musik_dexter tinggi baris 9)
constexpr int kW = 128;
constexpr int kTeksX = 2;
constexpr int kTeksW = 124;
constexpr int kJudulY = 1;
constexpr int kPenyanyiY = 18;
constexpr int kBarisTeksH = 16;
constexpr int kGarisX = 4;           // garis waktu x 4-123
constexpr int kGarisW = 120;
constexpr int kGarisY = 42;
constexpr int kBulat = 5;            // bulatan 5x5 di atas garis
constexpr int kBawahY = 51;          // baris angka & ikon (9 px: y 51-59)
constexpr int kPosisiX = 2;
constexpr int kDurasiW = 36;         // rata kanan, berakhir di x 125
constexpr int kDurasiX = 126 - kDurasiW;
constexpr int kIkonSebelumX = 39;    // ikon 10 / 9 / 10 px, jarak 10 px, tengahnya x +-63
constexpr int kIkonMainX = 59;
constexpr int kIkonBerikutX = 78;

constexpr const char* kIkonSebelum = "\xEE\x80\x90";   // U+E010
constexpr const char* kIkonJeda = "\xEE\x80\x91";      // U+E011 (tampil saat lagu jalan, seperti pemutar musik)
constexpr const char* kIkonPutar = "\xEE\x80\x92";     // U+E012 (tampil saat jeda)
constexpr const char* kIkonBerikut = "\xEE\x80\x93";   // U+E013

lv_obj_t* Kotak(lv_obj_t* parent, int x, int y, int w, int h, int r, lv_color_t warna, lv_opa_t opa) {
    lv_obj_t* obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_radius(obj, r, 0);
    lv_obj_set_style_bg_color(obj, warna, 0);
    lv_obj_set_style_bg_opa(obj, opa, 0);
    return obj;
}

lv_obj_t* Label(lv_obj_t* parent, int x, int y, lv_color_t warna, const lv_font_t* font) {
    lv_obj_t* l = lv_label_create(parent);
    lv_obj_remove_style_all(l);
    if (font != nullptr) {
        lv_obj_set_style_text_font(l, font, 0);  // hanya font statis milik sendiri
    }
    lv_obj_set_style_text_color(l, warna, 0);
    lv_obj_set_pos(l, x, y);
    lv_label_set_text(l, "");
    return l;
}

bool Angka(const std::string& s, uint32_t& hasil) {
    if (s.empty() || s.size() > 10) {
        return false;
    }
    uint64_t v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') {
            return false;
        }
        v = v * 10 + static_cast<uint64_t>(c - '0');
    }
    if (v > 0xFFFFFFFFull) {
        return false;
    }
    hasil = static_cast<uint32_t>(v);
    return true;
}

}  // namespace

PesanMusik UraiPesanMusik(const char* teks, InfoMusik& info) {
    static const char kAwal[] = "#MUSIK";
    if (teks == nullptr || strncmp(teks, kAwal, sizeof(kAwal) - 1) != 0) {
        return PesanMusik::kBukan;
    }
    std::vector<std::string> baris;
    std::string sekarang;
    for (const char* c = teks + sizeof(kAwal) - 1; *c != '\0'; c++) {
        if (*c == '\n') {
            baris.push_back(sekarang);
            sekarang.clear();
        } else if (*c != '\r') {
            sekarang += *c;
        }
    }
    baris.push_back(sekarang);
    // baris[0] = sisa setelah "#MUSIK" (kosong), lalu isi
    if (baris.size() >= 2 && baris[1] == "-") {
        return PesanMusik::kSelesai;
    }
    InfoMusik baru;
    uint32_t main = 0;
    if (baris.size() < 4 || !Angka(baris[1], main) || !Angka(baris[2], baru.durasi_ms) ||
        !Angka(baris[3], baru.posisi_ms)) {
        return PesanMusik::kBukan;  // rusak: diperlakukan seperti subtitle biasa (diabaikan layar musik)
    }
    baru.main = main != 0;
    if (baris.size() >= 5) {
        baru.judul = baris[4];
    }
    if (baris.size() >= 6) {
        baru.penyanyi = baris[5];
    }
    info = baru;
    return PesanMusik::kInfo;
}

std::string FormatWaktu(uint32_t ms) {
    uint32_t detik = ms / 1000;
    uint32_t jam = detik / 3600;
    uint32_t menit = (detik / 60) % 60;
    uint32_t sisa = detik % 60;
    char buf[16];
    if (jam > 0) {
        snprintf(buf, sizeof(buf), "%u:%02u:%02u", static_cast<unsigned>(jam), static_cast<unsigned>(menit),
                 static_cast<unsigned>(sisa));
    } else {
        snprintf(buf, sizeof(buf), "%u:%02u", static_cast<unsigned>(detik / 60), static_cast<unsigned>(sisa));
    }
    return buf;
}

void LayarMusik::Bangun(lv_obj_t* parent, lv_color_t nyala, lv_color_t mati) {
    if (grp_ != nullptr) {
        return;
    }
    grp_ = Kotak(parent, 0, 0, kW, 64, 0, mati, LV_OPA_COVER);

    judul_ = Label(grp_, kTeksX, kJudulY, nyala, nullptr);
    lv_obj_set_width(judul_, kTeksW);
    lv_obj_set_style_text_align(judul_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(judul_, LV_LABEL_LONG_SCROLL_CIRCULAR);  // judul kepanjangan: bergulir

    penyanyi_ = Label(grp_, kTeksX, kPenyanyiY, nyala, nullptr);
    lv_obj_set_size(penyanyi_, kTeksW, kBarisTeksH);
    lv_obj_set_style_text_align(penyanyi_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(penyanyi_, LV_LABEL_LONG_DOT);  // penyanyi kepanjangan: diakhiri "..."

    garis_ = Kotak(grp_, kGarisX, kGarisY, kGarisW, 1, 0, nyala, LV_OPA_COVER);
    bulat_ = Kotak(grp_, kGarisX - kBulat / 2, kGarisY - kBulat / 2, kBulat, kBulat, kBulat / 2, nyala,
                   LV_OPA_COVER);
    bulat_x_ = kGarisX;

    posisi_ = Label(grp_, kPosisiX, kBawahY, nyala, &font_musik_dexter);
    durasi_ = Label(grp_, kDurasiX, kBawahY, nyala, &font_musik_dexter);
    lv_obj_set_width(durasi_, kDurasiW);
    lv_obj_set_style_text_align(durasi_, LV_TEXT_ALIGN_RIGHT, 0);

    lv_obj_t* sebelum = Label(grp_, kIkonSebelumX, kBawahY, nyala, &font_musik_dexter);
    lv_label_set_text(sebelum, kIkonSebelum);
    ikon_main_ = Label(grp_, kIkonMainX, kBawahY, nyala, &font_musik_dexter);
    lv_obj_t* berikut = Label(grp_, kIkonBerikutX, kBawahY, nyala, &font_musik_dexter);
    lv_label_set_text(berikut, kIkonBerikut);

    lv_obj_add_flag(grp_, LV_OBJ_FLAG_HIDDEN);
}

void LayarMusik::Pasang(const InfoMusik& info, uint32_t now) {
    info_ = info;
    info_tick_ = now;
    if (grp_ == nullptr) {
        return;
    }
    if (info_.judul != judul_tampil_) {
        judul_tampil_ = info_.judul;
        lv_label_set_text(judul_, judul_tampil_.c_str());
    }
    if (info_.penyanyi != penyanyi_tampil_) {
        penyanyi_tampil_ = info_.penyanyi;
        lv_label_set_text(penyanyi_, penyanyi_tampil_.c_str());
    }
    int main = info_.main ? 1 : 0;
    if (main != main_tampil_) {
        main_tampil_ = main;
        lv_label_set_text(ikon_main_, main ? kIkonJeda : kIkonPutar);
    }
    std::string durasi = info_.durasi_ms > 0 ? FormatWaktu(info_.durasi_ms) : std::string("-:--");
    if (durasi != durasi_tampil_) {
        durasi_tampil_ = durasi;
        lv_label_set_text(durasi_, durasi_tampil_.c_str());
    }
    Frame(now);
}

uint32_t LayarMusik::PosisiSekarang(uint32_t now) const {
    uint32_t pos = info_.posisi_ms;
    if (info_.main) {
        pos += now - info_tick_;  // tick 32-bit: selisih tetap benar walau tick melingkar
    }
    if (info_.durasi_ms > 0 && pos > info_.durasi_ms) {
        pos = info_.durasi_ms;
    }
    return pos;
}

void LayarMusik::Frame(uint32_t now) {
    if (grp_ == nullptr) {
        return;
    }
    uint32_t pos = PosisiSekarang(now);
    std::string teks = FormatWaktu(pos);
    if (teks != posisi_tampil_) {
        posisi_tampil_ = teks;
        lv_label_set_text(posisi_, posisi_tampil_.c_str());
    }
    int x = kGarisX;
    if (info_.durasi_ms > 0) {
        x = kGarisX + static_cast<int>(static_cast<uint64_t>(pos) * (kGarisW - 1) / info_.durasi_ms);
    }
    if (x != bulat_x_) {
        bulat_x_ = x;
        lv_obj_set_pos(bulat_, x - kBulat / 2, kGarisY - kBulat / 2);
    }
}

void LayarMusik::Tampil(bool tampil) {
    if (grp_ == nullptr) {
        return;
    }
    bool sembunyi = lv_obj_has_flag(grp_, LV_OBJ_FLAG_HIDDEN);
    if (tampil && sembunyi) {
        lv_obj_remove_flag(grp_, LV_OBJ_FLAG_HIDDEN);
    } else if (!tampil && !sembunyi) {
        lv_obj_add_flag(grp_, LV_OBJ_FLAG_HIDDEN);
    }
}
