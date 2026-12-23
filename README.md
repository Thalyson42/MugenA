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
- **Video settings** with software, OpenGL ES, and Vulkan rendering, four screen formats (Smart Fit, 4:3, 16:9, and 19.5:9), and internal resolutions up to 1080p. Widescreen formats keep the 4:3 vertical scale. Smart Fit adapts the stage view to the device. Stage fitting checks combined opaque panels and animation frames, including indexed, RGB/RGBA and Hires artwork. Scrolling or animated backdrops can supply reflected side extensions when native coverage cannot be established. The online host chooses a shared 4:3, 16:9, or 19.5:9 view, with each phone rendering at its own selected resolution (540p, 720p, 900p, or 1080p) without changing the simulation.
- **Online Versus and Co-op** over LAN, direct IPv4, or public rooms in builds with Epic Online Services (EOS). Online play supports rollback, character and stage selection, and rematches. EOS matches offer automatic and manual input delay.

## Local gamepads

Press a button on each controller in player order before loading the fight. The first controller gets P1, the second gets P2, and so on up to P8. In **Options → Input → Joystick Config**, use **C** for the previous profile and **Z** for the next one. Select a physical button, choose its fight command and press **A** to save. **B** cancels. Menu navigation stays fixed. Reset Joystick only resets the indicated profile.

In local Team VS Simul, P1 and P2 choose the teams. Odd-numbered controllers play on the left and even-numbered controllers on the right. In local Co-op, extra controllers join the human side up to the selected team size. The CPU handles unclaimed partner slots.

## How to play online

Use the same version and matching game files on every phone. Open **Online → Player Name** to save a display name on this device. Use up to 16 letters (A–Z), digits, spaces, dots or dashes. Choose a connection method.

- **Internet** requires an EOS build. Create a public room with **Host Match**. Guests can use **Browse Rooms** and press **A** to join or **Z** to refresh. **Join by Code** takes the eight-digit room code. Anyone browsing can see these rooms.
- **Local Network** uses the host's local IP address. The default UDP port is 7777.
- **Direct IPv4** works without EOS. Forward the selected UDP port to the host phone on your router. Guests select **Join by IP**, enter the public IPv4 address and use the same port. You need a reachable public address. Carrier-grade NAT can prevent incoming connections. This transport has no user authentication or encryption. Close the forwarding rule after playing.

In **Host Match**, choose the mode, team size, **Player Limit** and screen format. For direct IPv4, press **A** on **UDP Port** to type a port. Guests can use the Android keyboard to enter the IP address, port or code. Press **Z** to edit the highlighted field again.

### Inside the lobby

- Everyone starts in **In Lobby**, including the host. Navigate with the D-pad or **C/Z**, then press **A** on **Join Team**. Use the arrows between teams to switch when space is available.
- Open **In Lobby** with **A**. Browse names with up and down. Choose **Join Lobby** to leave your team and stay in the room. **B** closes the list. Outside the list, **B** leaves your team or asks whether to leave the room if you have no team.
- Only the host can remove someone. Select a waiting player or a team row marked **X** and confirm **Yes**. **Add Bot** fills a fighter slot without using a device connection.
- Everyone can navigate the cards. The host can press **A** on **Mode**, **Screen Format**, **Delay** or **Players**, use left and right to choose a value, then **A** to apply or **B** to cancel. The delay can be automatic or fixed at 0–8 frames. The room code stays the same.
- Changing **Mode** clears teams and keeps everyone connected. **Players** sets the device limit from two up to the mode's capacity. Neither setting can exclude a connected player.
- The host chooses **Start Match** after everyone has joined a team. Fill remaining fighter slots with bots, except optional later Turns slots. In Co-op the game builds the opposing team automatically. The lobby locks when the match starts.

Press **A** to choose a fighter and confirm a color. **B** undoes a pick before voting for a stage. In VS, the stage picker opens over the grid as soon as your own picks are complete. Online Co-op chooses the stage automatically.

| Mode | Devices | Who plays |
| --- | --- | --- |
| VS Mode | 2 | One player on each side |
| Team VS · Simul | 2–8 | Each device controls its chosen team slot. The CPU controls bots. |
| Team VS · Turns | 2–8 | Control passes to the next seat on the team after a defeat. The first player on each side controls any unclaimed turns. |
| Team Co-op | 2–4 | Allies play an Arcade ladder against CPU teams drawn from `select.def`. |
| Survival Co-op | 2–4 | Allies face successive CPU teams and recover up to 20% of maximum life after a win. |

Everyone presses **A** to continue or rematch. **B** ends the session. Rooms with three or more devices use host-relayed inputs and rollback. A confirmed desync in these rooms ends the match. Automatic resync is currently available in two-device games. [Online play guide](docs/online/README.md)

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
