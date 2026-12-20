# MugenA

MugenA is a native Android port of mugen-unleashed, a C reconstruction of the M.U.G.E.N 1.1 Beta 1 engine based on Elecbyte's original executable (`mugen.exe` 1.1.0 Beta 1 P1, dated August 11, 2013). MugenA is still in development. [Engine analysis](docs/ANALYSIS.md)

## How to install and play

You need an **ARM64 device running Android 7.0 or later** and an **extracted copy of M.U.G.E.N 1.1 Beta 1 (1.1b)**. The APK includes the engine and the Espelho screenpack. Use the files from your own copy of M.U.G.E.N to play.

1. Download the latest APK from [Releases](https://github.com/Thalyson42/MugenA/releases/latest) and open it on your device. If Android prompts you, allow the app you used to open the APK to install it.
2. Copy your extracted M.U.G.E.N folder to local storage, for example `Download/Mugen`. It should contain `data/`, `chars/`, `stages/`, `sound/`, and `font/`. Keep the original files in `data/`, including `mugen.cfg`, `system.def`, `select.def`, `fightfx.sff`, `fightfx.air`, and `common.snd`.
3. Open MugenA, tap the button to choose your M.U.G.E.N folder, and select the folder containing those subfolders. Grant file access when Android prompts you. If the picker blocks access to `Download` itself, open and select the `Mugen` subfolder.
4. Wait for Espelho setup to finish, then tap the play button when it appears. The engine loads characters, stages, and settings from the folder you selected. During initial setup, MugenA installs Espelho inside `data/` and sets `mugen.cfg` to use it.

To change the folder, go to **Options → System → Game Folder**. If you run into a problem, look for `mugen.log` in your game folder.

## What MugenA adds to 1.1b

- **Android controls** with touchscreen, Bluetooth and USB gamepad, and keyboard support. Edit buttons and macros, save touch layouts, and configure debug shortcuts.
- **Espelho screenpack** with an animated title menu, glass-shard character selection, palette previews, loading and victory screens, options, pause and training menus, and a glass HUD with damage effects.
- **Simul matches up to 4 vs. 4** with HUDs tailored to team size. Character selection supports multiple pages for large rosters.
- **Video settings** with software, OpenGL ES, and Vulkan rendering, four screen formats (Smart Fit, 4:3, 16:9, and 19.5:9), and internal resolutions up to 1080p. Widescreen formats keep the 4:3 vertical scale. Smart Fit adapts the stage view to the device. Stage fitting checks combined opaque panels and animation frames, including indexed, RGB/RGBA and Hires artwork. Scrolling or animated backdrops can supply reflected side extensions when native coverage cannot be established. Online uses a shared 19.5:9 view on both devices, with each phone rendering at its own selected resolution (540p, 720p, 900p, or 1080p) without changing the simulation.
- **Online Versus and Co-op** over a local network or over the internet with room codes in builds that include Epic Online Services (EOS). Online play supports rollback, character and stage selection, and rematches. EOS matches offer automatic and manual input delay.

## How to play online

Two devices connect per match. After connecting, the host chooses **Single** (1v1), **Simul**, **Turns**, **Co-op**, **Arcade Co-op**, or **Survival Co-op** (2v2, 3v3, or 4v4). Use the same difficulty and team rules on both phones. Choose each fighter and color with **A**. Use **B** to undo a pick before voting for the stage.

- **Simul** gives each player one fighter and CPU partners.
- **Turns** gives each player a lineup. After a defeat, control passes to the next fighter in selection order.
- **Co-op** puts both players on the same team against the CPU for one match, with rematches available. Pick your fighter first, then follow the **Ally CPU** and **Enemy CPU** prompts.
- **Arcade Co-op** builds a ladder from character `order` and `team.maxmatches` in `select.def`. The last configured group determines the final opponents.
- **Survival Co-op** uses one round per enemy team. Each ally carries their remaining life plus 20% of maximum life into the next fight, capped at full health.

Both campaigns need matching rosters and stages on the two devices. Choose your fighters and any CPU allies. Enemies are drawn automatically. Both players press **A** to advance after a win or start a new run with the same team after a loss or an Arcade clear. **B** leaves the run.

Use the same app version and matching fighter, stage, and shared rules files on both devices. To play over the internet, open **Online → Internet → Host Match**, choose the input delay, and create a room. The other player enters the eight-digit code under **Join by Code**. To play on the same network, use **Online → Local Network** and share the host's IP address. [Online play guide](docs/online/README.md)

## Development and builds

Compatibility varies by device, renderer, and installed content. When reporting a bug, include your device model, app version, and the relevant excerpt from `mugen.log`. [Issues](https://github.com/Thalyson42/MugenA/issues)

- [Android port development notes](docs/android-port/README.md)
- [Espelho screenpack setup](docs/android-port/08-motif.md)
- [Third-party licenses and notices](THIRD-PARTY-NOTICES.md)

### Build your own APK

Enable GitHub Actions in your fork. The **Android** workflow produces a test APK. To publish a signed APK, set `ANDROID_KEYSTORE_BASE64`, `ANDROID_KEYSTORE_PASSWORD`, `ANDROID_KEY_ALIAS`, and `ANDROID_KEY_PASSWORD` in the repository's Actions secrets, then run **Android release** with the desired version. Keep your signing key so you can update existing installations.

To include EOS, configure its Actions secrets and select **eos** when running **Android release**. A tag such as `android-v0.2.0-eos` also builds an EOS release from the tagged commit. [EOS SDK setup guide](docs/online/README.md#compilar-com-o-sdk-android-12013)

## Mugen Char Pickup

Add characters to `select.def` without typing each entry by hand. [Thalyson42/Mugen-Char-Pickup](https://github.com/Thalyson42/Mugen-Char-PickUp)

## Copyright and DMCA notices

M.U.G.E.N and its original engine belong to Elecbyte (© 1999–2013). MugenA is an independent project without affiliation with or endorsement by Elecbyte. Rights to third-party characters, stages, images, music, fonts, and other materials belong to their respective owners. Only distribute content you have permission to share. Third-party libraries and services are subject to their own licenses and terms. [Third-party notices](THIRD-PARTY-NOTICES.md) · [EOS SDK license](https://onlineservices.epicgames.com/licensing)

If you are a copyright owner or an authorized representative and believe the repository or a published APK contains infringing material, submit a DMCA notice through GitHub. Identify the copyrighted work and the exact URL of the material. For an APK, include its version and the affected file path. Provide the contact details, statements, and signature requested by the form. Submit personal information through the form. [GitHub DMCA form](https://support.github.com/contact/dmca)
