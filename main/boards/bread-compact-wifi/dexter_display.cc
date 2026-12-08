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

#include "dexter_display.h"

#include "application.h"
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
#include <cstring>
#include <ctime>

#define TAG "DexterDisplay"

extern "C" {
LV_FONT_DECLARE(font_jam_dexter);
LV_FONT_DECLARE(font_ikon_dexter);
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

    bool tampil = static_cast<int32_t>(vol_until_ - now) > 0;
    int tx = tampil ? kVolX : kVolXHidden;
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
    Refresh();
}

bool DexterDisplay::SetEmotion(const char* emotion) {
    bool ok = OledDisplay::SetEmotion(emotion);  // ikon UI bawaan tetap diperbarui
    DisplayLockGuard lock(this);
    mood_ = MoodFrom(emotion);
    Refresh();
    return ok;
}

void DexterDisplay::SetChatMessage(const char* role, const char* content) {
    OledDisplay::SetChatMessage(role, content);  // subtitle tetap masuk ke UI bawaan
    if (role == nullptr || strcmp(role, "system") != 0) {
        return;
    }
    DisplayLockGuard lock(this);
    bool has_text = content != nullptr && content[0] != '\0';
    if (!has_text) {
        alert_active_ = false;
    } else {
        // Pesan sistem saat perangkat sudah jalan normal = peringatan (mis. gagal menyambung).
        // Pesan saat boot/aktivasi diabaikan, layarnya memang sudah layar teknis.
        auto state = Application::GetInstance().GetDeviceState();
        if (state == kDeviceStateIdle || state == kDeviceStateConnecting ||
            state == kDeviceStateListening || state == kDeviceStateSpeaking) {
            alert_active_ = true;
        }
    }
    Refresh();
}

void DexterDisplay::ClearChatMessages() {
    DisplayLockGuard lock(this);
    alert_active_ = false;
    Refresh();
}

void DexterDisplay::ShowNotification(const char* notification, int duration_ms) {
    LvglDisplay::ShowNotification(notification, duration_ms);
    DisplayLockGuard lock(this);
    notif_until_us_ = esp_timer_get_time() + static_cast<int64_t>(duration_ms) * 1000;
    Refresh();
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
    Show(wifi_off_, wifi_off);
    Refresh();  // juga mengakhiri notifikasi yang sudah lewat waktunya
}

// ---------------------------------------------------------------------------
// Pemilihan muka (lock sudah dipegang pemanggil)
// ---------------------------------------------------------------------------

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
        last_state_ = state;
    }

    Face face = Face::kText;
    bool notif = esp_timer_get_time() < notif_until_us_;
    if (!alert_active_ && !notif) {
        switch (state) {
            case kDeviceStateIdle:
                face = Face::kDiam;
                break;
            case kDeviceStateConnecting:
            case kDeviceStateListening:
                face = (mood_ == Mood::kMikir) ? Face::kMikir : Face::kDengerin;
                break;
            case kDeviceStateSpeaking:
            case kDeviceStateNotifying:
                face = Face::kNgomong;
                break;
            default:
                break;  // starting, setelan WiFi, aktivasi, upgrade, error -> UI bawaan
        }
    }

    if (face != face_) {
        ApplyFace(face);
    } else {
        ApplyVisibility();  // mood bisa berubah di tengah ngomong (netral <-> senyum)
    }
}

void DexterDisplay::ApplyFace(Face face) {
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
    ApplyVisibility();
    OnFrame();  // gambar posisi awal sekarang, jangan tunggu frame berikutnya
}

void DexterDisplay::ApplyVisibility() {
    Show(root_, face_ != Face::kText);
    Show(idle_grp_, face_ == Face::kDiam);
    bool smile = face_ == Face::kNgomong && mood_ == Mood::kSenyum;
    bool eyes = face_ == Face::kDengerin || face_ == Face::kMikir ||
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
    uint32_t now = lv_tick_get();

    AnimasiVolume(now);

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
            if (mood_ == Mood::kSenyum) {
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
        default:
            break;  // diam: cuma animasi jam di atas; layar teknis: tidak ada animasi
    }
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
