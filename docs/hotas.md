# Flight stick / HOTAS (issue #19)

The game reads Xbox controllers only. A flight stick, throttle or pedals that SDL has no gamepad mapping for (every
HOTAS) is read as a plain joystick by `src/common/hotas.cpp` and added to one player's controller report
(`hotas_player` 1-4; 0 = off, the default). It works beside a pad, keyboard and mouse on the same port (the larger
stick deflection wins, buttons add). Pads that SDL does know (Xbox, PlayStation, Switch, the Flydigi Vader) stay on the
normal controller path and are never taken by this.

## Status: not tested on real hardware

No HOTAS was available. Tested: the mapper with synthetic readings and the whole path on SDL virtual joysticks (a
stick and a throttle device, hot-unplug, settings round trip): `tools/test_hotas.ps1`. Open: whether Windows' game
input (the runtime reads joysticks through SDL's WGI driver; DirectInput and Raw Input are off, as for pads) lists the
reporter's device. If a stick does not show up, the log has no `hotas: stick found` line; ask for the log and the
device model. The next step then is enabling SDL's DirectInput or Raw Input driver for sticks (it needs a check
against duplicate pads, see `work/codex_hotas_plan.md`).

## Setting up

1. Set **Flight stick / HOTAS** to a player in the launcher (or `hotas_player = 1`).
2. Start the game and move each axis and press each button once, then read the log (`logs\crimsonskies_NNN.log`):
   `hotas: stick found: <name> (vid:pid), 4 axes, 12 buttons, 1 hats`, then `hotas: stick axis 3 moved (0 to 32767)`
   and `hotas: stick button 5 pressed`. Numbers are zero-based and differ per device and driver.
3. Write what you found into settings.toml's `[hotas]` table.

Defaults: stick X / Y (axes 0 and 1) steer (left stick: forward = nose down, as on a pad), axis 2 (twist or rudder)
rolls (right stick X). Buttons: 0 = RT (guns), 1 = LT, 2 = Y (boost), 3 = B (brake), 4 = A, 5 = X, 6 = black,
7 = white, 8 = Start, 9 = Back. The first hat is the d-pad.

## The `[hotas]` table

```toml
[hotas]
device = "X52"          # part of the stick's name; empty = the first joystick that is not a gamepad
device2 = "Throttle"    # a second device (separate throttle or pedals); empty = none (or the next joystick)
hat_device = 1          # which device's hat is the d-pad: 1, 2, or 0 for none

[hotas.axes.ry]         # lx ly rx ry (sticks) or lt rt (a lever or pedal: one end 0, the other 255)
device = 2              # 1 = the stick, 2 = the second device
axis = 0                # zero-based; -1 unbinds
invert = false
min = -32768            # calibration: raw reading at one end, the middle, the other end
center = 0
max = 32767

[hotas.buttons]         # replaces the default buttons whole when present
rt = [0]                # a, b, x, y, black, white, lt, rt, up, down, left, right, start, back, l3, r3
y = ["2:1"]             # "device:button" for the second device
```

`ry` is the game's speed (right stick up/down). A throttle lever there works as a deflection (forward = speed up,
centre = hold), not as an absolute throttle: the game has no absolute throttle input. The dead zone
(`hotas_deadzone`, 8%) is cut off and rescaled on the four stick axes. Pedals can drive `rx` (roll) or `lx`.
Rumble is not sent to sticks.

## Not done

- A calibration or "press the axis" screen in the launcher: the log lines stand in for it.
- Several sticks for several players: one `hotas_player`.
- DirectInput / Raw Input backends (see above).
- The game's own maneuver sequences on single buttons are keyboard-only (`[controls]`); on a stick use the pad's
  buttons.
