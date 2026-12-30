# Beat 'em up mode: authoring guide

This guide shows, one content type at a time, how to build a pack for the beat 'em up mode. It is a tutorial: every snippet comes
from the **sample pack**, which you can generate and use as a template. The exact rules (every key, every limit) are in
[FORMAT.md](FORMAT.md); when the two differ, FORMAT.md and the engine win. The engine's real behavior is the truth, not the
official MUGEN documentation.

> **Honest status.** Everything here was checked with host tests (file readers, the validator, the real state parser and an
> automated simulation of both sample levels with stand-in player functions). Nothing has run in the real game or on a device yet.
> Cinematics, music, screen shake, palette effects and the pack HUD are read and validated but **not played yet**.

## 1. Get the sample pack

```
python3 tools/beu/make_sample_pack.py <game folder>        # writes <game folder>/beatemup/sample/
python3 tools/beu/check_sample_pack.py <game folder>       # independent check of the binary files (needs Pillow)
build/beu-tests/beu_validate <game folder>
```

If your game folder has no `data/common1.cns`, the characters fail to load ("Character ... failed to load" right after "Loading common
states common1.cns"). Add `--common1 <path to MUGEN's common1.cns>`: the script then copies it next to every character, which is the
first place the engine looks. The file is MUGEN's own and is never stored in this repository.

The script writes everything: sprites (geometric art, on purpose), sounds, state files, stage, two levels and a cinematic. The
output is deterministic and is **not** committed to the repository. To make your own pack, copy the folder and edit it, or edit the
script (the text templates are plain Python strings near the top of each section).

Layout of a pack:

```
<game folder>/beatemup/<pack name>/
  pack.def                 what is in the pack, and the rules
  players/<hero>/<hero>.def     playable heroes (ordinary MUGEN characters)
  enemies/<name>/<name>.def     enemies and bosses
  props/<name>/<name>.def       things that sit in the level (barrels...)
  items/<name>.item             pick-ups and weapons
  stages/<name>.def             the scenery
  levels/<n>/level.def          one file per level
  cinematics/<name>.def         storyboards (not played yet)
```

You do not have to follow these folder names exactly: references in the files are paths, and FORMAT.md lists where each kind is
searched. A hero or enemy can also live in the game's `chars/` folder and be shared with fighting-game mode.

## 2. Validate early, validate often

`beu_validate` runs the same code as the game. Every message is `file:line: error|warning: text`. Errors stop a pack from loading;
warnings are usually typos, and the validator suggests the right name ("did you mean lives?"). Run it after each change you make.
It checks `pack.def`, every `level.def`, the stages, enemies, props and items a level names, and that the files exist.

## 3. `pack.def`

```ini
[Info]
name = "Sample Pack"
author = "MugenA"
version = 1.0
beuversion = 1

[Players]
hero                      ; looked up as players/hero/hero.def

[Levels]
1 = levels/1/level.def
2 = levels/2/level.def
cinematic.intro = cinematics/intro.def

[Rules]
lives = 3
continues = 2
friendlyfire = 0
dropin = 1
maxenemies = 6
life.mul = 100
```

- At least one hero and one level. Levels are numbered from 1 with no gaps.
- `maxenemies` is how many enemies may be alive at once (1 to 16 in play). `life.mul` is a percentage of enemy life.
- `dropin = 1` lets players 2 to 4 join with **A** mid-level; `friendlyfire = 1` lets heroes hit each other.
- Limits: 32 heroes, 99 levels, 16 cinematics per pack.

## 4. The stage: a floor you can walk into

A stage is a normal MUGEN stage with one extra section. Without `[BeatEmUp]` the floor has no depth and the fight looks like a
normal 2D fight.

```ini
[StageInfo]
zoffset = 190
localcoord = 320, 240

[Camera]
boundleft = 160        ; the camera's centre travels 160..480,
boundright = 480       ; so the visible range is x = 0..640

[BeatEmUp]
zmin = -30             ; back edge of the floor (up the screen)
zmax = 30              ; front edge (towards the camera)
zscale = 1             ; screen pixels per unit of z
bodydepth = 10         ; half depth of a body, used for pushing and grabbing
```

Things to know:

- `z = 0` is the floor line (`zoffset`). A point at depth `z` is drawn `z * zscale` below it. Background layers are positioned
  relative to that line (`start = 0, -30` puts the wall's bottom at the back edge of the floor in the sample).
- Level files use the stage's own units (`localcoord`), so a 320-wide stage means 1 unit = 1 game pixel at 320x240.
- `[Walk n]` regions (up to 16) narrow or shift the floor for part of the width (stairs, doorways): `x0`, `x1`, `zmin`, `zmax`.
- Hero start depth: `p1startz` .. `p4startz` in `[PlayerInfo]`.
- A stage with a single ground plane (an ordinary fighting stage) works too: you get a zero-depth floor.

## 5. Levels: sections, waves, events

A level is a list of **sections**. The director moves from one section to the next, starts waves and runs events.

```ini
[Level]
name = "Back Alley"
stage = stages/street.def
start.pos = 40, 0, 10
scrollback = 0

[Section 1]                       ; free walking
bound = 0, 640
clear = HeroXMax >= 330           ; ends when the rightmost hero reaches x = 330

[Section 2]                       ; a fight: the camera locks
lock = 1
bound = 0, 640                    ; no `clear` = ends when NumEnemy = 0 and no wave is left

[Section 4]
lock = 1
bound = 0, 640
next = 0                          ; 0 = clearing this section ends the level
```

Waves belong to a section by name (`[Wave <section>.<n>]`):

```ini
[Wave 2.1]
spawn = thug, 2, 0                ; enemy, count, spawn point (0 = random depth, 1..15 = spread over the floor)
delay = 40                        ; frames between arrivals
from = right                      ; right, left, top, pos:x,y,z   (door:<id> falls back to right)

[Wave 2.2]
when = Section = 2 && NumEnemy <= 1 && SectionTime > 80     ; starts later, on a condition
spawn = thug, 2, 0
from = left
drop = apple, 50                  ; item and chance (%) carried by this wave's enemies
```

Conditions use whole numbers and names such as `SectionTime`, `LevelTime`, `Section`, `WavesLeft`, `NumEnemy`, `NumEnemy(name)`,
`HeroCount`, `HeroX`, `HeroXMin`, `HeroXMax`, `CameraX` and `Var(n)`. Unknown names are errors (with a suggestion). There is no
randomness in conditions: the director is deterministic on purpose.

Events run once, when their `when` becomes true (or when a wave names them with `event =`). **Always include `Section = n`** in a
time condition, because `SectionTime = 20` is true in every section:

```ini
[Event hint]
when = Section = 1 && SectionTime = 20
do = message, 150, Walk right and break the barrel
```

Actions for `do =`: `lock`, `bound`, `setvar`, `message`, `endlevel`, `gameover`, `spawn`, `giveitem` are executed. `cinematic`,
`bgm`, `shake` and `palfx` are accepted and validated but only logged for now.

A boss fight (level 2 of the sample) waits for the thugs, then spawns the boss and announces it:

```ini
[Wave 2.2]
when = Section = 2 && NumEnemy = 0 && SectionTime > 40
spawn = bruiser, 1, 0
from = right

[Event boss]
when = Section = 2 && NumEnemy(bruiser) > 0 && SectionTime = 60
do = message, 120, Boss: the Bruiser
```

## 6. Heroes

A hero is an ordinary MUGEN character. Three things make it work in a beat 'em up.

**1. Commands.** In the `.cmd` the mode needs four hold commands for walking, plus whatever buttons you use:

```ini
[Command]
name = "holdfwd"
command = /$F
time = 1
; same for holdback (/$B), holdup (/$U), holddown (/$D)
[Command]
name = "atk"
command = a
time = 1
```

In the mode, up and down **no longer jump or crouch** by themselves (they are needed for walking in depth). Make jump and crouch
buttons in your `.cmd`, as the sample does with `b` for jump.

**2. Walking.** The state -1 sends the hero to state 6900, which the game provides (`data/MugenA/beu_common.cns`):

```ini
[State -1, walk]
type = ChangeState
value = 6900
triggerall = command = "holdfwd" || command = "holdback" || command = "holdup" || command = "holddown"
trigger1 = statetype = S && ctrl && stateno != 6900
```

Speeds are the character's `[Velocity]`: `walk.fwd`, `walk.back`, and for depth `walk.up` and `walk.down` (magnitudes). Without
`walk.up/down` depth speed is 60% of the forward speed. State numbers 6900 to 6999 are reserved for the mode.

**3. Attack depth.** `[Size] attack.z.width = front, back` says how deep a hit reaches. The sample uses `10, 10`. A hit only
connects with someone whose `z` is inside that band.

Everything else is plain MUGEN: `HitDef`, animations, sounds, states. Number the animations like Kung Fu Man (the sample's AIR
file shows the minimum list); every animation except looping idle/walk ones should be finite so states can end.

**Weapons** are handled by the hero's own files. The mode gives you three triggers and three controllers:

```ini
; trigger WeaponType: 0 none, 1 melee, 2 throwable, 3 ranged;   WeaponID, WeaponDurability also exist
[State 200, damage]
type = HitDef
damage = ifelse(WeaponType = 1, 34, 14)     ; hits harder with a melee weapon in hand
...
; controllers (no parameters): WeaponDrop, WeaponThrow, WeaponBreak
[State 700, throw]
type = WeaponThrow
trigger1 = Time = 8
```

Wear is automatic: each hit with a weapon in hand costs one durability; at 0 the weapon breaks.

## 7. Enemies and bosses

An enemy is also an ordinary MUGEN character, with an optional `[BeatEmUp]` section in its `.def`:

```ini
[BeatEmUp]
type = enemy                  ; enemy, boss
name = "Thug"                 ; shown on its life bar
score = 100
aggression = 55               ; 0..100: attacks earlier and more often
attack.range = 28, 10         ; x, z distance from which it attacks
drop = apple, 15              ; item and chance (%); a wave's drop replaces it
attack = a                    ; the button it presses to attack (default a)
```

The enemy "brain" only decides which keys it holds; **your `.cmd` and states do the rest**. So an enemy needs the same hold commands
and the same state -1 walk snippet as a hero, plus a command on its attack button. It walks to the nearest hero, asks for an
**attack token** when in range (only 2 enemies attack at once), presses the button for 2 frames, backs off and repeats. Without a
token it circles at a distance.

**Grabs.** Add `grab = b, 30` (button, chance in %) and give the character a throw: a `HitDef` with `attr = S, NT` and
`p2stateno = 6950`, then `TargetBind`, `TargetLifeAdd`, `TargetState = 6951` and `TargetVelSet` (it accepts `z`). The game
provides the victim's states: 6950 held, 6951 thrown, 6952 lying down. A grab only works on someone in the same lane
(`|z1 - z2| <= bodydepth * 2`). The sample's `bruiser` shows the whole recipe.

**Bosses.** `type = boss` gives a wide red life bar with the name and `lifebar = small` / `none` change the bar. `token = 0` makes
it attack without waiting for a token. Boss phases are written in the character's own `.cns` (for example `Life < 500`). End the
level with an event such as `NumEnemy(bruiser) = 0` followed by `do = endlevel`, or use `next = 0` on the last section as the
sample does.

## 8. Items and weapons

```ini
[Item]
name = "Bat"
prop = props/bat/bat.def      ; what it looks like on the floor (an ordinary character with animation 0)
pickup = walk                 ; walk, button, auto
pickup.range = 22, 12         ; x, z

[Effect]                      ; for food and bonuses
life = +30
score = 50

[Weapon]                      ; only for weapons
type = melee                  ; melee, throwable, ranged
id = 7                        ; what WeaponID returns
durability = 8                ; hits before it breaks; 0 = never
```

Where items come from: `[Item n]` in a level (placed on the floor), `drop = item, chance` on waves, enemies and props, and
`do = giveitem`. Only one weapon can be held; picking another drops the old one with its remaining durability. A thrown weapon
belongs to team 1 while it flies, so a `HitDef` in its own `throw.state` can hurt enemies.

## 9. Props

A prop is a character placed in the level that heroes can break:

```ini
[Prop 1]
def = props/barrel/barrel.def
pos = 170, 0, 15
drop = apple, 100
```

Props are team 2 (heroes hit them as they hit enemies), do not count in `NumEnemy`, and take their life from their own `.cns`. The
prop's `.cns` and `.cmd` still need at least one state and one controller in `[Statedef -1]` (the sample has a `Null` one); the
engine's parser requires it.

## 10. Cinematics, music and HUD

- **Cinematics** are MUGEN storyboards (`[SceneDef]`, `[Scene n]`). The sample has a one-scene title card. They are validated and
  referenced by `pack.def`/`level.def`, but the game does **not play them yet**.
- **Music** (`bgm =` in `[Level]` or `do = bgm`) is read and logged, not played yet.
- **HUD**: the mode uses placeholder text (lives, score, "GO >>", level clear) and the engine's fight HUD. `[Hud]` in `pack.def`
  is not read yet.

## 11. Playing together and online

Up to four heroes: players 1 and 2 use the engine's two key rows, players 3 and 4 need a gamepad each. Lives, score and continues
belong to the group. Online, the mode's state is part of the rollback snapshot and the content check lists the pack's files, but
there is **no lobby for the mode yet**. Keep pack content identical on all devices.

## 12. Limits worth remembering

- Heroes, enemies, items and props share slots: at most 28 actors, 24 world objects per level, and 4 slots stay free for helpers.
  The level refuses to run, and the log says how many fit, if the numbers do not add up (raise `HelperMax`).
- Level numbers are integers in stage units. Resolved content paths must fit in 127 characters.
- Sprites and sounds: SFF v1 or v2 and SND/WAV as in MUGEN. Characters in `.zip` files are not searched.
- The sample's art is placeholder geometry made by a script; replace it freely.

## 13. Checklist before you share a pack

1. `beu_validate` reports no errors and no warnings.
2. Every hero and enemy has the four hold commands and the state -1 walk snippet.
3. Every level can be finished: each locked section ends by clearing the wave list, a `clear` condition or an event.
4. Every event with a time condition has `Section = n` in it.
5. You tried it on a phone, with the pack folder placed in `<game folder>/beatemup/`. (The test suite cannot do that for you.)
