// Muka Dexter di OLED SH1106 128x64 — lihat dexter_display.h untuk gambaran besarnya.
//
// Muka per keadaan (diputuskan Raihan, 8 Des 2026):
//   diam      : jam besar (angka gulir turun tiap ganti menit) + mata tidur, layar diredupkan,
//               posisi digeser 2 px tiap menit (anti burn-in)
//   dengerin  : mata bulat, kedip acak 2,5-6 dtk (juga dipakai saat "menyambung")
//   mikir     : mata lebih kecil melirik ke atas, gerak kiri-kanan pelan + titik berjalan;
//               dipicu emotion "thinking" dari relay (firmware sendiri tidak punya keadaan mikir)
//   ngomong   : mata bulat mantul berirama; mata senyum kalau relay mengirim emotion ceria
//   layar teknis (menyambung WiFi, aktivasi, error, notifikasi): UI bawaan OledDisplay
//   popup volume (9 Des): bar tipis + ikon speaker di tepi kanan, muncul saat volume berubah dari mana pun
//   layar teknis (9 Des): menggantikan UI bawaan saat boot, setel WiFi, aktivasi, update, peringatan &
//     notifikasi — mata Dexter melek pelan-pelan sepanjang boot + satu baris teks santai (bergantian)
//   layar musik (15 Des malam): saat musik Spotify jalan (relay mengirim info lagu lewat subtitle "#MUSIK"):
//     judul, penyanyi, garis waktu 1 px + bulatan, ikon sebelumnya / jeda / berikutnya, posisi & durasi.
//     Tahan BOOT = ganti ke mode senyum (muka senyum mantul) dan balik lagi. Lihat dexter_musik.h.
//   mode lirik (22 Des): baris lirik dari relay ("#LIRIK"): baris sekarang + baris berikut, naik tiap ganti baris.
//     Tahan BOOT muter playlist -> senyum -> lirik. Lagu tanpa lirik = tampil layar playlist.
//   baterai (28 Des): ikon kecil di muka diam, layar playlist & layar lirik (ngobrol = hilang). Popup persen + tegangan
//     turun dari atas: sentuh POWER, tahan BOOT waktu diam, charger dicolok/dicabut, tinggal 20% / 10%.
//     Pamit = "Dadah..." + mata merem sebelum mati.

#include "dexter_display.h"

#include "application.h"
#include "assets/lang_config.h"
#include "audio_codec.h"
#include "board.h"
#include "lvgl_font.h"
#include "lvgl_theme.h"

#include <esp_log.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <material_symbols.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>

#define TAG "DexterDisplay"

extern "C" {
LV_FONT_DECLARE(font_jam_dexter);
LV_FONT_DECLARE(font_ikon_dexter);
LV_FONT_DECLARE(font_daya_dexter);
}

namespace {

constexpr int kW = 128;
constexpr int kH = 64;
constexpr uint32_t kFrameMs = 50;        // 20 fps; port LVGL mengirim layar penuh tiap refresh

// Jam (posisi sama dengan pratinjau yang disetujui)
constexpr int kDigitW = 20;
constexpr int kDigitH = 24;
constexpr int kClockY = 10;
constexpr int kDigitX[4] = {16, 38, 70, 92};
constexpr uint32_t kRollMs = 450;
constexpr int kShift[8][2] = {{0, 0}, {2, 0}, {2, 2}, {0, 2}, {-2, 2}, {-2, 0}, {-2, -2}, {0, -2}};

// Kontras SH1106 (perintah 0x81, bawaan chip 0x80)
constexpr uint8_t kContrastDim = 0x20;
constexpr uint8_t kContrastNormal = 0x80;

// Mata dengerin / ngomong
constexpr int kEyeCx[2] = {45, 83};
constexpr int kEyeCy = 32;
constexpr int kEyeW = 26;
constexpr int kEyeHListen = 40;
constexpr int kEyeHTalk = 36;
constexpr uint32_t kBlinkMs = 200;
constexpr uint32_t kBlinkMinGapMs = 2500;
constexpr uint32_t kBlinkRandMs = 3500;

// Mikir
constexpr int kThinkCx[2] = {43, 81};
constexpr int kThinkCy = 20;
constexpr int kThinkW = 24;
constexpr int kThinkH = 28;
constexpr int kGlancePx = 7;
constexpr uint32_t kGlanceMs = 2400;
constexpr uint32_t kDotStepMs = 300;

// Ngomong: mantul & mata senyum
constexpr uint32_t kBounceMs = 360;
constexpr int kBouncePx = 2;
constexpr int kSmileX[2] = {32, 70};
constexpr int kSmileY = 27;
constexpr int kSmileSize = 26;
constexpr int kSmileWidth = 6;

// Popup volume (posisi sama dengan pratinjau yang disetujui 9 Des)
constexpr int kVolX = 116;          // grup 13 px: kapsul 6 px di x 119-124
constexpr int kVolXHidden = 130;    // di luar layar
constexpr int kVolY = 3;
constexpr int kVolW = 13;
constexpr int kVolH = 59;
constexpr int kVolBarH = 44;        // tinggi isi bar penuh
constexpr uint32_t kVolTampilMs = 1500;
constexpr const char* kIkonSpeaker = "\xEE\x80\x80";  // U+E000 di font_ikon_dexter
constexpr const char* kIkonBisu = "\xEE\x80\x81";     // U+E001

// Popup baterai (28 Des): tirai selebar layar yang turun dari atas, pas menutup jam. Angkanya pakai font jam.
constexpr int kBatH = 39;           // 37 baris isi + garis bawah + 1 baris jeda
constexpr int kBatYHidden = -kBatH;
constexpr int kBatIsiX = 2;         // letak isi baterai di dalam gambarnya
constexpr int kBatIsiW = 26;        // lebar isi baterai saat 100%
constexpr int kBatIsiH = 10;
constexpr int kBatGambarW = 32;     // gambar baterai termasuk kutub
constexpr int kBatPersenW = 11;     // tanda % (font teks)
// Ikon baterai kecil: petir (lagi dicas) di kiri, gambar baterai 14x7 di kanan
constexpr int kBatMenipis = 20;     // mulai kedip
constexpr int kBatIkonW = 21;       // petir 6 px + jeda 1 + baterai 14
constexpr int kBatIkonH = 9;
constexpr int kBatIkonX = 104;      // berakhir di x 124, sama di semua muka
constexpr int kBatIkonYDiam = 1;    // ikut geser anti burn-in
constexpr int kBatIkonYMusik = 4;   // sebaris judul lagu
constexpr int kBatIkonYLirik = 36;  // sebaris garis pemisah lirik
constexpr int kBatIkonYAkhir = 54;  // baris lirik terakhir: teksnya pindah ke tengah layar
constexpr int kBatIkonIsiW = 9;
constexpr int kBatIkonIsiH = 3;
constexpr uint32_t kBatKedipMs = 500;
constexpr const char* kIkonPetir = "\xEE\x80\xA0";  // U+E020 di font_daya_dexter

// Layar teknis: mata sama dengan muka (lebar 26, x 45/83) tapi lebih tinggi letaknya, teks satu baris di bawah
constexpr int kTekEyeCy = 23;       // mata maks 30 px: y 8-38
constexpr int kTekTextY = 46;       // font teks bawaan 14 px, tinggi baris 16
constexpr int kTekTextW = 124;
constexpr uint32_t kHalamanMs = 2200;
constexpr int64_t kNotifMukaMaksUs = 3000 * 1000;  // notifikasi saat muka aktif paling lama 3 dtk
constexpr int kMataMelek = 30;
constexpr int kMataLemes = 6;

// Teks bawaan xiaozhi -> teks santai Dexter + tinggi mata (boot: makin lama makin melek).
// '|' = ganti halaman. Ubah kata-katanya di sini.
struct TeksSantai {
    const char* asli;
    const char* santai;
    int mata;
};
const TeksSantai kTeksSantai[] = {
    {Lang::Strings::INITIALIZING, "Bangun dulu...", 3},
    {Lang::Strings::SCANNING_WIFI, "Nyari WiFi...", 8},
    {Lang::Strings::CHECKING_NEW_VERSION, "Ngecek update...", 20},
    {Lang::Strings::LOADING_PROTOCOL, "Nyambung server...", 26},
    {Lang::Strings::CONNECTING, "Nyambung...", 26},
    {Lang::Strings::ACTIVATION, "Aktivasi dulu", kMataMelek},
    {Lang::Strings::LOADING_ASSETS, "Ambil aset...", 20},
    {Lang::Strings::UPGRADING, "Lagi update...", 20},
    {Lang::Strings::PLEASE_WAIT, "Bentar ya...", 20},
    {Lang::Strings::WIFI_CONFIG_MODE, "Setel WiFi dulu", kMataMelek},
    {Lang::Strings::ENTERING_WIFI_CONFIG_MODE, "Masuk setel WiFi", kMataMelek},
    {Lang::Strings::ERROR, "Ada masalah", kMataLemes},
    {Lang::Strings::SERVER_NOT_CONNECTED, "Server nggak nyaut|Coba lagi bentar", kMataLemes},
    {Lang::Strings::SERVER_TIMEOUT, "Server kelamaan", kMataLemes},
    {Lang::Strings::SERVER_ERROR, "Gagal kirim|Cek WiFi dulu", kMataLemes},
    {Lang::Strings::UPGRADE_FAILED, "Update gagal", kMataLemes},
};

std::vector<std::string> PecahHalaman(const char* teks) {
    std::vector<std::string> hasil;
    std::string sekarang;
    for (const char* c = teks; *c != '\0'; c++) {
        if (*c == '|') {
            hasil.push_back(sekarang);
            sekarang.clear();
        } else {
            sekarang += *c;
        }
    }
    hasil.push_back(sekarang);
    return hasil;
}

bool DiawaliDengan(const std::string& teks, const char* awal) {
    size_t n = strlen(awal);
    return n > 0 && teks.compare(0, n, awal) == 0;
}

bool StateMuka(DeviceState state) {
    return state == kDeviceStateIdle || state == kDeviceStateConnecting ||
           state == kDeviceStateListening || state == kDeviceStateSpeaking ||
           state == kDeviceStateNotifying;
}

constexpr float kTwoPi = 6.2831853f;

// Port LVGL monokrom: hitam = piksel nyala, putih = piksel mati.
lv_color_t Lit() { return lv_color_black(); }
lv_color_t Dark() { return lv_color_white(); }

lv_obj_t* MakeBox(lv_obj_t* parent, int x, int y, int w, int h, int radius, lv_color_t color,
                  lv_opa_t opa) {
    lv_obj_t* obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_radius(obj, radius, 0);
    lv_obj_set_style_bg_color(obj, color, 0);
    lv_obj_set_style_bg_opa(obj, opa, 0);
    return obj;
}

// Gambar baterai: garis luar 1 px + kutub di kanan. Hasilnya kotak isi, lebarnya diatur belakangan sesuai persen.
lv_obj_t* MakeBaterai(lv_obj_t* parent, int x, int y, int isi_w, int isi_h, int radius) {
    int w = isi_w + 4;
    int h = isi_h + 4;
    MakeBox(parent, x, y, w, h, radius, Lit(), LV_OPA_COVER);
    MakeBox(parent, x + 1, y + 1, w - 2, h - 2, radius > 0 ? radius - 1 : 0, Dark(), LV_OPA_COVER);
    int kutub_h = isi_h > 6 ? isi_h / 2 : 3;
    MakeBox(parent, x + w, y + (h - kutub_h) / 2, isi_h > 6 ? 2 : 1, kutub_h, 0, Lit(), LV_OPA_COVER);
    return MakeBox(parent, x + 2, y + 2, isi_w, isi_h, 0, Lit(), LV_OPA_COVER);
}

lv_obj_t* MakeLabelDaya(lv_obj_t* parent, int x, int y, const char* teks) {
    lv_obj_t* label = lv_label_create(parent);
    lv_obj_remove_style_all(label);
    lv_obj_set_style_text_font(label, &font_daya_dexter, 0);
    lv_obj_set_style_text_color(label, Lit(), 0);
    lv_obj_set_pos(label, x, y);
    lv_label_set_text(label, teks);
    return label;
}

lv_obj_t* MakeDigit(lv_obj_t* cell, int y) {
    lv_obj_t* label = lv_label_create(cell);
    lv_obj_remove_style_all(label);
    lv_obj_set_style_text_font(label, &font_jam_dexter, 0);
    lv_obj_set_style_text_color(label, Lit(), 0);
    lv_obj_set_size(label, kDigitW, kDigitH);
    lv_obj_set_pos(label, 0, y);
    lv_label_set_text(label, "0");
    return label;
}

void SetDigitText(lv_obj_t* label, int digit) {
    char text[2] = {static_cast<char>('0' + digit), '\0'};
    lv_label_set_text(label, text);
}

int Wave(uint32_t elapsed, uint32_t period, int amplitude) {
    float phase = static_cast<float>(elapsed % period) / static_cast<float>(period) * kTwoPi;
    return static_cast<int>(std::lround(static_cast<float>(amplitude) * std::sin(phase)));
}

}  // namespace

DexterDisplay::DexterDisplay(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_handle_t panel,
                             int width, int height, bool mirror_x, bool mirror_y)
    : OledDisplay(panel_io, panel, width, height, mirror_x, mirror_y), io_(panel_io) {}

DexterDisplay::~DexterDisplay() {
    DisplayLockGuard lock(this);
    if (frame_timer_ != nullptr) {
        lv_timer_delete(frame_timer_);
        frame_timer_ = nullptr;
    }
    if (root_ != nullptr) {
        lv_obj_delete(root_);
        root_ = nullptr;
    }
}

void DexterDisplay::SetupUI() {
    OledDisplay::SetupUI();  // UI bawaan tetap dibangun untuk layar teknis

    DisplayLockGuard lock(this);
    if (root_ != nullptr) {
        return;
    }
    if (width_ != kW || height_ != kH) {
        ESP_LOGW(TAG, "Muka Dexter hanya untuk 128x64, layar %dx%d pakai UI bawaan", width_,
                 height_);
        return;
    }
    BuildFace();
    BuildBaterai();
    BuildVolume();  // dibuat setelah lapisan muka supaya tampil di atasnya (juga di atas UI bawaan)
    frame_timer_ = lv_timer_create(FrameCb, kFrameMs, this);
    Refresh();
}

void DexterDisplay::BuildFace() {
    root_ = MakeBox(lv_screen_active(), 0, 0, kW, kH, 0, Dark(), LV_OPA_COVER);

    // Diam: jam + mata tidur dalam satu grup supaya bisa digeser bersama
    idle_grp_ = MakeBox(root_, 0, 0, kW, kH, 0, Dark(), LV_OPA_TRANSP);
    idle_box_.x = 0;
    idle_box_.y = 0;
    for (int i = 0; i < 4; i++) {
        cell_[i] = MakeBox(idle_grp_, kDigitX[i], kClockY, kDigitW, kDigitH, 0, Dark(),
                           LV_OPA_TRANSP);  // memotong angka yang sedang bergulir
        digit_now_[i] = MakeDigit(cell_[i], 0);
        digit_in_[i] = MakeDigit(cell_[i], -kDigitH);
        Show(cell_[i], false);  // tampil setelah jam perangkat valid
    }
    colon_[0] = MakeBox(idle_grp_, 62, kClockY + 6, 3, 3, 0, Lit(), LV_OPA_COVER);
    colon_[1] = MakeBox(idle_grp_, 62, kClockY + 15, 3, 3, 0, Lit(), LV_OPA_COVER);
    Show(colon_[0], false);
    Show(colon_[1], false);
    sleep_eye_[0] = MakeBox(idle_grp_, 46, 46, 14, 3, 1, Lit(), LV_OPA_COVER);
    sleep_eye_[1] = MakeBox(idle_grp_, 68, 46, 14, 3, 1, Lit(), LV_OPA_COVER);

    // Mata bulat (dengerin, mikir, ngomong)
    for (int i = 0; i < 2; i++) {
        eye_[i] = MakeBox(root_, kEyeCx[i] - kEyeW / 2, kEyeCy - kEyeHListen / 2, kEyeW,
                          kEyeHListen, 8, Lit(), LV_OPA_COVER);
    }

    // Mata senyum: busur setengah lingkaran atas (bentuk ∩)
    for (int i = 0; i < 2; i++) {
        lv_obj_t* arc = lv_arc_create(root_);
        lv_obj_remove_style_all(arc);
        lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(arc, kSmileSize, kSmileSize);
        lv_obj_set_pos(arc, kSmileX[i], kSmileY);
        lv_arc_set_bg_angles(arc, 180, 360);
        lv_obj_set_style_arc_width(arc, kSmileWidth, LV_PART_MAIN);
        lv_obj_set_style_arc_color(arc, Lit(), LV_PART_MAIN);
        lv_obj_set_style_arc_opa(arc, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_arc_rounded(arc, true, LV_PART_MAIN);
        lv_obj_set_style_arc_opa(arc, LV_OPA_TRANSP, LV_PART_INDICATOR);
        smile_[i] = arc;
        smile_box_[i].x = kSmileX[i];
        smile_box_[i].y = kSmileY;
        Show(arc, false);
    }

    // Titik berjalan (mikir)
    for (int k = 0; k < 3; k++) {
        dot_[k] = MakeBox(root_, 92 + 10 * k, 50, 5, 5, 2, Lit(), LV_OPA_COVER);
        Show(dot_[k], false);
    }

    // Ikon WiFi putus: cuma muncul kalau ada masalah
    wifi_off_ = lv_label_create(root_);
    lv_obj_remove_style_all(wifi_off_);
    auto lvgl_theme = static_cast<LvglTheme*>(current_theme_);
    if (lvgl_theme != nullptr && lvgl_theme->icon_font() != nullptr) {
        lv_obj_set_style_text_font(wifi_off_, lvgl_theme->icon_font()->font(), 0);
    }
    lv_obj_set_style_text_color(wifi_off_, Lit(), 0);
    lv_label_set_text(wifi_off_, MATERIAL_SYMBOLS_WIFI_OFF);
    lv_obj_set_pos(wifi_off_, 0, 0);
    Show(wifi_off_, false);

    // Layar teknis: satu baris teks di bawah mata. Font TIDAK diset di label ini: diwarisi dari layar,
    // yang di-rebind OledDisplay::SetTheme. Font tema (LvglBuiltInFont = salinan lv_font_t di heap) diganti
    // saat aset memasang font teks; pointer lama yang disimpan di style lokal jadi menggantung -> crash saat
    // label digambar (boot loop build kelima 9 Des, "Refreshing display theme" lalu Guru Meditation).
    tek_label_ = lv_label_create(root_);
    lv_obj_remove_style_all(tek_label_);
    lv_obj_set_style_text_color(tek_label_, Lit(), 0);
    lv_obj_set_style_text_align(tek_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(tek_label_, kTekTextW);
    lv_obj_set_pos(tek_label_, (kW - kTekTextW) / 2, kTekTextY);
    lv_label_set_long_mode(tek_label_, LV_LABEL_LONG_SCROLL_CIRCULAR);  // kata kepanjangan: bergulir
    lv_label_set_text(tek_label_, "");
    Show(tek_label_, false);

    // Layar musik: dibuat paling akhir supaya menutup anak root_ lainnya. Teksnya juga mewarisi font layar.
    musik_.Bangun(root_, Lit(), Dark());
    lirik_.Bangun(root_, Lit(), Dark());  // [Raihan] 22 Des: mode lirik

    // Ikon baterai kecil: di atas semua muka. Latarnya gelap, jadi lirik yang lagi naik tidak nembus.
    bat_ikon_ = MakeBox(root_, kBatIkonX, kBatIkonYDiam, kBatIkonW, kBatIkonH, 0, Dark(), LV_OPA_COVER);
    bat_ikon_petir_ = MakeLabelDaya(bat_ikon_, 0, 0, kIkonPetir);
    bat_ikon_isi_ = MakeBaterai(bat_ikon_, 7, 1, kBatIkonIsiW, kBatIkonIsiH, 1);
    bat_ikon_box_.x = kBatIkonX;
    bat_ikon_box_.y = kBatIkonYDiam;
    Show(bat_ikon_, false);
}

void DexterDisplay::BuildVolume() {
    vol_grp_ = MakeBox(lv_screen_active(), kVolXHidden, kVolY, kVolW, kVolH, 4, Dark(), LV_OPA_COVER);
    MakeBox(vol_grp_, 3, 2, 6, kVolBarH + 2, 3, Lit(), LV_OPA_COVER);  // garis luar kapsul
    MakeBox(vol_grp_, 4, 3, 4, kVolBarH, 2, Dark(), LV_OPA_COVER);     // bagian dalam kapsul
    vol_fill_ = MakeBox(vol_grp_, 4, 3 + kVolBarH, 4, 0, 0, Lit(), LV_OPA_COVER);
    Show(vol_fill_, false);

    vol_icon_ = lv_label_create(vol_grp_);
    lv_obj_remove_style_all(vol_icon_);
    lv_obj_set_style_text_font(vol_icon_, &font_ikon_dexter, 0);
    lv_obj_set_style_text_color(vol_icon_, Lit(), 0);
    lv_obj_set_pos(vol_icon_, 2, 51);
    lv_label_set_text(vol_icon_, kIkonSpeaker);
    vol_muted_ = 0;

    vol_x_ = kVolXHidden;
    vol_grp_box_.x = kVolXHidden;
    vol_grp_box_.y = kVolY;
    Show(vol_grp_, false);
}

void DexterDisplay::BuildBaterai() {
    bat_grp_ = MakeBox(lv_screen_active(), 0, kBatYHidden, kW, kBatH, 0, Dark(), LV_OPA_COVER);
    MakeBox(bat_grp_, 0, kBatH - 2, kW, 1, 0, Lit(), LV_OPA_COVER);  // garis bawah tirai

    // Kiri: gambar baterai, di bawahnya tegangan + petir (lagi dicas)
    bat_kiri_ = MakeBox(bat_grp_, 0, 0, kBatGambarW + 6, kBatH - 2, 0, Dark(), LV_OPA_TRANSP);
    bat_isi_ = MakeBaterai(bat_kiri_, 0, 7, kBatIsiW, kBatIsiH, 2);
    bat_volt_ = MakeLabelDaya(bat_kiri_, 0, 23, "");
    bat_petir_ = MakeLabelDaya(bat_kiri_, 28, 23, kIkonPetir);

    // Kanan: angka besar + tanda % (font % TIDAK diset, diwarisi dari layar; alasannya di komentar tek_label_)
    bat_angka_ = lv_label_create(bat_grp_);
    lv_obj_remove_style_all(bat_angka_);
    lv_obj_set_style_text_font(bat_angka_, &font_jam_dexter, 0);
    lv_obj_set_style_text_color(bat_angka_, Lit(), 0);
    lv_label_set_text(bat_angka_, "");
    bat_tanda_ = lv_label_create(bat_grp_);
    lv_obj_remove_style_all(bat_tanda_);
    lv_obj_set_style_text_color(bat_tanda_, Lit(), 0);
    lv_label_set_text(bat_tanda_, "%");

    bat_y_ = kBatYHidden;
    bat_grp_box_.x = 0;
    bat_grp_box_.y = kBatYHidden;
    Show(bat_grp_, false);
}

// ---------------------------------------------------------------------------
// Baterai & pamit (28 Des)
// ---------------------------------------------------------------------------

void DexterDisplay::SetBaterai(int persen, int milivolt, bool dicas) {
    bat_persen_ = persen;
    bat_mv_ = milivolt;
    bat_dicas_ = dicas;
}

void DexterDisplay::ShowBaterai(int lama_ms) {
    DisplayLockGuard lock(this);
    if (!pamit_) {
        bat_tampil_ = true;
        bat_until_ = lv_tick_get() + static_cast<uint32_t>(lama_ms);
    }
}

void DexterDisplay::Pamit(const char* teks) {
    DisplayLockGuard lock(this);
    pamit_ = true;
    pamit_teks_ = teks;
    vol_tampil_ = false;  // popup minggir
    bat_tampil_ = false;
    perlu_refresh_ = true;
}

void DexterDisplay::AnimasiBaterai(uint32_t now) {
    if (bat_grp_ == nullptr) {
        return;
    }
    int persen = bat_persen_;
    bool dicas = bat_dicas_;

    // Ikon kecil (menipis = kedip). Waktu ngobrol tidak tampil.
    int x = kBatIkonX;
    int y = kBatIkonYMusik;
    bool ikon = persen > 0;
    if (face_ == Face::kDiam) {
        x += idle_box_.x;
        y = kBatIkonYDiam + idle_box_.y;
    } else if (face_ == Face::kLirik) {
        y = lirik_.BarisTerakhir() ? kBatIkonYAkhir : kBatIkonYLirik;
    } else if (face_ != Face::kMusik) {
        ikon = false;
    }
    bool menipis = !dicas && persen <= kBatMenipis;
    Show(bat_ikon_, ikon && (!menipis || (now / kBatKedipMs) % 2 == 0));
    if (ikon) {
        SetPos(bat_ikon_, bat_ikon_box_, x, y);
        Show(bat_ikon_petir_, dicas);
        int w = std::max(1, (persen * kBatIkonIsiW + 50) / 100);
        SetBox(bat_ikon_isi_, bat_ikon_isi_box_, 9 + w / 2, 3 + kBatIkonIsiH / 2, w, kBatIkonIsiH, 0);
    }
    musik_.SisihkanKanan(persen <= 0 ? 0 : dicas ? kBatIkonW + 3 : kBatIkonW - 7 + 3);  // 3 px jeda ke judul

    // Popup: turun / naik +-300 ms, sama halusnya dengan popup volume
    if (persen <= 0 || static_cast<int32_t>(now - bat_until_) >= 0) {
        bat_tampil_ = false;
    }
    int ty = bat_tampil_ ? 0 : kBatYHidden;
    if (bat_y_ != ty) {
        int d = (ty - bat_y_) * 45 / 100;
        if (d == 0) {
            d = ty > bat_y_ ? 1 : -1;
        }
        bat_y_ += d;
    }
    bool kelihatan = bat_y_ > kBatYHidden;
    Show(bat_grp_, kelihatan);
    if (!kelihatan) {
        return;
    }
    SetPos(bat_grp_, bat_grp_box_, 0, bat_y_);
    if (persen <= 0) {
        return;  // sensornya hilang waktu popup masih naik: biarkan angka terakhir
    }
    int w = std::max(1, (persen * kBatIsiW + 50) / 100);
    SetBox(bat_isi_, bat_isi_box_, kBatIsiX + w / 2, 9 + kBatIsiH / 2, w, kBatIsiH, 0);
    Show(bat_petir_, dicas);

    char teks[16];
    snprintf(teks, sizeof(teks), "%d", persen);
    if (bat_angka_teks_ != teks) {
        bat_angka_teks_ = teks;
        lv_label_set_text(bat_angka_, teks);
        // Ditengahkan: gambar baterai, jeda 10, angka (20 px + jeda 1), jeda 1, tanda %
        int angka_w = static_cast<int>(bat_angka_teks_.size()) * (kDigitW + 1);
        int x = (kW - (kBatGambarW + 10 + angka_w + 1 + kBatPersenW)) / 2;
        lv_obj_set_x(bat_kiri_, x);
        lv_obj_set_pos(bat_angka_, x + kBatGambarW + 10, 7);
        lv_obj_set_pos(bat_tanda_, x + kBatGambarW + 10 + angka_w + 1, 17);
    }
    int seperseratus = (bat_mv_ + 5) / 10;  // 3924 mV -> 3.92V
    snprintf(teks, sizeof(teks), "%d.%02dV", seperseratus / 100, seperseratus % 100);
    if (bat_volt_teks_ != teks) {
        bat_volt_teks_ = teks;
        lv_label_set_text(bat_volt_, teks);
    }
}

// ---------------------------------------------------------------------------
// Popup volume
// ---------------------------------------------------------------------------

void DexterDisplay::ShowVolume(int volume) {
    DisplayLockGuard lock(this);
    if (vol_grp_ == nullptr) {
        return;
    }
    vol_seen_ = volume;  // supaya pemantau di frame tidak memicu ulang
    TampilkanVolume(volume, lv_tick_get());
}

void DexterDisplay::TampilkanVolume(int volume, uint32_t now) {
    vol_target_ = std::max(0, std::min(100, volume));
    vol_tampil_ = true;
    vol_until_ = now + kVolTampilMs;
}

void DexterDisplay::AnimasiVolume(uint32_t now) {
    // Pantau volume dari sumber mana pun (tombol, tool MCP lewat suara, pengaturan awal)
    AudioCodec* codec = codec_.load();
    if (codec != nullptr) {
        int v = codec->output_volume();
        if (vol_seen_ < 0) {
            vol_seen_ = v;  // patokan awal: tidak memunculkan popup
            vol_target_ = std::max(0, std::min(100, v));
            vol_fill_h_ = kVolBarH * vol_target_ / 100;
        } else if (v != vol_seen_) {
            vol_seen_ = v;
            TampilkanVolume(v, now);
        }
    }
    if (vol_grp_ == nullptr) {
        return;
    }

    if (static_cast<int32_t>(now - vol_until_) >= 0) {
        vol_tampil_ = false;  // dicatat, bukan dihitung ulang: tick muter setelah ±25 hari nyala
    }
    int tx = vol_tampil_ ? kVolX : kVolXHidden;
    if (vol_x_ != tx) {
        int d = (tx - vol_x_) * 45 / 100;  // geser masuk/keluar ±300 ms (6 frame)
        if (d == 0) {
            d = tx > vol_x_ ? 1 : -1;
        }
        vol_x_ += d;
    }
    bool kelihatan = vol_x_ < kVolXHidden;
    Show(vol_grp_, kelihatan);
    if (!kelihatan) {
        return;
    }
    SetPos(vol_grp_, vol_grp_box_, vol_x_, kVolY);

    int target_h = kVolBarH * vol_target_ / 100;
    if (vol_fill_h_ != target_h) {
        int d = (target_h - vol_fill_h_) / 2;  // bar naik/turun halus
        if (d == 0) {
            d = target_h > vol_fill_h_ ? 1 : -1;
        }
        vol_fill_h_ += d;
    }
    Show(vol_fill_, vol_fill_h_ > 0);
    if (vol_fill_h_ > 0) {
        int top = 3 + kVolBarH - vol_fill_h_;
        SetBox(vol_fill_, vol_fill_box_, 6, top + vol_fill_h_ / 2, 4, vol_fill_h_,
               std::min(2, vol_fill_h_ / 2));
    }

    int muted = vol_target_ == 0 ? 1 : 0;
    if (muted != vol_muted_) {
        vol_muted_ = muted;
        lv_label_set_text(vol_icon_, muted ? kIkonBisu : kIkonSpeaker);
    }
}

// ---------------------------------------------------------------------------
// Dipanggil dari Application (task utama)
// ---------------------------------------------------------------------------

void DexterDisplay::SetStatus(const char* status) {
    LvglDisplay::SetStatus(status);
    DisplayLockGuard lock(this);
    tek_status_ = status != nullptr ? status : "";
    perlu_refresh_ = true;
}

bool DexterDisplay::SetEmotion(const char* emotion) {
    bool ok = OledDisplay::SetEmotion(emotion);  // ikon UI bawaan tetap diperbarui
    DisplayLockGuard lock(this);
    mood_ = MoodFrom(emotion);
    perlu_refresh_ = true;
    return ok;
}

void DexterDisplay::SetChatMessage(const char* role, const char* content) {
    // [Raihan] 15 Des malam: info lagu dari relay ("#MUSIK...") untuk layar musik, bukan subtitle
    if (role != nullptr && strcmp(role, "assistant") == 0) {
        InfoMusik info;
        PesanMusik jenis = UraiPesanMusik(content, info);
        if (jenis != PesanMusik::kBukan) {
            DisplayLockGuard lock(this);
            // Info yang telat datang setelah musik disela (perangkat sudah dengerin) diabaikan
            bool bicara = Application::GetInstance().GetDeviceState() == kDeviceStateSpeaking;
            if (jenis == PesanMusik::kInfo && bicara) {
                musik_info_ = std::move(info);
                musik_tick_ = lv_tick_get();
                musik_baru_ = true;
                musik_ada_ = true;
            } else {
                musik_ada_ = false;
                lirik_ada_ = false;
            }
            perlu_refresh_ = true;
            return;  // tidak diteruskan ke UI bawaan
        }
        // [Raihan] 22 Des: baris lirik dari relay ("#LIRIK...") untuk mode lirik. Bukan subtitle, dan TIDAK menutup
        // layar musik (subtitle lain di bawah dianggap Dexter ngomong lagi).
        InfoLirik lirik;
        PesanLirik jenis_lirik = UraiPesanLirik(content, lirik);
        if (jenis_lirik != PesanLirik::kBukan) {
            DisplayLockGuard lock(this);
            bool bicara = Application::GetInstance().GetDeviceState() == kDeviceStateSpeaking;
            if (jenis_lirik == PesanLirik::kBaris && bicara && musik_ada_) {
                lirik_info_ = std::move(lirik);
                lirik_baru_ = true;
                lirik_ada_ = true;
            } else {
                lirik_baru_ = false;
                lirik_ada_ = false;  // lagu tanpa lirik, atau baris telat datang setelah musik disela
            }
            perlu_refresh_ = true;
            return;
        }
        if (content != nullptr && content[0] != '\0') {
            DisplayLockGuard lock(this);
            if (musik_ada_) {  // Dexter ngomong lagi = musik sudah selesai
                musik_ada_ = false;
                perlu_refresh_ = true;
            }
        }
    }
    OledDisplay::SetChatMessage(role, content);  // subtitle tetap masuk ke UI bawaan
    if (role == nullptr || strcmp(role, "system") != 0) {
        return;
    }
    DisplayLockGuard lock(this);
    bool has_text = content != nullptr && content[0] != '\0';
    // Pesan saat masih "starting" = info versi firmware (user agent) -> tidak ditampilkan
    bool starting = Application::GetInstance().GetDeviceState() == kDeviceStateStarting;
    tek_pesan_ = (has_text && !starting) ? content : "";
    if (!has_text) {
        alert_active_ = false;
    } else {
        // Pesan sistem saat perangkat sudah jalan normal = peringatan (mis. gagal menyambung).
        // Saat boot/aktivasi pesannya ikut tampil di layar teknis lewat tek_pesan_.
        auto state = Application::GetInstance().GetDeviceState();
        if (state == kDeviceStateIdle || state == kDeviceStateConnecting ||
            state == kDeviceStateListening || state == kDeviceStateSpeaking) {
            alert_active_ = true;
        }
    }
    perlu_refresh_ = true;
}

void DexterDisplay::ClearChatMessages() {
    DisplayLockGuard lock(this);
    alert_active_ = false;
    perlu_refresh_ = true;
}

void DexterDisplay::ShowNotification(const char* notification, int duration_ms) {
    // UI bawaan tidak pernah tampil lagi, jadi notifikasinya tidak diteruskan ke sana. Pemanggilnya sering
    // task sistem bertumpukan kecil (event WiFi di sys_evt), jadi di sini cuma mencatat.
    DisplayLockGuard lock(this);
    DeviceState state = Application::GetInstance().GetDeviceState();
    int64_t lama = static_cast<int64_t>(duration_ms) * 1000;
    if (StateMuka(state)) {
        lama = std::min(lama, kNotifMukaMaksUs);  // notif "Terhubung ke ..." (30 dtk) jangan menahan muka
    }
    notif_text_ = notification != nullptr ? notification : "";
    notif_state_ = static_cast<int>(state);
    notif_until_us_ = esp_timer_get_time() + lama;
    perlu_refresh_ = true;
}

bool DexterDisplay::GantiModeMusik() {
    // Dipanggil dari timer tombol (tumpukan kecil): cuma mencatat, digambar di OnFrame
    DisplayLockGuard lock(this);
    if (!musik_ada_) {
        return false;
    }
    switch (mode_musik_) {
        case ModeMusik::kPlaylist:
            mode_musik_ = ModeMusik::kSenyum;
            break;
        case ModeMusik::kSenyum:
            mode_musik_ = ModeMusik::kLirik;
            break;
        default:
            mode_musik_ = ModeMusik::kPlaylist;
            break;
    }
    perlu_refresh_ = true;
    ESP_LOGI(TAG, "Tampilan musik: %s",
             mode_musik_ == ModeMusik::kSenyum ? "senyum"
             : mode_musik_ == ModeMusik::kPlaylist ? "playlist"
             : (lirik_ada_ ? "lirik" : "lirik (lagu ini tanpa lirik: tampil playlist)"));
    return true;
}

void DexterDisplay::UpdateStatusBar(bool update_all) {
    OledDisplay::UpdateStatusBar(update_all);  // jam, WiFi, baterai di UI bawaan
    if (codec_.load() == nullptr) {
        codec_.store(Board::GetInstance().GetAudioCodec());  // codec pasti sudah siap di titik ini
    }
    DisplayLockGuard lock(this);
    if (root_ == nullptr) {
        return;
    }
    UpdateClock(true);
    bool wifi_off =
        network_icon_ != nullptr && strcmp(network_icon_, MATERIAL_SYMBOLS_WIFI_OFF) == 0;
    wifi_off_flag_ = wifi_off;
    Show(wifi_off_, wifi_off && face_ != Face::kTeknis && face_ != Face::kMusik && face_ != Face::kLirik);
    perlu_refresh_ = true;  // juga mengakhiri notifikasi yang sudah lewat waktunya
}

// ---------------------------------------------------------------------------
// Pemilihan muka (lock sudah dipegang pemanggil)
// ---------------------------------------------------------------------------

bool DexterDisplay::Senyum() const {
    return mood_ == Mood::kSenyum || (musik_ada_ && mode_musik_ == ModeMusik::kSenyum);
}

DexterDisplay::Mood DexterDisplay::MoodFrom(const char* emotion) {
    if (emotion == nullptr) {
        return Mood::kNetral;
    }
    if (strcmp(emotion, "thinking") == 0) {
        return Mood::kMikir;
    }
    static const char* const kCeria[] = {"happy",   "laughing",  "funny",     "loving",
                                         "winking", "cool",      "relaxed",   "delicious",
                                         "kissy",   "confident", "silly"};
    for (const char* name : kCeria) {
        if (strcmp(emotion, name) == 0) {
            return Mood::kSenyum;
        }
    }
    return Mood::kNetral;
}

void DexterDisplay::Refresh() {
    if (root_ == nullptr) {
        return;
    }
    DeviceState state = Application::GetInstance().GetDeviceState();
    if (state != last_state_) {
        if (state == kDeviceStateConnecting || state == kDeviceStateListening ||
            state == kDeviceStateSpeaking) {
            alert_active_ = false;  // obrolan baru dimulai, peringatan lama selesai
        }
        if (state == kDeviceStateSpeaking && mood_ == Mood::kMikir) {
            mood_ = Mood::kNetral;
        }
        if (state != kDeviceStateSpeaking) {
            musik_ada_ = false;  // musik disela wake word / tombol, atau sambungan putus
            lirik_ada_ = false;
            lirik_baru_ = false;
        }
        last_state_ = state;
    }
    if (musik_baru_) {
        musik_baru_ = false;
        musik_.Pasang(musik_info_, musik_tick_);
    }
    if (lirik_baru_) {
        lirik_baru_ = false;
        lirik_.Pasang(lirik_info_, lv_tick_get());
    } else if (!lirik_ada_) {
        lirik_.Kosongkan();  // lagu berikutnya mulai tanpa animasi dari baris lama
    }

    Face face = Face::kTeknis;
    bool notif = NotifAktif(state);
    if (!pamit_ && !alert_active_ && !notif) {
        switch (state) {
            case kDeviceStateIdle:
                face = Face::kDiam;
                break;
            case kDeviceStateConnecting:
            case kDeviceStateListening:
                face = (mood_ == Mood::kMikir) ? Face::kMikir : Face::kDengerin;
                break;
            case kDeviceStateSpeaking:
                if (!musik_ada_ || mode_musik_ == ModeMusik::kSenyum) {
                    face = Face::kNgomong;
                } else if (mode_musik_ == ModeMusik::kLirik && lirik_ada_) {
                    face = Face::kLirik;
                } else {
                    face = Face::kMusik;  // playlist, atau mode lirik tapi lagu ini tanpa lirik
                }
                break;
            case kDeviceStateNotifying:
                face = Face::kNgomong;
                break;
            default:
                break;  // starting, setelan WiFi, aktivasi, upgrade, error -> layar teknis
        }
    }
    if (face == Face::kTeknis) {
        SusunLayarTeknis(state, notif);
    }

    if (face != face_) {
        ApplyFace(face);
    } else {
        ApplyVisibility();  // mood bisa berubah di tengah ngomong (netral <-> senyum)
    }
}

void DexterDisplay::ApplyFace(Face face) {
    if (face == Face::kTeknis && face_ != Face::kTeknis &&
        StateMuka(Application::GetInstance().GetDeviceState())) {
        // muncul di tengah obrolan: tidak perlu animasi bangun (pamit: mulai melek, terus merem pelan-pelan)
        tek_h_ = pamit_ ? kMataMelek : tek_target_h_;
    }
    face_ = face;
    uint32_t now = lv_tick_get();
    face_start_ = now;
    blinking_ = false;
    ScheduleBlink(now);
    dots_shown_ = -1;
    if (face == Face::kDiam) {
        UpdateClock(false);
    }
    SetContrast(face == Face::kDiam ? kContrastDim : kContrastNormal);
    ApplyVisibility();  // posisi digambar oleh OnFrame yang memanggil Refresh (atau frame berikutnya)
}

void DexterDisplay::ApplyVisibility() {
    bool tek = face_ == Face::kTeknis;
    Show(root_, true);  // UI bawaan selalu tertutup (layar teknis menggantikannya)
    Show(idle_grp_, face_ == Face::kDiam);
    Show(tek_label_, tek);
    Show(wifi_off_, wifi_off_flag_ && !tek && face_ != Face::kMusik && face_ != Face::kLirik);
    musik_.Tampil(face_ == Face::kMusik);
    lirik_.Tampil(face_ == Face::kLirik);
    bool smile = face_ == Face::kNgomong && Senyum();
    bool eyes = tek || face_ == Face::kDengerin || face_ == Face::kMikir ||
                (face_ == Face::kNgomong && !smile);
    for (int i = 0; i < 2; i++) {
        Show(eye_[i], eyes);
        Show(smile_[i], smile);
    }
    if (face_ != Face::kMikir) {
        for (int k = 0; k < 3; k++) {
            Show(dot_[k], false);
        }
    }
}

void DexterDisplay::SetContrast(uint8_t value) {
    if (io_ == nullptr || value == contrast_) {
        return;
    }
    uint8_t param[1] = {value};
    if (esp_lcd_panel_io_tx_param(io_, 0x81, param, 1) == ESP_OK) {
        contrast_ = value;
    } else {
        ESP_LOGW(TAG, "Gagal mengatur kontras OLED");
    }
}

// ---------------------------------------------------------------------------
// Jam
// ---------------------------------------------------------------------------

void DexterDisplay::UpdateClock(bool animate) {
    time_t now = time(nullptr);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    bool valid = tm_now.tm_year >= 2025 - 1900;
    if (valid != clock_valid_) {
        clock_valid_ = valid;
        for (int i = 0; i < 4; i++) {
            Show(cell_[i], valid);
        }
        Show(colon_[0], valid);
        Show(colon_[1], valid);
        if (!valid) {
            clock_min_ = -1;
        }
    }
    if (!valid) {
        return;  // jam belum diset server: yang tampil cuma mata tidur
    }

    int minute_of_day = tm_now.tm_hour * 60 + tm_now.tm_min;
    if (minute_of_day == clock_min_) {
        return;
    }
    bool first = clock_min_ < 0;
    clock_min_ = minute_of_day;
    int next[4] = {tm_now.tm_hour / 10, tm_now.tm_hour % 10, tm_now.tm_min / 10,
                   tm_now.tm_min % 10};

    FinishRoll();
    bool roll = animate && !first && face_ == Face::kDiam;
    uint8_t mask = 0;
    for (int i = 0; i < 4; i++) {
        if (!first && next[i] == digits_[i]) {
            continue;
        }
        digits_[i] = next[i];
        if (roll) {
            SetDigitText(digit_in_[i], next[i]);
            lv_obj_set_y(digit_in_[i], -kDigitH);
            mask = static_cast<uint8_t>(mask | (1u << i));
        } else {
            SetDigitText(digit_now_[i], next[i]);
            lv_obj_set_y(digit_now_[i], 0);
        }
    }
    if (roll && mask != 0) {
        roll_mask_ = mask;
        roll_start_ = lv_tick_get();
    }

    if (!first) {
        shift_step_ = (shift_step_ + 1) % 8;
        SetPos(idle_grp_, idle_box_, kShift[shift_step_][0], kShift[shift_step_][1]);
    }
}

void DexterDisplay::FinishRoll() {
    if (roll_mask_ == 0) {
        return;
    }
    for (int i = 0; i < 4; i++) {
        if (roll_mask_ & (1u << i)) {
            SetDigitText(digit_now_[i], digits_[i]);
            lv_obj_set_y(digit_now_[i], 0);
            lv_obj_set_y(digit_in_[i], -kDigitH);
        }
    }
    roll_mask_ = 0;
}

// ---------------------------------------------------------------------------
// Animasi per frame (timer LVGL, lock dipegang task LVGL)
// ---------------------------------------------------------------------------

void DexterDisplay::FrameCb(lv_timer_t* timer) {
    auto self = static_cast<DexterDisplay*>(lv_timer_get_user_data(timer));
    if (self != nullptr) {
        self->OnFrame();
    }
}

void DexterDisplay::ScheduleBlink(uint32_t now) {
    next_blink_ = now + kBlinkMinGapMs + esp_random() % kBlinkRandMs;
}

int DexterDisplay::BlinkHeight(uint32_t now, int full_h) {
    if (!blinking_ && static_cast<int32_t>(now - next_blink_) >= 0) {
        blinking_ = true;
        blink_start_ = now;
    }
    if (!blinking_) {
        return full_h;
    }
    uint32_t elapsed = now - blink_start_;
    if (elapsed >= kBlinkMs) {
        blinking_ = false;
        ScheduleBlink(now);
        return full_h;
    }
    uint32_t half = kBlinkMs / 2;
    uint32_t depth = elapsed < half ? elapsed : kBlinkMs - elapsed;  // 0..half
    int h = full_h - static_cast<int>(static_cast<uint32_t>(full_h - 3) * depth / half);
    return h < 3 ? 3 : h;
}

void DexterDisplay::OnFrame() {
    if (root_ == nullptr) {
        return;
    }
    // Semua perubahan tampilan dikerjakan di sini (task LVGL, tumpukan 6 KB), bukan di task pemanggil setter
    if (perlu_refresh_ || Application::GetInstance().GetDeviceState() != last_state_) {
        perlu_refresh_ = false;
        Refresh();
    }
    uint32_t now = lv_tick_get();

    AnimasiVolume(now);
    AnimasiBaterai(now);

    // Angka jam yang sedang bergulir turun
    if (roll_mask_ != 0) {
        uint32_t elapsed = now - roll_start_;
        if (elapsed >= kRollMs) {
            FinishRoll();
        } else {
            int p = static_cast<int>(elapsed * 1000 / kRollMs);  // 0..999
            int q = 1000 - p;
            int eased = 1000 - (q * q / 1000) * q / 1000;          // ease-out kubik
            int offset = (eased * kDigitH + 500) / 1000;
            for (int i = 0; i < 4; i++) {
                if (roll_mask_ & (1u << i)) {
                    lv_obj_set_y(digit_now_[i], offset);
                    lv_obj_set_y(digit_in_[i], offset - kDigitH);
                }
            }
        }
    }

    uint32_t since = now - face_start_;
    switch (face_) {
        case Face::kDengerin: {
            int h = BlinkHeight(now, kEyeHListen);
            for (int i = 0; i < 2; i++) {
                SetBox(eye_[i], eye_box_[i], kEyeCx[i], kEyeCy, kEyeW, h, std::min(8, h / 2));
            }
            break;
        }
        case Face::kMikir: {
            int dx = Wave(since, kGlanceMs, kGlancePx);
            for (int i = 0; i < 2; i++) {
                SetBox(eye_[i], eye_box_[i], kThinkCx[i] + dx, kThinkCy, kThinkW, kThinkH, 8);
            }
            int step = static_cast<int>((since / kDotStepMs) % 4);  // 0, 1, 2, 3 titik
            if (step != dots_shown_) {
                dots_shown_ = step;
                for (int k = 0; k < 3; k++) {
                    Show(dot_[k], k < step);
                }
            }
            break;
        }
        case Face::kNgomong: {
            int dy = Wave(since, kBounceMs, kBouncePx);
            if (Senyum()) {
                for (int i = 0; i < 2; i++) {
                    SetPos(smile_[i], smile_box_[i], kSmileX[i], kSmileY + dy);
                }
            } else {
                int h = BlinkHeight(now, kEyeHTalk);
                for (int i = 0; i < 2; i++) {
                    SetBox(eye_[i], eye_box_[i], kEyeCx[i], kEyeCy + dy, kEyeW, h,
                           std::min(8, h / 2));
                }
            }
            break;
        }
        case Face::kTeknis: {
            // Mata menuju tinggi target 1 px per frame (melek pelan-pelan), kedip kalau sudah cukup melek
            if (tek_h_ != tek_target_h_) {
                tek_h_ += tek_target_h_ > tek_h_ ? 1 : -1;
            }
            int h = tek_h_ >= 14 ? BlinkHeight(now, tek_h_) : tek_h_;
            for (int i = 0; i < 2; i++) {
                SetBox(eye_[i], eye_box_[i], kEyeCx[i], kTekEyeCy, kEyeW, h, std::min(8, h / 2));
            }
            if (halaman_.size() > 1 && now - halaman_mulai_ >= kHalamanMs) {
                halaman_idx_ = (halaman_idx_ + 1) % halaman_.size();
                lv_label_set_text(tek_label_, halaman_[halaman_idx_].c_str());
                halaman_mulai_ = now;
            }
            break;
        }
        case Face::kMusik:
            musik_.Frame(now);  // posisi berjalan, bulatan, angka (judul bergulir sendiri lewat animasi LVGL)
            break;
        case Face::kLirik:
            lirik_.Frame(now);  // animasi naik saat ganti baris
            break;
        default:
            break;  // diam: cuma animasi jam di atas
    }
}

// ---------------------------------------------------------------------------
// Layar teknis (lock sudah dipegang pemanggil)
// ---------------------------------------------------------------------------

bool DexterDisplay::NotifAktif(DeviceState state) const {
    // Notifikasi hanya berlaku di state tempat dia muncul: "Terhubung ke ..." saat boot tidak
    // menutupi "Ngecek update" / muka diam sesudahnya.
    return esp_timer_get_time() < notif_until_us_ && static_cast<int>(state) == notif_state_;
}

std::vector<std::string> DexterDisplay::Santai(const std::string& asli, int& mata) const {
    if (asli.empty()) {
        return {};
    }
    for (const auto& t : kTeksSantai) {
        if (asli == t.asli) {
            mata = t.mata;
            return PecahHalaman(t.santai);
        }
    }
    if (DiawaliDengan(asli, Lang::Strings::CONNECT_TO)) {  // "Hubungkan ke <SSID>..."
        std::string ssid = asli.substr(strlen(Lang::Strings::CONNECT_TO));
        if (ssid.size() >= 3 && ssid.compare(ssid.size() - 3, 3, "...") == 0) {
            ssid.resize(ssid.size() - 3);
        }
        mata = 12;
        return {"Nyambung WiFi...", ssid};
    }
    if (DiawaliDengan(asli, Lang::Strings::CONNECTED_TO)) {  // "Terhubung ke <SSID>"
        mata = 16;
        return {"WiFi nyambung", asli.substr(strlen(Lang::Strings::CONNECTED_TO))};
    }
    return Bungkus(asli);  // teks lain: apa adanya, dipotong per lebar layar
}

std::vector<std::string> DexterDisplay::Bungkus(const std::string& teks) const {
    std::vector<std::string> baris;
    // Font diambil saat ini juga (warisan dari layar), jangan disimpan: bisa diganti tema/aset
    const lv_font_t* font =
        tek_label_ != nullptr ? lv_obj_get_style_text_font(tek_label_, LV_PART_MAIN) : nullptr;
    if (font == nullptr) {
        if (!teks.empty()) {
            baris.push_back(teks);
        }
        return baris;
    }
    std::string kata;
    std::string sekarang;
    auto lebar = [font](const std::string& t) {
        lv_point_t ukuran;
        lv_text_get_size(&ukuran, t.c_str(), font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        return static_cast<int>(ukuran.x);
    };
    auto tutupKata = [&]() {
        if (kata.empty()) {
            return;
        }
        std::string coba = sekarang.empty() ? kata : sekarang + " " + kata;
        if (sekarang.empty() || lebar(coba) <= kTekTextW) {
            sekarang = coba;
        } else {
            baris.push_back(sekarang);
            sekarang = kata;  // kata yang lebih panjang dari layar tetap satu baris (label bergulir)
        }
        kata.clear();
    };
    for (char c : teks) {
        if (c == ' ' || c == '\n' || c == '\t') {
            tutupKata();
        } else {
            kata += c;
        }
    }
    tutupKata();
    if (!sekarang.empty()) {
        baris.push_back(sekarang);
    }
    return baris;
}

void DexterDisplay::PasangHalaman(const std::vector<std::string>& halaman) {
    if (halaman == halaman_) {
        return;
    }
    halaman_ = halaman;
    halaman_idx_ = 0;
    halaman_mulai_ = lv_tick_get();
    if (tek_label_ != nullptr) {
        lv_label_set_text(tek_label_, halaman_.empty() ? "" : halaman_[0].c_str());
    }
}

void DexterDisplay::SusunLayarTeknis(DeviceState state, bool notif) {
    if (pamit_) {
        PasangHalaman(PecahHalaman(pamit_teks_.c_str()));
        tek_target_h_ = 3;  // merem
        return;
    }
    std::vector<std::string> h;
    int mata = tek_target_h_;  // status yang tidak dikenal: mata tidak berubah
    auto tambah = [&h](const std::vector<std::string>& lain) { h.insert(h.end(), lain.begin(), lain.end()); };

    if (notif) {
        h = Santai(notif_text_, mata);
        if (StateMuka(state)) {
            mata = kMataMelek;  // notifikasi di tengah obrolan: mata melek biasa
        }
    } else if (alert_active_) {
        // Peringatan saat jalan normal (mis. server tidak menjawab): mata lemes
        int abaikan = 0;
        h = Santai(tek_status_, abaikan);
        tambah(Santai(tek_pesan_, abaikan));
        mata = kMataLemes;
    } else {
        switch (state) {
            case kDeviceStateStarting:
                h = Santai(tek_status_, mata);
                if (h.empty()) {
                    h = {"Bangun dulu..."};
                    mata = 3;
                }
                break;
            case kDeviceStateWifiConfiguring: {
                // Pesan bawaan: "Hubungkan ponsel ke hotspot <SSID>，akses melalui browser <URL>"
                h = {"Setel WiFi dulu"};
                mata = kMataMelek;
                const std::string& m = tek_pesan_;
                size_t a = m.find(Lang::Strings::CONNECT_TO_HOTSPOT);
                size_t b = m.find(Lang::Strings::ACCESS_VIA_BROWSER);
                if (a != std::string::npos && b != std::string::npos && b > a) {
                    size_t awal = a + strlen(Lang::Strings::CONNECT_TO_HOTSPOT);
                    std::string ssid = m.substr(awal, b - awal);
                    std::string url = m.substr(b + strlen(Lang::Strings::ACCESS_VIA_BROWSER));
                    if (DiawaliDengan(url, "http://")) {
                        url = url.substr(7);
                    }
                    if (!url.empty() && url.back() == '/') {
                        url.pop_back();
                    }
                    tambah({"Sambung HP ke", ssid, "Buka " + url});
                } else if (!m.empty()) {
                    tambah(Bungkus(m));
                }
                break;
            }
            case kDeviceStateActivating:
            case kDeviceStateUpgrading:
            default: {
                h = Santai(tek_status_, mata);
                bool aktivasi = tek_status_ == Lang::Strings::ACTIVATION;
                bool error = tek_status_ == Lang::Strings::ERROR;
                if (aktivasi) {
                    // Kode aktivasi (deret angka >= 4 digit) diberi halaman sendiri
                    std::string kode;
                    for (size_t i = 0; i < tek_pesan_.size() && kode.size() < 4; i++) {
                        kode.clear();
                        while (i < tek_pesan_.size() && tek_pesan_[i] >= '0' && tek_pesan_[i] <= '9') {
                            kode += tek_pesan_[i++];
                        }
                    }
                    if (kode.size() >= 4) {
                        h.push_back("Kode " + kode);
                    }
                }
                // Pesan ikut tampil untuk aktivasi, error, update, dan status yang tidak dikenal.
                // (Saat "ngecek update" / "nyambung server" pesan lama tidak ditampilkan.)
                bool dikenal = false;
                for (const auto& t : kTeksSantai) {
                    dikenal = dikenal || tek_status_ == t.asli;
                }
                if (aktivasi || error || state == kDeviceStateUpgrading || !dikenal) {
                    int abaikan = 0;
                    tambah(Santai(tek_pesan_, abaikan));
                }
                if (state == kDeviceStateFatalError || error) {
                    mata = kMataLemes;
                }
                break;
            }
        }
    }
    if (h.empty()) {
        h = {""};
    }
    tek_target_h_ = mata;
    PasangHalaman(h);
}

// ---------------------------------------------------------------------------
// Pembantu
// ---------------------------------------------------------------------------

void DexterDisplay::Show(lv_obj_t* obj, bool show) {
    if (obj == nullptr) {
        return;
    }
    bool hidden = lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN);
    if (show && hidden) {
        lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
    } else if (!show && !hidden) {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
}

void DexterDisplay::SetBox(lv_obj_t* obj, Box& cache, int cx, int cy, int w, int h, int r) {
    int x = cx - w / 2;
    int y = cy - h / 2;
    if (cache.w != w || cache.h != h) {
        lv_obj_set_size(obj, w, h);
        cache.w = w;
        cache.h = h;
    }
    if (cache.x != x || cache.y != y) {
        lv_obj_set_pos(obj, x, y);
        cache.x = x;
        cache.y = y;
    }
    if (cache.r != r) {
        lv_obj_set_style_radius(obj, r, 0);
        cache.r = r;
    }
}

void DexterDisplay::SetPos(lv_obj_t* obj, Box& cache, int x, int y) {
    if (cache.x != x || cache.y != y) {
        lv_obj_set_pos(obj, x, y);
        cache.x = x;
        cache.y = y;
    }
}
