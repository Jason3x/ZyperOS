# ZyperOS Installer — Android

![Plateforme](https://img.shields.io/badge/Plateforme-Android-green)
![Consoles](https://img.shields.io/badge/Consoles-R36S%20%7C%20Pixel%202%20%7C%20Brick%20%7C%20Smart%20Pro-blue)
![Écriture](https://img.shields.io/badge/%C3%89criture%20USB-EtchDroid-orange)
![Licence](https://img.shields.io/badge/Licence-GPL--3.0-lightgrey)

Installez ou mettez à jour ZyperOS sur la carte SD de votre console directement depuis votre téléphone, avec les mêmes étapes que ZyperOS Installer sur Windows, macOS et Linux.
Pas besoin d'ordinateur — juste un lecteur de carte USB.

[🇬🇧 English version](README.md)

---

## ✨ Fonctionnalités

- 🎮 **Quatre consoles** — GKD Pixel 2, R36S, TrimUI Brick et TrimUI Smart Pro
- ⬇️ **Dernière version, vérifiée** — l'image vient de GitHub et son SHA-256 est contrôlé
- 📦 **Image décompressée à la volée** — le `.xz` est décompressé pendant l'écriture : le téléphone ne stocke jamais l'image complète de plus de 1 Go
- 🔌 **Lecteur gardé après l'écriture** — le téléphone ne remonte pas la carte, vous pouvez la retirer sans risque
- 💾 **Effacer et installer** — écrit toute l'image en USB (OTG), sans root
- 🔄 **Mettre à jour la carte** — réécrit seulement la partie système et conserve vos jeux, votre musique et vos sauvegardes *(expérimental)*
- 🛡️ **Contrôle de la carte avant d'écrire** — mauvaises partitions ou mauvaise console ? Rien n'est écrit
- 📂 **Fichier image** — écrivez votre propre image, une carte de test par exemple (`.img` `.img.xz` `.img.gz`)
- 🖥️ **Carte mère et écran de la R36S** — choisissez votre carte mère avant le flash : le réglage est écrit dans l'image elle-même, la carte n'a donc jamais à être montée. Vous pouvez le modifier ensuite sans reflasher
- ✅ **Vérification de la carte en option** — relecture après l'écriture pour repérer une carte ou un lecteur défaillant (activée par défaut, désactivable)
- 👆 **Peu d'appuis** — *Télécharger et écrire sur la carte* fait tout d'un coup
- 🧩 **Fichiers propriétaires du Brick et du Smart Pro** — fichiers GPU et Wi-Fi récupérés là où ils sont publiés, vérifiés un par un
- 🧹 **Cache auto-nettoyé** — l'image décompressée est supprimée après un flash réussi (et les restes de plus de 12 h au lancement)
- 🌍 **16 langues** — suit la langue du téléphone

---

## 🚀 Installation

1. Téléchargez **`ZyperOSInstaller.apk`** et ouvrez-le sur votre téléphone (autorisez les sources inconnues)
2. Branchez un lecteur de carte USB avec votre carte SD sur le téléphone
3. Ouvrez **ZyperOS Installer**, choisissez votre console et ce que vous voulez faire

Voilà. Écrivez, mettez la carte dans la console, profitez.

Nécessite Android 6.0 ou plus récent. Le slot SD du téléphone n'est pas utilisable : il faut un lecteur USB.

---

## 📋 Menu

| Entrée | Ce qu'elle fait |
|--------|-----------------|
| **Console** | GKD Pixel 2, TrimUI Brick, R36S ou TrimUI Smart Pro |
| **Effacer et installer** | Efface la carte et installe la dernière version de ZyperOS |
| **Mettre à jour la carte** | Réécrit la partie système, conserve jeux, musique et sauvegardes |
| **Fichier image** | Écrit une image que vous avez déjà |
| **Après le flashage → Carte mère R36S** | Règle l'écran pour votre carte mère, à tout moment |
| **Après le flashage → Fichiers propriétaires** | Ajoute les fichiers GPU et Wi-Fi du Brick et du Smart Pro |

---

## 📂 Ce qui est écrit

| Action | Ce qu'elle touche |
|--------|-------------------|
| **Effacer et installer** | Toute la carte |
| **Mettre à jour la carte** | Bootloader, partition de démarrage et partition racine — environ les 600 premiers Mo. Jeux, musique, sauvegardes et table de partitions ne sont pas touchés |
| **Après le flashage** (secours : les fichiers fermés et l'écran R36S sont déjà écrits dans l'image avant le flash) | Quelques fichiers de la partition de démarrage : `r36s-boot.txt` pour l'écran, le dossier `closed/` pour le Brick et le Smart Pro |

Après une mise à jour, la partition de démarrage revient aux réglages par défaut de l'image : choisissez de nouveau votre carte mère R36S, ou rajoutez les fichiers propriétaires.

---

## ☁️ Contenu du dépôt

| Chemin | Contenu |
|--------|---------|
| `app/src/main/java/io/github/jason3x/zyperflasher/` | Code de ZyperOS Installer (écran d'accueil, téléchargement, plan de mise à jour, patch de la partition de démarrage) |
| `app/src/main/java/eu/depau/etchdroid/` | Moteur d'écriture USB EtchDroid, légèrement modifié |
| `app/src/main/assets/closed-files.txt` | Liste figée des fichiers fermés du Brick et du Smart Pro |
| `app/src/main/res/values-*/zyper_strings.xml` | Traductions (16 langues) |
| `docs/` | Notes de développement et publication d'une release |

---

## 💡 Astuces

**Écran noir sur la R36S ?** Ouvrez l'onglet *Après le flashage* et choisissez votre carte mère (le nom imprimé sous la coque arrière). Toujours noir ? Essayez les panels dans cet ordre : `0`, `4v22`, `2`, `3`, `1`.

**Mise à jour refusée ?** L'appli compare d'abord les partitions de la carte et son nom de démarrage avec l'image. S'ils diffèrent, elle n'écrit rien — lancez plutôt **Effacer et installer**.

**Brick ou Smart Pro sans graphismes ou sans Wi-Fi ?** Ajoutez les fichiers propriétaires depuis l'onglet *Après le flashage*.

**La partition de démarrage n'apparaît pas ?** Rebranchez le lecteur après le flashage pour qu'Android la monte, puis choisissez sa racine.

---

## 🔧 Compilation

```bash
./gradlew assembleFossDebug
```

L'APK est copié dans `app/build/outputs/zyper/fossDebug/ZyperOSInstaller.apk`. Plus de détails dans [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

---

## 🌍 Langues

L'appli suit automatiquement la **langue du système**. Langues prises en charge : 🇬🇧 English · 🇫🇷 Français · 🇩🇪 Deutsch · 🇪🇸 Español · 🇮🇹 Italiano · 🇵🇹 Português · 🇳🇱 Nederlands · 🇵🇱 Polski · 🇷🇺 Русский · 🇺🇦 Українська · 🇹🇷 Türkçe · 🇯🇵 日本語 · 🇰🇷 한국어 · 🇨🇳 简体中文 · 🇹🇼 繁體中文 · 🇸🇦 العربية

Toute autre langue s'affiche en anglais. Les traductions autres que l'anglais et le français ont été écrites avec l'aide d'une IA : les corrections sont les bienvenues. Pour ajouter une langue, copiez `app/src/main/res/values-fr/zyper_strings.xml` dans `values-xx/` et traduisez-le.

---

## 📜 Licences

ZyperOS Installer est un logiciel libre publié sous **[GPL-3.0](LICENSE)**.

| Composant | Licence | Remarques |
|-----------|---------|-----------|
| ZyperOS Installer (cette appli) | GPL-3.0 | Dérivé d'EtchDroid : doit rester en GPL-3.0 |
| [EtchDroid](https://github.com/EtchDroid/EtchDroid) | GPL-3.0 | Moteur d'écriture USB, © Depau et contributeurs |
| [ZyperOS](https://github.com/tarikbc/ZyperOS) | GPL-3.0 | `assets/closed-files.txt` est copié de son dossier `plastron` |
| [libaums](https://github.com/magnusja/libaums) | Apache-2.0 | Accès au stockage de masse USB |
| [XZ for Java](https://tukaani.org/xz/java.html) | 0BSD / domaine public | Décompression des `.img.xz` |
| Jetpack Compose, Material 3, AndroidX | Apache-2.0 | Interface |
| Fichiers fermés GPU et Wi-Fi (Brick, Smart Pro) | Propriétaire | **Non redistribués.** L'appli les télécharge chez leurs éditeurs (SDK Creality Sonic Pad, Knulli) ; leurs licences s'appliquent |

> Le logo et le nom ZyperOS appartiennent au projet ZyperOS. L'icône de l'appli sert ici à identifier l'outil qu'elle installe.

---

## 🙏 Remerciements

- [tarikbc](https://github.com/tarikbc) pour ZyperOS et son installateur
- [EtchDroid](https://github.com/EtchDroid/EtchDroid) pour le moteur d'écriture USB sur lequel cette appli est construite
- [Claude](https://claude.ai) d'Anthropic pour l'aide à l'écriture du code et de cette page

---

## ☕ Soutenir le projet

[![Ko-fi](https://img.shields.io/badge/☕_Buy_me_a_coffee-jason3x-red?style=for-the-badge)](https://ko-fi.com/jason3x)
