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

## Game-mode state (beat 'em up)

A mode that keeps simulation state outside `GameVars` and the `Player` slots registers hooks with
`OnlineState_SetModeHooks` (`OnlineModeHooks`: active, size, save, load, hash). While `active()` is non-zero:

- `OnlineState_Reserve` adds the mode's size; every snapshot ends with a flag, a length and the mode's bytes before the
  final magic word. `OnlineState_Load` refuses a snapshot whose flag differs from the live mode, checks the block with a dry
  run (`load(..., apply = 0)`) and only then applies it.
- `OnlineState_Hash` mixes the mode's hash and also hashes `pos.z` and `vel.z` of every active player (the fighting game has
  no depth, so without a mode these are not hashed and the hash is unchanged).
- The recovery words carry the same two coordinates per player and, after the explods, a flag, the byte length and the mode's
  bytes packed four per word (up to `RECOVERY_MODE_MAX`, 24 KB). Import runs the check pass first, so a block the mode refuses
  applies nothing.

The beat 'em up mode (`src/beu/beu_state.c`) covers: the level director, the enemy pool with its AI brains, queue and attack
tokens, the item/prop world with its generators and what each hero holds, and the run counters (`s_tick`, message, frozen
camera, result, co-op join state). The `BeuDirOut` action list holds pointers into the level and only lives within one tick,
so it is not part of the state. Deterministic by construction: fixed seeds, no `rand()` or clock in the mode's code. With an
online session active the co-op drop-in (which reads a local button) is disabled so both devices start with every hero in.
Tests: `beu_state_tests` (replay equality, one-bit sweep over every byte of the block), `online_state_tests` (hooks, z, recovery).

Not covered: there is no online lobby for the mode yet, nothing has run on devices, and the mode's extra cost per frame has
not been measured.

## Verification and limits

Host regression tests exercise the real background tick/controller code and CPU
model animation step over in-memory engine structures. They verify repeated
replay from the same snapshot, AI table growth/pointer relocation, team data,
controller waits, announcements, hit animations, projectile ownership and 3D
morph/material restoration. Render-only cache changes leave the shared hash
unchanged. These tests do not launch a complete match with third-party assets.

Performance (4v4, measured on a PC; see "4v4 cost" below): the state hash reads
four bytes per step and is computed only on checkpoint frames (`f % 16` is 0 or
15, the only frames the protocols compare; `RbSession.hash_sparse`). The history
stores each frame as the byte differences from the previous one, with a full copy
every 8 frames (`RbSession.delta_snapshots`), so memory no longer grows with
helper slots and fighters that did not change. Replays hash the same frames.
The per-frame desync trace still records state, life, power and input on every
frame, but its hash only on checkpoint frames.

### 4v4 cost

`ONLINE_STATE_BENCH=1 data/MugenA/online_state_tests` (build `tests/simul` in
Release) runs eight fighters plus 40 active helpers, six projectiles each, 30
Explods and AI tables. On the development PC (-O3, one core) a snapshot is 1.04 MB
and: save 70 us, load 80 us, hash 135 us, export 30 us. Netcode cost per frame
without the engine step: 310 us and 43 MB of history with the old byte-wise hash
and full snapshots; 110 us with the faster hash and sparse hashing; 215 us and 9 MB
with deltas. The delta encode costs about 100 us per frame to save 34 MB. A phone
is several times slower than this PC: the engine step and its replays, not these
numbers, are expected to dominate, and this still has to be measured on devices.
In a fight, `Online perf` lines in the log (every 5 s) give the average, maximum
and call count in microseconds of save, load, step, hash and the whole tick, the
number of ticks over 16.6 ms, the memory held by the history, rollbacks and
replayed frames. Send those lines from the weakest phone with eight fighters.

Considered and not done: skipping the copy of inactive helper slots. It would save
about 10 KB per idle slot per frame, but it relies on `Helper_Create` resetting
every field, which cannot be verified here.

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
