<p align="center">
  <img src="res/ssmatic.ico" width="72" alt="SSMatic">
</p>

<h1 align="center">SSMatic</h1>

<p align="center">
  Windows için ultra hafif bölge ekran görüntüsü aracı.<br>
  Tuşa bas → alanı seç → görüntü panoda.
</p>

<p align="center">
  <b>~48 KB</b> exe · boşta <b>~1 MB</b> RAM · C runtime yok · kurulum yok · bağımlılık yok
</p>

---

[English below](#english)

## Özellikler

- **Tek kısayol**: varsayılan `PrintScreen`, küçük **Ayarlar** penceresinden istediğin kombinasyonla değiştirilebilir.
- **Farklı Kaydet kısayolu** (isteğe bağlı): kopyaladıktan sonra `Ctrl+PrintScreen` ile Windows'un Farklı Kaydet
  penceresi açılır; PNG, JPEG veya BMP olarak kaydedersin. Kısayol değiştirilebilir ya da tamamen kapatılabilir.
- **Bölge seçimi**: ekran donar, sürükleyerek alanı seç, bırakınca görüntü **panoya** kopyalanır.
- **Çoklu monitör** ve **yüksek DPI** (Per-Monitor V2) desteği, piksel piksel doğru yakalama.
- Seçim sırasında canlı **genişlik × yükseklik** göstergesi.
- `Enter` → imlecin bulunduğu monitörün tamamını kopyalar.
- Sistem tepsisi simgesi: sol tık = ekran görüntüsü, sağ tık = menü (Ayarlar / Windows ile başlat / Çıkış).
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
| Tepsi simgesine sol tık  | Ekran görüntüsü al                      |
| `Ctrl+PrintScreen`       | Panodaki görüntüyü farklı kaydet (değiştirilebilir) |

### Dosyaya kaydetme

Görüntü panoya kopyalandıktan sonra `Ctrl+PrintScreen`'e bas (veya tepsi menüsü → **Farklı kaydet…**).
Panodaki görüntü kaydedilir; araya başka bir şey kopyaladıysan kaydedilecek görüntü kalmaz.
Pencere ayrı ve kısa ömürlü bir süreçte açılır, bu yüzden boştaki bellek kullanımı değişmez.

### Kısayolları değiştirme

Tepsi simgesine sağ tıkla → **Ayarlar…**. Kutuya tıkla, yeni tuş kombinasyonuna bas, **Tamam**.
Seçimin kaydedilir (`HKCU\Software\SSMatic`) ve bir sonraki açılışta da geçerli olur.
**Varsayılan** düğmesi ilk kısayola geri döner. Farklı kaydetme kısayolunu istemiyorsan kutusunun işaretini kaldır. Kısayol başka bir programda kullanılıyorsa pencere bunu söyler.

<p align="center"><img src="docs/settings.png" width="412" alt="Ayarlar penceresi"></p>

Desteklenen değiştiriciler: `Ctrl`, `Alt`, `Shift`, `Win`.
Tuşlar: `A`–`Z`, `0`–`9`, `F1`–`F24`, `PrintScreen`, `Pause`, `ScrollLock`, `Insert`, `Delete`,
`Home`, `End`, `PageUp`, `PageDown`, `Space`, `Tab`, ok tuşları.
Harf/rakam gibi yazı yazarken kullanılan tuşlar en az bir değiştiriciyle birlikte seçilmelidir.

Kısayolu tek seferlik komut satırından da verebilirsin (kayıtlı ayarı geçersiz kılar):

```
ssmatic.exe ctrl+shift+s
```

> **PrintScreen çalışmıyorsa:** Windows 11'de PrintScreen tuşu varsayılan olarak Ekran Alıntısı Aracı'nı açar.
> *Ayarlar → Erişilebilirlik → Klavye → "Ekran alıntısını açmak için Print Screen tuşunu kullan"*
> seçeneğini kapat ya da farklı bir kısayol kullan. OneDrive / Lightshot / ShareX gibi araçlar da bu tuşu tutuyor olabilir.

## Neden bu kadar hafif?

- Saf **Win32 C**; C runtime (CRT) bile bağlanmıyor. Yalnızca Windows'un kendi DLL'leri kullanılıyor
  (`kernel32`, `user32`, `gdi32`, `shell32`, `advapi32`; yalnızca dosyaya kaydederken `comdlg32` ve `gdiplus`).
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

- ~48 KB executable, ~1 MB RAM while idle, no C runtime, no installer, no dependencies.
- Default hotkey `PrintScreen`; change it in the tiny **Settings** window (tray icon → right click),
  or pass one as an argument, e.g. `ssmatic.exe ctrl+shift+s`.
- Optional second hotkey (`Ctrl+PrintScreen`, changeable, can be turned off) opens the Windows *Save As* dialog
  for the copied image: PNG, JPEG or BMP.
- Multi-monitor and Per-Monitor-V2 high-DPI aware; live size indicator while selecting.
- `Enter` copies the whole monitor under the cursor, `Esc` / right click cancels.
- Tray icon: left click to capture, right click for *Start with Windows* and *Exit*.
- Single instance: launching the exe again triggers a capture in the running instance.

Build with MinGW-w64: run `build.bat`.

## License

[MIT](LICENSE) © 2026 yus0zk1
