<p align="center">
  <img src="docs/readme/banner.svg" alt="Armored-CoreR: build a mech, climb the arena, fight your friends" width="100%">
</p>

<p align="center">
  <a href="https://github.com/Hatdagger/armored-corer/releases/latest"><img src="https://img.shields.io/github/v/release/Hatdagger/armored-corer?label=release&style=for-the-badge&color=39ff6a" alt="Latest release"></a>
  <a href="https://github.com/Hatdagger/armored-corer/releases"><img src="https://img.shields.io/github/downloads/Hatdagger/armored-corer/total?style=for-the-badge&color=ffb000" alt="Downloads"></a>
  <a href="https://github.com/Hatdagger/armored-corer/stargazers"><img src="https://img.shields.io/github/stars/Hatdagger/armored-corer?style=for-the-badge" alt="Stars"></a>
</p>

<h3 align="center">Gen 1 Armored Core, rebuilt to run on almost anything.</h3>

<p align="center">
  🎮 Plays like <b>Armored Core</b>, <b>Project Phantasma</b> and <b>Master of Arena</b><br>
  💻 Windows · 🐧 Linux / Steam Deck · 🤖 Android<br>
  💿 <b>Uses your own disc.</b> No game data is included.
</p>

---

## 💿 What you need

| | |
| --- | --- |
| ✅ **Master of Arena** (USA, disc 1) | **Required.** Rip it as a `.bin` (plus `.cue` on PC). |
| ➕ **Project Phantasma** (USA) | Optional. Adds its arena and 17 missions. |
| 💾 **About 1 GB free** | Android needs about 1 GB more while it imports. |
| 🎮 **A controller** | Recommended. Keyboard and mouse work on PC. Android has no touch controls yet. |

## ⬇️ Download

<p align="center">
  <a href="https://github.com/Hatdagger/armored-corer/releases/latest"><img src="https://img.shields.io/badge/DOWNLOAD-LATEST%20RELEASE-39ff6a?style=for-the-badge" alt="Download the latest release"></a>
</p>

| System | Grab this |
| --- | --- |
| 💻 Windows | `armored-corer-windows-x64.zip` |
| 🐧 Linux / Steam Deck | `armored-corer-linux-x64.tar.gz` |
| 🤖 Android (arm64) | `armored-corer-android.apk` |

## 🚀 Start in 3 steps

<p align="center">
  <img src="docs/readme/steps.svg" alt="1 rip your disc, 2 drop it on the game, 3 fight" width="100%">
</p>

1. **Unzip** the game anywhere. On Android, install the APK.
2. **Drop your disc on it.**
   - PC: drag the `.cue` or `.bin` onto the game window.
   - Android: press **A** (or tap) and pick the `.bin`.
3. **Wait a minute or two.** Then play. You don't need the disc image again.

➕ **Adding Phantasma later?** Go to **ARENA → PP ARENA** and press **A**.

### 🔄 Updating

Go to **SYSTEM → SETTINGS → UPDATES**. Your saves are kept.

💾 **Saves:** on Windows they're in the `saves` folder next to the game, so the folder is portable. Where they are on other systems: [docs/SAVES.md](docs/SAVES.md).

> ⚠️ **PC on v0.3.1 or older?** Download the new release once and unpack it **over** your old folder.
> Don't delete the folder, because your import is in it. After that, updates work from inside the game.

---

## 🕹️ What you can play

<p align="center">
  <img src="docs/readme/modes.svg" alt="Arena, Multiplayer, Builds, Rogue Arena, Missions" width="100%">
</p>

### 🏆 Arena

Start at the bottom. Beat the pilot one rank above you. Repeat until you're **No. 1**.

- **COMMUNITY ARENA**: ACs built and shared by other players.
- **PROJECT PHANTASMA**: Phantasma's 50 pilots (needs the Phantasma disc).
- **MASTER OF ARENA**: the **MAIN ARENA** and **SUB ARENA** ladder (in the Sub Arena you can fight anyone, in any order), and the **EX ARENA**, which unlocks as you climb.
- **Nine-Ball**: you can fight him in Master of Arena's MAIN ARENA. 💀
- **ARMORED CORE** (the first game's Raven ranking) is listed but not playable yet.

### 🤝 Multiplayer

Fight a friend, or team up against the AI.

- 🛋️ **Split screen** on one PC
- 🏠 **LAN** on your home network
- 🌐 **Online**: pick a game from the open lobbies, or join a friend with a short code
- 🔁 **Rollback netcode**, so 1v1 fights stay sharp

Find it on the main menu under **NETWORK**.
On Windows you can also use the shortcut files: `host-match.bat` (or `host-coop.bat`) on one PC and `join-match.bat` on the other.
Both players need the same disc imported. Details: [docs/NETPLAY.md](docs/NETPLAY.md)

### 🔧 Saved builds

Save as many ACs as you want. On **ASSEMBLY**, press **X** (Square / F).

- Name your AC, sort your builds and put them in folders
- **UPLOAD** a build to get a share code
- **IMPORT** a friend's build with their code

More: [docs/BUILDS.md](docs/BUILDS.md)

### 🎲 Rogue Arena

You get **one life** and a **random AC**, against **19 rivals**.
Every win pays out, and you pick a prize part. One loss ends the run.

### 🎯 Missions

All **37 missions** from your discs load (20 from Master of Arena and 17 from Phantasma).
Two of them, *Eliminate Fugitive* and *Destroy Giant Tank*, already play by their real rules. The rest use simpler rules for now.

---

## 🎮 Controls

<p align="center">
  <img src="docs/readme/controls.svg" alt="Classic uses the d-pad like the PS1, Dual Analog uses two sticks" width="100%">
</p>

Pick your style in **SYSTEM → SETTINGS → CONTROLS**. You can also change any button there.

- **CLASSIC**: plays just like the original.
- **DUAL ANALOG**: the left stick moves and the right stick turns. It's smoother, but **never faster** than Classic.

---

## 🎯 Current goal

A **Master of Arena-style** game: build your AC, climb the arenas and fight people online.

---

## ❓ FAQ

<details>
<summary><b>Do I really need the disc?</b></summary>

Yes. The game reads the parts, ACs, arenas and sounds from **your own** Master of Arena disc.
None of it is included in the download.
</details>

<details>
<summary><b>Is this an emulator?</b></summary>

No. It's a new engine that plays by the original game's rules. It uses your disc's data and does not run the original game code.
</details>

<details>
<summary><b>Does it work on Steam Deck?</b></summary>

Yes. Use the Linux download.
</details>

<details>
<summary><b>Does it work on Android?</b></summary>

Yes, on arm64 devices. You'll need a controller, because there are no touch controls yet.
</details>

<details>
<summary><b>Will updating delete my saves?</b></summary>

No. Your saves and your import are kept. If an update needs more from your disc, it reads it on the next start.
</details>

<details>
<summary><b>My friend and I can't connect online.</b></summary>

Make sure you both have the same build and both imported the disc.
If the game shows a different version, update under **SYSTEM → SETTINGS → UPDATES**.
</details>

<details>
<summary><b>Can I play with a keyboard?</b></summary>

Yes, on PC, with keyboard and mouse: **W / S** walk, **A / D** strafe, the **mouse** turns and tilts the view,
**Space** boosts (hold to rise), **left click** fires, **right click** swings the blade, the **mouse wheel** or **Tab**
switches weapon, **middle click** or **X** switches target, **Q / E** also turn. **Esc** pauses (and frees the mouse).
Change any of it under **SYSTEM → SETTINGS → CONTROLS → KEYS+MOUSE**. A controller is still recommended.
</details>

<details>
<summary><b>I found a bug. What do I do?</b></summary>

Open an issue on the [Issues page](https://github.com/Hatdagger/armored-corer/issues).
Say which build you have (shown under **SYSTEM → SETTINGS → UPDATES**), your system and what you were doing.
</details>

---

## 🙏 Credits

- **Dual Analog** controls are inspired by VanLaser's
  [True Analogs patches](https://github.com/VanLaser/analog-controls-for-armored-core-ps2) for Armored Core.
- The game rules follow the mapping work from the retired **AC1Recomp** fork
  ([research notes](docs/research/recomp/README.md)).
- **Community testing:** thanks to **HexedShadowWolf** (Reddit) for the detailed weapon, camera and AI bug reports
  of December 2026, which led to the fixes in rules 30–32 ([changelog](docs/CHANGELOG.md)).

## ⚖️ Legal

**Armored-CoreR is a fan project.** It is not made, supported or approved by FromSoftware or Sony.
*Armored Core* is a trademark of FromSoftware, Inc.
**No game data is included.** You need your own copy of the game.

---

<p align="center">
  📚 <b>Want the full details?</b> Building, the test build, the full controls table and project status:<br>
  <a href="docs/DEVELOPING.md"><b>docs/DEVELOPING.md</b></a>
</p>
