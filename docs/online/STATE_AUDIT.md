# Rollback state audit

This review covers the fight path through `Online_Frame`, `Game_Tick`,
`Round_Tick`, player state controllers, helpers/projectiles, AI and
`Stage_UpdateBgCamera`. Both devices must use protocol **16** for the current
content checks and multipart recovery.

## Corrections

| State | Snapshot / restoration | Peer diagnostics |
| --- | --- | --- |
| Teams and current match members | Inline `TeamSel` / `TeamMember`, including persistent variables, recovery and starting life ratios | Runtime values; local roster indices are excluded |
| Moving 2D backgrounds | BG ticks, controller timers, enable/visibility, position/velocity, sine phases/parameters, action and allocated `AnimState` | Controller/playback values; excludes camera draw caches, textures and mapped colours |
| Stage floor offset | `draw_offset_y` and `stage_zoffset`, including stages using `zoffsetlink` | Current draw offset |
| Learned AI | Both allocated move tables, their slots and lookup state, plus inline decision/recording state in `Player` | Move records, bounds and decision fields; player references use IDs and move references use state numbers |
| AI references after table movement | Rebase current move, chosen move and candidate pointers into the restored table storage | No allocation addresses |
| Helper projectile ownership | `ProjectileList` header as well as its entries; restores the sprite/animation source when a helper slot was reused | Existing projectile simulation fields |
| Hit effects and announcements | Persistent `AnimSet` entries and both explod lists, including Round/Fight/KO/winner playback | System presentation effects are restored locally, excluded from the shared hash |
| 3D stage playback | Stage time, animation clocks/loops/enabled flags, nodes, animated morph weights and float-channel targets (materials/lights) | Presentation state is restored locally, excluded from the shared hash |
| 3D render caches | Mark restored nodes dirty and invalidate applied morph weights so the next draw rebuilds the pose | Excluded |
| State-controller persistence | Already inside `Player.sctrl_wait`; now also included in diagnostics | Byte counters |

Online players start with empty learned move tables rather than importing each
phone's local `.aib` history. Learning still runs and is rolled back. Offline
initialization continues importing the character's learned history.

## Static state and ownership

- The reviewed round, player-state, relation, input, command, AI, helper and
  camera paths do not introduce another mutable function-static simulation
  counter. `g_nokoLatch` and `g_helperCreatedFlag` already have explicit snapshots.
- Compiled character states, commands, actions, sprites and loaded stage/model
  definitions remain match assets. Controller wait counters, command recognition,
  input queues, hit state and variable arrays are per-player runtime state.
- Afterimage pool slots and frame allocations are created once; their owner and
  active ring contents are already restored. Slot allocation does not change
  while the fight runs.
- Palette/render serials remain monotonic; GPU handles and local audio playback
  are not rewound. Existing replay sound suppression/recovery remains in effect.
- A Turns fighter replacement invalidates older pointer-bearing snapshots, so
  local replay cannot cross that asset lifetime boundary. The host instead
  exports the portable state after the requested frame from the oldest usable
  snapshot (`Rb_ExportFrame`) and sends it without a replay stage.
- Character Lua constants are load-time data. Per-frame Lua callbacks, if added,
  require their own state adapter. Local console commands remain blocked online.

## Verification and limits

Host regression tests exercise the real background tick/controller code and CPU
model animation step over in-memory engine structures. They verify repeated
replay from the same snapshot, AI table growth/pointer relocation, team data,
controller waits, announcements, hit animations, projectile ownership and 3D
morph/material restoration. Render-only cache changes leave the shared hash
unchanged. These tests do not launch a complete match with third-party assets.

The 32-frame history reuses buffers sized to the bytes saved. It retains
the slot metadata and copies occupied entries in projectile, AI and effect
tables. A single scratch buffer handles growth. No textures, geometry or
SDK assets are duplicated per frame. The host regression fixture populates
an eight-fighter roster and checks replay and history allocation against the
previous fixed-slot budget.

Recovery first replays the local history. The host can then transfer selected
runtime fields for matching fighters, helpers, projectiles, Explods and 2D
background layers. Native pointers and AI tables stay local.

Structural differences are handled before the values are compared. The host
state starts with a manifest of the helper slots. A helper alive only on the
host is created from a `HelperRecord` (`Helper_Materialize`, parents first); a
helper alive only on the guest is removed. The host's `player_id_next` is
adopted. When no common history exists (Turns swap, snapshots too old) the
guest asks for a direct transfer. Still unsupported, and ending in DESYNC as
before: projectile, Explod or AI-table structure that differs, different
compiled states or character files, and helpers whose parent is gone.
`Helper_Materialize` repeats the expression-free part of `Helper_Create`; keep
them in step. The result is always checked with the full hash.

On devices, test coop with CPU opponents, Simul/Turns round changes and rematches,
projectile/helper-heavy characters, moving-floor stages and, where available,
3D stages. In diagnostic builds, repeat forced resync with jitter/loss and check
that the fight and effects recover on both peers.
