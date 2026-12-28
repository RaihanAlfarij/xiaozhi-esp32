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
        SusunJudul();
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

void LayarMusik::SisihkanKanan(int px) {
    if (px != sisih_) {
        sisih_ = px;
        SusunJudul();
    }
}

void LayarMusik::SusunJudul() {
    if (grp_ == nullptr) {
        return;
    }
    // Judul yang muat tetap di tengah layar. Yang kepanjangan bergulir di sisa lebarnya, berhenti sebelum ikon.
    int x = kTeksX;
    int w = kTeksW - sisih_;
    lv_point_t ukuran;
    lv_text_get_size(&ukuran, judul_tampil_.c_str(), lv_obj_get_style_text_font(judul_, LV_PART_MAIN), 0, 0,
                     LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (ukuran.x <= w - sisih_) {
        x += sisih_;
        w -= sisih_;
    }
    lv_obj_set_width(judul_, w);
    lv_obj_set_x(judul_, x);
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

// ---------------------------------------------------------------------------
// Mode lirik (22 Des 2026)
// ---------------------------------------------------------------------------

namespace {

constexpr int kLirikAtasH = 38;       // area baris sekarang: y 0-37 (maks 2 baris, ditengahkan)
constexpr int kLirikGarisY = 40;      // garis pemisah 1 px
constexpr int kLirikGarisX = 32;
constexpr int kLirikGarisW = 64;
constexpr int kLirikBerikutY = 45;    // baris berikut (1 baris, diakhiri "..." kalau kepanjangan), y 45-60
constexpr int kLirikGeser = 14;       // ganti baris: isi mulai 14 px lebih bawah lalu naik ke tempatnya
constexpr uint32_t kLirikAnimMs = 250;

bool AngkaBertanda(const std::string& s, int& hasil) {
    if (s.empty() || s.size() > 7) {
        return false;
    }
    size_t i = 0;
    bool minus = false;
    if (s[0] == '-') {
        minus = true;
        i = 1;
        if (s.size() == 1) {
            return false;
        }
    }
    int v = 0;
    for (; i < s.size(); i++) {
        if (s[i] < '0' || s[i] > '9') {
            return false;
        }
        v = v * 10 + (s[i] - '0');
    }
    hasil = minus ? -v : v;
    return true;
}

int TinggiBaris(lv_obj_t* label) {
    const lv_font_t* font = lv_obj_get_style_text_font(label, LV_PART_MAIN);  // font saat ini (bisa diganti aset)
    int lh = font != nullptr ? lv_font_get_line_height(font) : 16;
    return lh > 0 ? lh : 16;
}

int HitungBaris(lv_obj_t* label, const std::string& teks, int lebar) {
    const lv_font_t* font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
    if (font == nullptr || teks.empty()) {
        return 1;
    }
    lv_point_t ukuran;
    lv_text_get_size(&ukuran, teks.c_str(), font, 0, 0, lebar, LV_TEXT_FLAG_NONE);
    int lh = TinggiBaris(label);
    int n = (ukuran.y + lh / 2) / lh;
    return n < 1 ? 1 : n;
}

}  // namespace

PesanLirik UraiPesanLirik(const char* teks, InfoLirik& lirik) {
    static const char kAwal[] = "#LIRIK";
    if (teks == nullptr || strncmp(teks, kAwal, sizeof(kAwal) - 1) != 0) {
        return PesanLirik::kBukan;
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
    if (!baris[0].empty()) {
        return PesanLirik::kBukan;  // mis. "#LIRIKAN": subtitle biasa
    }
    if (baris.size() >= 2 && baris[1] == "-") {
        return PesanLirik::kKosong;
    }
    InfoLirik baru;
    if (baris.size() < 3 || !AngkaBertanda(baris[1], baru.indeks) || baru.indeks < -1) {
        return PesanLirik::kBukan;  // rusak: diabaikan
    }
    baru.sekarang = baris[2];
    if (baris.size() >= 4) {
        baru.berikut = baris[3];
    }
    lirik = baru;
    return PesanLirik::kBaris;
}

void LayarLirik::Bangun(lv_obj_t* parent, lv_color_t nyala, lv_color_t mati) {
    if (grp_ != nullptr) {
        return;
    }
    grp_ = Kotak(parent, 0, 0, kW, 64, 0, mati, LV_OPA_COVER);
    isi_ = Kotak(grp_, 0, 0, kW, 64, 0, mati, LV_OPA_TRANSP);

    sekarang_ = Label(isi_, kTeksX, 0, nyala, nullptr);
    lv_obj_set_width(sekarang_, kTeksW);
    lv_obj_set_style_text_align(sekarang_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(sekarang_, LV_LABEL_LONG_DOT);  // > 2 baris: baris kedua diakhiri "..."

    garis_ = Kotak(isi_, kLirikGarisX, kLirikGarisY, kLirikGarisW, 1, 0, nyala, LV_OPA_COVER);

    berikut_ = Label(isi_, kTeksX, kLirikBerikutY, nyala, nullptr);
    lv_obj_set_size(berikut_, kTeksW, kBarisTeksH);
    lv_obj_set_style_text_align(berikut_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(berikut_, LV_LABEL_LONG_DOT);

    SusunSekarang();
    lv_obj_add_flag(grp_, LV_OBJ_FLAG_HIDDEN);
}

void LayarLirik::SusunSekarang() {
    int lh = TinggiBaris(sekarang_);
    baris_sekarang_ = HitungBaris(sekarang_, sekarang_tampil_, kTeksW) >= 2 ? 2 : 1;
    int h = baris_sekarang_ * lh;
    int area = berikut_tampil_.empty() ? 64 : kLirikAtasH;  // baris terakhir: ditengahkan di layar penuh
    int y = (area - h) / 2;
    sekarang_y_ = y < 0 ? 0 : y;
    lv_obj_set_size(sekarang_, kTeksW, h);
    lv_obj_set_pos(sekarang_, kTeksX, sekarang_y_);
    lv_obj_set_height(berikut_, lh);
}

void LayarLirik::Pasang(const InfoLirik& lirik, uint32_t now) {
    if (grp_ == nullptr) {
        return;
    }
    if (lirik.indeks == indeks_ && lirik.sekarang == sekarang_tampil_ && lirik.berikut == berikut_tampil_) {
        return;
    }
    bool maju = indeks_ != -2 && lirik.indeks > indeks_;  // mundur (lagu diulang / digeser) = langsung, tanpa animasi
    indeks_ = lirik.indeks;
    if (lirik.sekarang != sekarang_tampil_) {
        sekarang_tampil_ = lirik.sekarang;
        lv_label_set_text(sekarang_, sekarang_tampil_.c_str());
    }
    if (lirik.berikut != berikut_tampil_) {
        berikut_tampil_ = lirik.berikut;
        lv_label_set_text(berikut_, berikut_tampil_.c_str());
    }
    SusunSekarang();
    lv_obj_remove_flag(garis_, LV_OBJ_FLAG_HIDDEN);
    if (berikut_tampil_.empty()) {
        lv_obj_add_flag(garis_, LV_OBJ_FLAG_HIDDEN);  // baris terakhir: tanpa garis
    }
    if (maju) {
        anim_ = true;
        anim_mulai_ = now;
        geser_ = kLirikGeser;
    } else {
        anim_ = false;
        geser_ = 0;
    }
    lv_obj_set_y(isi_, geser_);
}

void LayarLirik::Frame(uint32_t now) {
    if (grp_ == nullptr || !anim_) {
        return;
    }
    uint32_t t = now - anim_mulai_;
    int geser = 0;
    if (t < kLirikAnimMs) {
        // ease-out: cepat di awal, melambat saat sampai
        float sisa = 1.0f - static_cast<float>(t) / static_cast<float>(kLirikAnimMs);
        geser = static_cast<int>(kLirikGeser * sisa * sisa + 0.5f);
    } else {
        anim_ = false;
    }
    if (geser != geser_) {
        geser_ = geser;
        lv_obj_set_y(isi_, geser_);
    }
}

void LayarLirik::Kosongkan() {
    indeks_ = -2;
    if (anim_ && isi_ != nullptr) {
        anim_ = false;
        geser_ = 0;
        lv_obj_set_y(isi_, 0);
    }
}

void LayarLirik::Tampil(bool tampil) {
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
