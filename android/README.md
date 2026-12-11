# ZyperOS Installer — Android

![Platform](https://img.shields.io/badge/Platform-Android-green)
![Handhelds](https://img.shields.io/badge/Handhelds-R36S%20%7C%20Pixel%202%20%7C%20Brick%20%7C%20Smart%20Pro-blue)
![Writer](https://img.shields.io/badge/USB%20writer-EtchDroid-orange)
![License](https://img.shields.io/badge/License-GPL--3.0-lightgrey)

Install or update ZyperOS on your handheld's SD card straight from your phone, with the same steps as ZyperOS Installer on Windows, macOS and Linux.
No computer needed — just a USB card reader.

[🇫🇷 Version française](README.fr.md)

---

## ✨ Features

- 🎮 **Four handhelds** — GKD Pixel 2, R36S, TrimUI Brick and TrimUI Smart Pro
- ⬇️ **Latest release, checked** — the image comes from GitHub, is unpacked while it downloads and its SHA-256 is verified in the same pass
- 💾 **Erase and install** — writes the whole image over USB (OTG), no root
- 🔄 **Update card** — rewrites only the system part and keeps your games, music and saves *(experimental)*
- 🛡️ **Checks the card first** — wrong partitions or wrong handheld? Nothing is written
- 📂 **Image file** — write your own image, a test card for example (`.img` `.img.xz` `.img.gz`)
- 🖥️ **R36S board and screen** — pick your board before flashing: the setting is written into the image itself, so the card never has to be mounted. You can still change it later without flashing again
- ✅ **Optional card check** — read the card back after writing to catch a faulty card or reader (on by default, can be switched off)
- 👆 **Few taps** — *Download and write to the card* does it all in one go
- 📦 **Compressed image written on the fly** — the `.xz` is checked then unpacked while writing, so the phone never stores the full 1 GB image
- 🔌 **Reader kept after writing** — the phone does not mount the card again, so you can pull it out safely
- 🧩 **Brick and Smart Pro closed files** — GPU and Wi-Fi files fetched from where they are published, checked one by one and written into the image before flashing, so nothing to do afterwards
- 🧹 **Self-cleaning cache** — the decompressed image is deleted after a successful flash (and leftovers older than 12 h at launch)
- 🌍 **16 languages** — follows your phone's language

---

## 🚀 Installation

1. Download **`ZyperOSInstaller.apk`** and open it on your phone (allow installs from unknown sources)
2. Plug a USB card reader with your SD card into the phone
3. Open **ZyperOS Installer**, pick your handheld and what you want to do

That's it. Write, put the card in your handheld, enjoy.

Needs Android 6.0 or newer. The phone's own SD slot can't be used: it has to be a USB reader.

---

## 📋 Menu

| Entry | What it does |
|-------|--------------|
| **Handheld** | GKD Pixel 2, TrimUI Brick, R36S or TrimUI Smart Pro |
| **Erase and install** | Erases the card and installs the latest ZyperOS |
| **Update card** | Rewrites the system part, keeps your games, music and saves |
| **Image file** | Writes an image you already have |
| **After flashing → R36S board** | Sets the screen for your board, any time |
| **After flashing → Closed files** | Fallback only: the files are already in the image for a new install or an update |

---

## 📂 What gets written

| Action | What it touches |
|--------|-----------------|
| **Erase and install** | The whole card |
| **Update card** | Bootloader, boot partition and root partition — about the first 600 MB. Games, music, saves and the partition table are left alone |
| **After flashing** | A few files on the boot partition: `r36s-boot.txt` for the screen, the `closed/` folder for the Brick and Smart Pro |

After an update, the boot partition is back to the image's defaults: set your R36S board again, or add the closed files again.

---

## ☁️ Repository content

| Path | Contents |
|------|----------|
| `app/src/main/java/io/github/jason3x/zyperflasher/` | ZyperOS Installer code (home screen, image download, update planner, boot patcher) |
| `app/src/main/java/eu/depau/etchdroid/` | EtchDroid USB writing engine, lightly modified |
| `app/src/main/assets/closed-files.txt` | Pinned list of the Brick and Smart Pro closed files |
| `app/src/main/res/values-*/zyper_strings.xml` | Translations (16 languages) |
| `docs/` | Development notes and how to publish a release |

---

## 💡 Tips

**Black screen on the R36S?** Open the *After flashing* tab and pick your board (the name printed under the back cover). Still black? Try the panels in this order: `0`, `4v22`, `2`, `3`, `1`.

**Update card refused?** The app compares the card's partitions and its boot name with the image first. If they differ it writes nothing — run **Erase and install** instead.

**Brick or Smart Pro with no graphics or no Wi-Fi?** They are normally included in the image automatically; if that step failed, add them from *After flashing*.

**The boot partition doesn't show up?** Re-plug the reader after flashing so Android mounts it, then choose its root.

---

## 🔧 Build

```bash
./gradlew assembleFossDebug
```

The APK is copied to `app/build/outputs/zyper/fossDebug/ZyperOSInstaller.apk`. More in [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

---

## 🌍 Languages

The app follows your **system language** automatically. Supported: 🇬🇧 English · 🇫🇷 Français · 🇩🇪 Deutsch · 🇪🇸 Español · 🇮🇹 Italiano · 🇵🇹 Português · 🇳🇱 Nederlands · 🇵🇱 Polski · 🇷🇺 Русский · 🇺🇦 Українська · 🇹🇷 Türkçe · 🇯🇵 日本語 · 🇰🇷 한국어 · 🇨🇳 简体中文 · 🇹🇼 繁體中文 · 🇸🇦 العربية

Any other language falls back to English. Translations other than English and French were written with AI help: corrections are welcome. To add a language, copy `app/src/main/res/values-fr/zyper_strings.xml` to `values-xx/` and translate it.

---

## 📜 Licenses

ZyperOS Installer is free software released under the **[GPL-3.0](LICENSE)**.

| Component | License | Notes |
|-----------|---------|-------|
| ZyperOS Installer (this app) | GPL-3.0 | Derived from EtchDroid, so it must stay GPL-3.0 |
| [EtchDroid](https://github.com/EtchDroid/EtchDroid) | GPL-3.0 | USB writing engine, © Depau and contributors |
| [ZyperOS](https://github.com/tarikbc/ZyperOS) | GPL-3.0 | `assets/closed-files.txt` is copied from its `plastron` folder |
| [libaums](https://github.com/magnusja/libaums) | Apache-2.0 | USB mass storage access |
| [XZ for Java](https://tukaani.org/xz/java.html) | 0BSD / public domain | `.img.xz` decompression |
| Jetpack Compose, Material 3, AndroidX | Apache-2.0 | UI |
| Closed GPU and Wi-Fi files (Brick, Smart Pro) | Proprietary | **Not redistributed.** The app downloads them from their publishers (Creality Sonic Pad SDK, Knulli); their own licenses apply |

> The ZyperOS logo and name belong to the ZyperOS project. The app icon is used here to identify the tool it installs.

---

## 🙏 Thanks

- [tarikbc](https://github.com/tarikbc) for ZyperOS and its installer
- [EtchDroid](https://github.com/EtchDroid/EtchDroid) for the USB writing engine this app is built on
- [Claude](https://claude.ai) by Anthropic for the help writing the code and this page

---

## ☕ Support the project

[![Ko-fi](https://img.shields.io/badge/☕_Buy_me_a_coffee-jason3x-red?style=for-the-badge)](https://ko-fi.com/jason3x)
