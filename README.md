# RoknarFX

**RoknarFX**, C++ ve JUCE 8 ile geliştirilmiş, gerçek zamanlı yapay zeka gürültü temizleme (**RNNoise**), Noise Gate, 3-Bant EQ, Compressor, Stereo Echo ve Reverb efektlerine sahip modern bir sanal ses mikseridir.

## Özellikler
- **4 Giriş Kanalı (`IN 1`, `IN 2`, `VIRT 1`, `VIRT 2`) & 4 Çıkış Veriyolu (`A1`, `A2`, `B1`, `B2`):** Eşzamanlı WASAPI Shared cihaz yönetimi ve kilitsiz (lock-free) yönlendirme matrisi.
- **RNNoise + Noise Gate (`GATE`):** Konuşurken bile fan, klavye ve dip tıslamayı yapay zeka ile temizler; sessiz anlarda 90 Hz sidechain HPF + Hold özellikli gate ile sesi sıfırlar.
- **3-Bant EQ (`EQ`):** Low Shelf (120 Hz), Mid Peak (1 kHz) ve High Shelf (6 kHz).
- **Compressor (`COMP`):** Threshold, Ratio ve Makeup Gain kontrolleri.
- **Stereo Echo (`ECHO`) & Reverb (`REVERB`):** Gerçek zamanlı yankı ve oda/salon efekti.
- **Profil Yönetimi & Sistem Tepsisi:** JSON tabanlı profil kaydetme/yükleme (`%APPDATA%\RoknarFX\profiles\`) ve sistem tepsisine küçültme.

## Kurulum ve Discord / OBS Bağlantısı
1. En güncel `RoknarFX-Setup-vX.X.X.exe` kurulum dosyasını **Releases** sayfasından indirip kurun.
2. Ses yönlendirmesi için ücretsiz **[VB-Audio Virtual Cable](https://vb-audio.com/Cable/)** sürücüsünü kurun (kurulum sonrası bilgisayarı yeniden başlatın).
3. RoknarFX içinde:
   - `IN 1` → Fiziksel mikrofonunuzu seçin, altındaki **`B1`** butonunu aktif edin.
   - `B1 (VIRT)` → **`CABLE Input (VB-Audio Virtual Cable)`** seçin.
4. Discord / OBS içinde:
   - Giriş Aygıtı (Mikrofon) olarak **`CABLE Output (VB-Audio Virtual Cable)`** seçin.
   - Discord'daki Krisp / Gürültü Azaltma ayarını kapatmanız önerilir.

## Kaynak Koddan Derleme (Windows)
Gereksinimler: CMake 3.22+, Visual Studio 2022/2026 (MSVC C++17), Ninja (opsiyonel).

```powershell
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j 8
```

## Lisans
Bu proje **GNU General Public License v3.0 (GPLv3)** altında lisanslanmıştır. Detaylar için [LICENSE](LICENSE) dosyasına bakın.
- [JUCE 8](https://juce.com/) (GPLv3)
- [RNNoise](https://gitlab.xiph.org/xiph/rnnoise) (BSD-3-Clause)
