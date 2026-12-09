<p align="center">
  <img src="res/ssmatic.ico" width="72" alt="SSMatic">
</p>

<h1 align="center">SSMatic</h1>

<p align="center">
  Windows için ultra hafif bölge ekran görüntüsü aracı.<br>
  Tuşa bas → alanı seç → görüntü panoda.
</p>

<p align="center">
  <b>~36 KB</b> exe · boşta <b>~1 MB</b> RAM · C runtime yok · kurulum yok · bağımlılık yok
</p>

---

[English below](#english)

## Özellikler

- **Tek kısayol**: varsayılan `PrintScreen`, istediğin kombinasyonla değiştirilebilir.
- **Bölge seçimi**: ekran donar, sürükleyerek alanı seç, bırakınca görüntü **panoya** kopyalanır.
- **Çoklu monitör** ve **yüksek DPI** (Per-Monitor V2) desteği, piksel piksel doğru yakalama.
- Seçim sırasında canlı **genişlik × yükseklik** göstergesi.
- `Enter` → imlecin bulunduğu monitörün tamamını kopyalar.
- Sistem tepsisi simgesi: sol tık = ekran görüntüsü, sağ tık = menü (Windows ile başlat / Çıkış).
- Tek örnek çalışır; exe'yi tekrar çalıştırmak çalışan örnekte yakalamayı başlatır
  (masaüstü kısayoluna veya fare tuşuna atamak için ideal).
- Türkçe / İngilizce arayüz (sistem diline göre otomatik).

## Kullanım

1. [Releases](../../releases) sayfasından `ssmatic.exe`'yi indir ve çalıştır.
2. `PrintScreen`'e bas, sol tıkla sürükle, bırak. Görüntü panoda — istediğin yere `Ctrl+V`.

| Tuş / Fare               | İşlev                                   |
|--------------------------|-----------------------------------------|
| Sol tık + sürükle        | Alanı seç ve panoya kopyala             |
| `Enter`                  | İmlecin olduğu monitörün tamamını kopyala |
| Sağ tık                  | Seçimi iptal et (ikinci sağ tık: çık)   |
| `Esc`                    | Vazgeç                                  |

### Farklı kısayol

Kısayolu komut satırı argümanı olarak ver:

```
ssmatic.exe ctrl+shift+s
ssmatic.exe alt+f1
ssmatic.exe win+shift+a
```

Desteklenen değiştiriciler: `ctrl`, `alt`, `shift`, `win`.
Tuşlar: `A`–`Z`, `0`–`9`, `F1`–`F24`, `PrintScreen`, `Pause`, `ScrollLock`, `Insert`, `Delete`,
`Home`, `End`, `PageUp`, `PageDown`, `Space`, `Tab`, ok tuşları.

Tepsi menüsündeki **Windows ile başlat** seçeneği, seçtiğin kısayolu da kaydeder.

> **PrintScreen çalışmıyorsa:** Windows 11'de PrintScreen tuşu varsayılan olarak Ekran Alıntısı Aracı'nı açar.
> *Ayarlar → Erişilebilirlik → Klavye → "Ekran alıntısını açmak için Print Screen tuşunu kullan"*
> seçeneğini kapat ya da farklı bir kısayol kullan. OneDrive / Lightshot / ShareX gibi araçlar da bu tuşu tutuyor olabilir.

## Neden bu kadar hafif?

- Saf **Win32 C**; C runtime (CRT) bile bağlanmıyor. Yalnızca Windows'un kendi DLL'leri kullanılıyor
  (`kernel32`, `user32`, `gdi32`, `shell32`, `advapi32`).
- Boşta tek yaptığı şey `RegisterHotKey` ile kısayolu beklemek — sıfır CPU, hook yok, polling yok.
- Ekran yalnızca kısayola basıldığında yakalanır; iş bitince tüm tamponlar serbest bırakılır ve
  çalışma kümesi sisteme geri verilir.
- Seçim sırasında sadece değişen bölge yeniden çizilir.

## Derleme

[MinGW-w64](https://www.mingw-w64.org/) GCC (`gcc` ve `windres` PATH'te olmalı):

```
build.bat
```

Çıktı: `build\ssmatic.exe`. İkonu yeniden üretmek için: `powershell -ExecutionPolicy Bypass -File res\make_icon.ps1`

---

## English

**SSMatic** is a tiny region-screenshot tool for Windows: press the hotkey, drag a rectangle,
and the image is on your clipboard.

- ~36 KB executable, ~1 MB RAM while idle, no C runtime, no installer, no dependencies.
- Default hotkey `PrintScreen`; pass another one as an argument, e.g. `ssmatic.exe ctrl+shift+s`.
- Multi-monitor and Per-Monitor-V2 high-DPI aware; live size indicator while selecting.
- `Enter` copies the whole monitor under the cursor, `Esc` / right click cancels.
- Tray icon: left click to capture, right click for *Start with Windows* and *Exit*.
- Single instance: launching the exe again triggers a capture in the running instance.

Build with MinGW-w64: run `build.bat`.

## License

[MIT](LICENSE) © 2026 yusozki
