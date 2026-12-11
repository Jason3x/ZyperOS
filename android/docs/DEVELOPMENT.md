# ZyperOS Installer (Android) — developer notes

**EN** — Install ZyperOS on a handheld from Android, with the same steps as ZyperOS Installer for Windows / macOS / Linux.
**FR** — Installe ZyperOS sur une console depuis Android, avec les mêmes étapes que ZyperOS Installer sur Windows / macOS / Linux.

The UI follows the phone's language (English by default, French when the phone is in French).
L'interface suit la langue du téléphone (anglais par défaut, français si le téléphone est en français).

## Flow / Parcours

| Step | EN | FR |
|---|---|---|
| 1 | Handheld: GKD Pixel 2, TrimUI Brick, R36S, TrimUI Smart Pro | Console |
| 2 | **Erase and install** / **Update card** / **Image file** | **Effacer et installer** / **Mettre à jour la carte** / **Fichier image** |
| 3 | Image: download the latest stable release (SHA-256 checked) or pick a file; `.img.xz` / `.img.gz` are decompressed | Image : télécharge la dernière release stable (SHA-256 vérifié) ou fichier local |
| 4 | Write to the card through the USB (OTG) reader — EtchDroid engine | Écriture sur la carte via lecteur USB OTG — moteur EtchDroid |

Second tab **After flashing / Après le flashage**: usable at any time, right after flashing or later.
R36S board/panel (`overlays/panel-*.dtbo`, `zy_panel=` / `zy_dtb=` in `r36s-boot.txt`, backup `r36s-boot.txt.zyper.bak`)
and the Brick / Smart Pro closed files.

## Limits on Android / Limites sur Android

- **Update card** (experimental): same method as the desktop installer — a *partial raw write* of the card image,
  from the bootloader (32 KB on the Pixel 2 / R36S, 128 KB on the Brick / Smart Pro) to the end of the root partition,
  keeping the partition table, the games and the saves. Before writing anything the app checks that the card's
  partitions are exactly where the image's are (`UpdatePlanner.java`, a port of the installer's `plan_update`, tested
  on the headers of the four real v1.1.1 images) and that the boot partition's label matches the handheld
  (`PX2BOOT`, `BRICKBOOT`, `SMARTBOOT`, `R36SBOOT`; the Pixel 2 and the R36S share one layout). Otherwise nothing is
  written. The written range is read back and compared. The update rewrites the boot partition too, so afterwards
  re-apply the R36S board / add the Brick's closed files from the *After flashing* tab. The `*-update.zpk` /
  `*-system.zpk` packs in the release are another thing: the handheld's own *System Update* packages.
- **TrimUI Brick / Smart Pro**: after flashing, use the *After flashing* tab to add the closed GPU/Wi-Fi files.
  The names, SHA-256 sums and URLs are those of plastron's `board/brick/closed-files.txt` (the Smart Pro runs the
  Brick's system), **embedded in the app** (`assets/closed-files.txt`) like the desktop installer does. The app reads
  the latest release's `ZyperOS-<device>-system.txt` only to know which of them that release needs and their sizes;
  a file the embedded list does not know makes it stop ("update the app"). Each file is checked before anything is
  written, then goes to `closed/` on the boot partition, named `<16 hex digits of its SHA-256>-<name>` (the image
  links to `/boot/closed/<name>` and checks the card against its own list at every start).
- **R36S**: the *Board* list (from the desktop installer's `r36s.rs`) sets `zy_panel=`; the panel is written after
  flashing, on the mounted FAT partition, instead of inside the image.
- The desktop installer's *Systems* and *Extras* steps are not implemented.
- A USB card reader is required; the phone's own SD slot is not accessible.

## Code base

Fork of [EtchDroid](https://github.com/EtchDroid/EtchDroid) (GPL-3.0, package `eu.depau.etchdroid` kept as `namespace`);
`applicationId` is `io.github.jason3x.zyperflasher`. **The project is GPL-3.0** (see `LICENSE`). `assets/closed-files.txt` is copied from the ZyperOS repository (also GPL-3.0).

Added in `app/src/main/java/io/github/jason3x/zyperflasher/`:

| File | Role |
|---|---|
| `Handheld.kt` | Consoles and the three install actions |
| `ZyperConfig.kt` | Releases repo, checksum asset name, `r36s-boot.txt` keys |
| `ImageRepository.kt` | GitHub API, download, SHA-256, xz/gz decompression |
| `BootPatcher.kt` | FAT access through SAF: `zy_panel` / `zy_dtb`, optional profiles (`assets/patch_profiles.json`) |
| `R36sBoards.kt` | R36S board → panel table |
| `ClosedFiles.kt` | Brick / Smart Pro closed files → `closed/` |
| `UpdatePlanner.java`, `UpdateRegistry.kt` | Update card: layout/label checks, hand-off to EtchDroid's `WorkerService` (ranged write + verify) |
| `ZyperViewModel.kt`, `ZyperHomeActivity.kt` | Compose UI |

Strings: `res/values/zyper_strings.xml` (EN) and `res/values-fr/zyper_strings.xml` (FR).

## Build

Android Studio (AGP 9.1.0), then `./gradlew assembleFossDebug` — the APK is copied to `app/build/outputs/zyper/fossDebug/ZyperOSInstaller.apk` (the standard output stays `app/build/outputs/apk/foss/debug/ZyperOSInstaller-foss-debug.apk`).

## Releasing

1. Bump `versionCode` and `versionName` in `app/build.gradle.kts`.
2. Android Studio: **Build > Generate Signed App Bundle / APK > APK**, variant `fossRelease`, with your own keystore
   (keep it safe: an app can only be updated by an APK signed with the same key).
3. Rename the signed APK to `ZyperOSInstaller.apk`.
4. GitHub: **Releases > Draft a new release**, tag `v<versionName>`, attach `ZyperOSInstaller.apk`, publish.


## Automatic build (GitHub Actions)

`.github/workflows/build.yml` builds the APK straight from the repository:

- every push or pull request: the APK is in the run's *Artifacts*;
- pushing a tag (`git tag v1.0.0 && git push origin v1.0.0`): the APK `ZyperOSInstaller.apk` and its SHA-256 are attached to a GitHub release.

Optional, to keep the same signing key for every version (so updates install over the previous one):

```bash
keytool -genkeypair -keystore debug.keystore -storepass android -keypass android \
  -alias androiddebugkey -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=ZyperOS Installer"
base64 -w0 debug.keystore   # paste into the repository secret DEBUG_KEYSTORE_BASE64
```

Never commit the keystore.
