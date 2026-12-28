// Hitungan baterai Dexter (proyek Speaker AI ESP32, Raihan, 28 Des 2026).
//
// Tugasnya satu: dari tegangan baterai yang naik-turun (bass bikin tegangan ngedrop sesaat) jadi angka persen yang
// tenang, plus kabar penting: charger dicolok/dicabut, tinggal 20%, tinggal 10%, habis.
// File ini cuma bergantung ke std (tanpa ESP-IDF & LVGL), jadi bisa diuji di PC. Yang baca pin aslinya: dexter_daya.cc.
#pragma once

enum class KabarBaterai { kBiasa, kDicolok, kDicabut, kTinggal20, kTinggal10, kHabis };

class Baterai {
public:
    // Dipanggil tiap 1 detik. mv = tegangan baterai (milivolt), dicas = charger USB lagi nyolok.
    KabarBaterai Baca(int mv, bool dicas);

    int Persen() const { return persen_; }   // 1-100, 0 = belum ada angka yang bisa dipercaya
    int Milivolt() const { return halus_; }  // tegangan yang sudah dihaluskan
    bool Dicas() const { return dicas_; }

    // Tegangan -> persen (kira-kira, 18650 umum dengan beban ringan). Tabelnya ada di dexter_baterai.cc.
    static int PersenDari(int mv);

private:
    static constexpr int kJendela = 30;  // 30 bacaan terakhir = 30 detik

    void Kosongkan();
    int RataAtas() const;                // rata-rata separuh bacaan tertinggi
    void GerakPelan(int taksiran);

    int isi_[kJendela] = {};
    int jumlah_ = 0;
    int tulis_ = 0;
    int ngawur_ = 0;                     // bacaan tidak masuk akal berturut-turut
    int halus_ = 0;
    int persen_ = 0;
    int detik_ = 0;
    bool dicas_ = false;
    bool pernah_ = false;                // status charger sudah pernah dibaca
    bool sudah20_ = false;
    bool sudah10_ = false;
};
