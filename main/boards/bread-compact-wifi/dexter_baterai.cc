// Hitungan baterai Dexter — lihat dexter_baterai.h.

#include "dexter_baterai.h"

#include <algorithm>
#include <functional>

namespace {

// Tegangan baterai saat dipakai (beban ringan) -> persen. Ini kurva umum 18650, bukan hasil ukur baterai Raihan:
// kalau nanti sudah pernah ngetes dari penuh sampai mati, angka di sini yang disesuaikan.
struct Titik {
    int mv;
    int persen;
};
constexpr Titik kKurva[] = {
    {4120, 100}, {4030, 90}, {3940, 80}, {3860, 70}, {3790, 60}, {3730, 50},
    {3680, 40},  {3630, 30}, {3560, 20}, {3450, 10}, {3300, 0},
};

constexpr int kMasukAkalMin = 2500;   // di luar 2,5-4,5 V: kabel lepas / salah baca, bukan baterai
constexpr int kMasukAkalMaks = 4500;
constexpr int kNgawurMaks = 10;       // 10 detik ngawur terus -> angka persen disembunyikan
constexpr int kBacaanMinimal = 3;     // jangan percaya sebelum ada 3 bacaan
constexpr int kNaikPasDicasMv = 100;  // charger mendorong tegangan +-0,1 V di atas isi aslinya
constexpr int kHabisMv = 3300;        // rata-rata 30 detik segini = mati (batas aman 18650, lihat teknis.md)
constexpr int kHabisCepatMv = 3100;   // segini tidak usah nunggu 30 detik
constexpr int kDetikPerPersen = 5;    // angka bergerak paling cepat 1% tiap 5 detik
constexpr int kBalikArah = 8;         // naik saat dipakai / turun saat dicas cuma kalau bedanya sejauh ini

}  // namespace

int Baterai::PersenDari(int mv) {
    constexpr int n = sizeof(kKurva) / sizeof(kKurva[0]);
    if (mv >= kKurva[0].mv) {
        return 100;
    }
    for (int i = 1; i < n; i++) {
        if (mv >= kKurva[i].mv) {
            const Titik& atas = kKurva[i - 1];
            const Titik& bawah = kKurva[i];
            return bawah.persen + (mv - bawah.mv) * (atas.persen - bawah.persen) / (atas.mv - bawah.mv);
        }
    }
    return 0;
}

void Baterai::Kosongkan() {
    jumlah_ = 0;
    tulis_ = 0;
    detik_ = 0;
}

int Baterai::RataAtas() const {
    // Bass bikin tegangan turun sesaat, tidak pernah naik. Jadi separuh bacaan tertinggi paling dekat ke isi aslinya.
    int urut[kJendela];
    std::copy(isi_, isi_ + jumlah_, urut);
    std::sort(urut, urut + jumlah_, std::greater<int>());
    int n = (jumlah_ + 1) / 2;
    int total = 0;
    for (int i = 0; i < n; i++) {
        total += urut[i];
    }
    return total / n;
}

void Baterai::GerakPelan(int taksiran) {
    taksiran = std::clamp(taksiran, 1, 100);  // 0 dipakai untuk "belum ada angka"
    if (persen_ == 0) {
        persen_ = taksiran;  // angka pertama (baru nyala, atau charger baru dicolok/dicabut)
        return;
    }
    if (++detik_ < kDetikPerPersen) {
        return;
    }
    detik_ = 0;
    int beda = taksiran - persen_;
    bool searah = dicas_ ? beda > 0 : beda < 0;
    if (searah || beda >= kBalikArah || beda <= -kBalikArah) {
        persen_ += beda > 0 ? 1 : -1;
    }
}

KabarBaterai Baterai::Baca(int mv, bool dicas) {
    if (mv < kMasukAkalMin || mv > kMasukAkalMaks) {
        if (++ngawur_ >= kNgawurMaks) {
            Kosongkan();
            persen_ = 0;
            halus_ = 0;
        }
        return KabarBaterai::kBiasa;
    }
    ngawur_ = 0;

    KabarBaterai kabar = KabarBaterai::kBiasa;
    if (!pernah_ || dicas != dicas_) {
        if (pernah_) {
            kabar = dicas ? KabarBaterai::kDicolok : KabarBaterai::kDicabut;
        }
        pernah_ = true;
        dicas_ = dicas;
        Kosongkan();  // tegangan loncat +-0,1 V: mulai hitung dari awal
    }

    isi_[tulis_] = mv;
    tulis_ = (tulis_ + 1) % kJendela;
    jumlah_ = std::min(jumlah_ + 1, kJendela);
    if (jumlah_ < kBacaanMinimal) {
        return kabar;
    }
    if (jumlah_ == kBacaanMinimal) {
        persen_ = 0;  // bacaan baru sudah cukup: angka langsung ke taksiran, tidak merayap dari angka lama
    }
    halus_ = RataAtas();
    GerakPelan(PersenDari(halus_ - (dicas_ ? kNaikPasDicasMv : 0)));

    if (dicas_) {
        sudah20_ = false;  // habis dicas, peringatan boleh muncul lagi
        sudah10_ = false;
        return kabar;
    }
    if ((jumlah_ == kJendela && halus_ <= kHabisMv) || halus_ <= kHabisCepatMv) {
        return KabarBaterai::kHabis;
    }
    if (persen_ <= 10 && !sudah10_) {
        sudah10_ = true;
        sudah20_ = true;
        return KabarBaterai::kTinggal10;
    }
    if (persen_ <= 20 && !sudah20_) {
        sudah20_ = true;
        return KabarBaterai::kTinggal20;
    }
    return kabar;
}
