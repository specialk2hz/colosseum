# The slide (arsenal)

A crouch slide for people (bots do not slide). Code: `src/arsenal/ars_slide.c`, hooks `ARS_SlidePre` /
`ARS_SlidePost` around the pmove in `ClientThink`, `ARS_SlideFrame` once a server frame for the sound,
`ARS_Sliding` in `p_view.c` (no view bob or footsteps). Off by default; `arsenal_slide 1` turns it on
for everybody. It is planned as a rune that grants the ability; whether it is also on for everybody
is undecided.

## How it plays

- Run at 220 or faster, hold crouch: the slide starts with a push of 160 (about 460 from a 300 run).
  The push comes at most once every 2 s, so hops do not stack it.
- A slide going straight loses 220 speed a second and ends below 90: about 1.7 s.
- Turning the view gives speed back, more the harder the turn: 2.5 speed per degree turned, counted
  up to 180 degrees a second. About 88 degrees a second holds the speed; the hardest turn nets +230
  a second. Top speed on the ground is 600.
- The slide follows the view at up to 150 degrees a second, eased as it lines up.
- It keeps the direction it began with against the view: begun backpedalling it stays backwards,
  begun strafing it stays sideways, and the view still steers it. Under 60 degrees off counts as
  forward.
- The move keys held against the slide's direction brake it (five times the slowing).
- Letting go of crouch, or pressing jump, hops out at full speed. A client sends one number for
  up and down, so the two cannot be told apart. Nothing slows a player in the air, so slide, hop,
  slide keeps speed.
- It ends where the floor drops more than 24 units or is steeper than a walkable slope.
- The eyes sit at height 10 in a slide (standing 22, crouched -2).
- Sound: `arsenal/slide.wav` on the slider while a ground slide lasts, cut when it stops.

## How it is moved (`arsenal_slide_mode`)

- `2`, the default: the slider floats 2 units above the floor with their gravity at zero. The engine's
  movement code, the server's and every client's copy, runs that as air movement, so the slider's own
  screen predicts it. The game only trims the velocity each move command. Trades: the body is the
  standing box, not the crouched one; others see a player just off the floor; what the game trims
  (most of all the turn toward the view) shows as a small wobble on the slider's screen.
- `1`: the server moves the slider and their client does not predict. The body is crouched, and the
  slider sees their own movement late and in server steps.

No engine or client change is used by either.

## Settings (all live, set on the server)

| Cvar | Value | What it is |
|---|---|---|
| `arsenal_slide` | 0 (1 on the test server) | The switch |
| `arsenal_slide_mode` | 2 | How it is moved, above |
| `arsenal_slide_start` | 220 | Speed needed to begin |
| `arsenal_slide_end` | 90 | Speed at which it ends |
| `arsenal_slide_boost` | 160 | The starting push |
| `arsenal_slide_friction` | 220 | Speed lost a second |
| `arsenal_slide_carve` | 2.5 | Speed gained per degree the view turns |
| `arsenal_slide_sweet` | 180 | The hardest turn that counts, degrees a second |
| `arsenal_slide_carvetime` | 1.2 | Mode 2: seconds of carving a slide gets each time it touches down |
| `arsenal_slide_max` | 600 | Top speed on the ground |
| `arsenal_slide_turn` | 150 | How fast the slide follows the view, degrees a second |
| `arsenal_slide_slope` | 1 | Share of gravity's pull along a slope |
| `arsenal_slide_accel` | 0 | Mode 1 only: acceleration from the move keys (off) |
| `arsenal_slide_view` | 10 | Eye height in a slide |

These values were found good in play on 2026-12-13.

## Open

- The slide sound did not always play in mode 1; not confirmed fixed.
- Smoother still is possible only by steering with the strafe keys alone, which turns weakly.
- Not taken from other games yet: a slide charge that runs out, a visual effect.

## Move keys in a slide (2026-12-14)

In mode 2 the engine treats the slider as a player in the air and speeds them up toward any held
move key, to running speed at most. With forward held that kept a slide alive for ever at running
speed. Taking the push away each move fixed that but made the slide jerky, because the slider's own
screen expects the push. So the push stays, and the slide keeps a second figure: the speed it would
have without the keys. The slide ends when that figure falls below `arsenal_slide_end`. After a
slide has run out with crouch still held, no new slide starts until crouch is let go (a hop counts).
With forward held, a slide therefore does not drop below running speed while it lasts, and it lasts
exactly as long as it would without the key. Carving still extends it; the keys held against the
slide still brake it.

## Guns that do not slide (2026-12-14)

A player firing the Spin-up cannot slide: a slide does not begin while its fire button is held, and
one under way ends when it starts firing. With fire let go the slide works as with any gun.

## Carving runs out; a hop renews it (2026-12-14)

Holding crouch and weaving left and right used to carry a slide for as long as the player liked.
Now turning adds its full speed for `arsenal_slide_carvetime` seconds after the slide touches down
(1.2; the push fades to nothing over the last third of that time). After that only the slide's
slowing is left, so it ends in about another second and a half. A hop out of the slide keeps the
speed, and the landing starts the time again: going on takes carving AND hopping, never crouch
alone. `0` turns the limit off. Mode 1 is not limited.
