# Card tester interrupt sketch

This sketch controls the bending and releasing valves of the smart-card tester.
It reads single-character commands over the serial port, drives the two valve
outputs, monitors the door interlock and end switch, and reports the machine
state over serial.

The sketch is in [`card_tester_interrupt.ino`](./card_tester_interrupt.ino).
Its board pin assignments are in [`pins_arduino.h`](./pins_arduino.h) and
[`pins_controllino.h`](./pins_controllino.h), and command/state characters are
in [`tester_constants.h`](./tester_constants.h).

## Hardware and pin levels

### Standard Arduino pin map

| Signal | Pin | Mode | Active level | Meaning |
| --- | ---: | --- | --- | --- |
| `PIN_FORWARD` | 5 | Output | HIGH | Energizes the forward/bending valve |
| `PIN_BACKWARD` | 4 | Output | HIGH | Energizes the backward/releasing valve |
| `PIN_CLOSED` | 3 | `INPUT_PULLUP` | LOW | Door is closed and operation is permitted |
| `PIN_SWITCH` | 2 | `INPUT_PULLUP` | LOW | End switch is pressed; stop motion |

### Controllino Mini pin map

When compiled for the Controllino Mini, the sketch uses these Controllino
aliases:

| Signal | Controllino alias | Arduino digital pin | Controllino function |
| --- | --- | ---: | --- |
| `PIN_FORWARD` | `CONTROLLINO_D2` | 6 | Relay output 2 |
| `PIN_BACKWARD` | `CONTROLLINO_D0` | 4 | Relay output 0 |
| `PIN_CLOSED` | `CONTROLLINO_IN0` | 2 | External interrupt 0 |
| `PIN_SWITCH` | `CONTROLLINO_IN1` | 3 | External interrupt 1 |

The Controllino aliases above are defined by the
[CONTROLLINO library](https://github.com/CONTROLLINO-PLC/CONTROLLINO_Library).
The selected `D2` and `D0` aliases resolve to the Mini's relay output pins;
verify the physical relay terminal labels and the board revision before
wiring.

Both inputs use the internal pull-up resistor. Wire each switch so it connects
its input to ground when active:

- Door closed: `PIN_CLOSED` is LOW. Opening the door lets the input go HIGH.
- End switch pressed: `PIN_SWITCH` is LOW. Releasing it lets the input go HIGH.

The end-switch signal must be wired for **active LOW**. Do not treat it as
active HIGH. Confirm the input levels with the machine disconnected from valve
power before operating it.

On the standard Arduino map, the output pins are logic-level controls. Use
suitable valve-driver hardware; do not connect solenoids directly to Arduino
pins. On the Controllino Mini map, the outputs are assigned to the listed
relay outputs. Confirm relay contact ratings, isolation, and valve load
compatibility before connecting the valves.

To select the board, choose **Controllino Mini** in the Arduino IDE or the
corresponding CLI board target. The Controllino board package defines
`CONTROLLINO_MINI`; that macro makes the sketch include
[`pins_controllino.h`](./pins_controllino.h). Other builds include
[`pins_arduino.h`](./pins_arduino.h). The Controllino board package and library
must be installed for that target.

## Startup and safety behavior

During `setup()`, serial starts at 9600 baud, the two inputs and outputs are
configured, and both valve outputs are set LOW before interrupts are attached.
There is no startup valve pulse. Initial state is `STOPPED`; the first loop
reports it (or reports `DOOR_OPEN` if the door input is open).

Both board maps assign the inputs to external interrupt pins. The sketch
attaches `stop_running()` to each input using `CHANGE`, so the handler runs on
either edge. The main loop also checks both inputs continuously as a secondary
software check. For Controllino Mini, `CONTROLLINO_IN0`/`CONTROLLINO_IN1` map
to Arduino digital pins 2/3, which support the standard external interrupt
API.

When the door is open, both outputs are set LOW and the state becomes
`DOOR_OPEN`. No movement command can energize a valve while `PIN_CLOSED` is
HIGH.

When the end switch becomes pressed during forward movement, both outputs are
set LOW and the state becomes `UP`. If it is pressed during backward movement,
both outputs are set LOW and the state becomes `DOWN`. These position states
are inferred from the direction of travel; this sketch does not read separate
up/down limit switches.

If the end switch remains pressed after the machine has stopped at a known
endpoint, a command to move away from that endpoint is allowed:

- `DOWN` permits forward movement away from the pressed switch.
- `UP` permits backward movement away from the pressed switch.

While this release motion is underway, the still-pressed end switch does not
stop it again. As soon as the switch releases, normal end-switch monitoring
resumes. If the end switch is already pressed at startup and the endpoint
cannot be inferred, both movement directions are rejected until the switch
releases.

The interrupt handler does not write to serial. State messages are sent by the
main loop, when the state changes or when a state request is received.

> **Safety note:** This is application-level control logic, not a certified
> emergency-stop system. The door input and software must not replace an
> independent, appropriately rated safety circuit that removes actuator power.
> Test the interlocks and valve drivers with the machine secured before
> enabling normal operation.

## Serial protocol

Serial settings are **9600 baud, 8 data bits, no parity, 1 stop bit**. The
controller sends one command character. Line endings and other unrecognized
characters are ignored. The sketch reads one serial byte per loop iteration.

### Commands

| Character | Constant | Behavior |
| --- | --- | --- |
| `1` | `COMMAND_FORWARD` | Energize the forward valve; bend the card |
| `2` | `COMMAND_BACKWARD` | Energize the backward valve; release the card |
| `0` | `COMMAND_STOP` | Set both valve outputs LOW and report the resulting stopped/safety state |
| `3` | `COMMAND_RESET` | Alias for backward movement |
| `5` | `COMMAND_RESET_UP` | Alias for forward movement |
| `4` | `COMMAND_GET_STATE` | Report the current state without changing the commanded movement |

The forward and backward commands are accepted even if the machine is not at
the expected endpoint when the end switch is released. When the end switch is
pressed, only the direction away from the known endpoint is accepted. A command
rejected by these interlocks does not start a valve.

### State messages

Each state is sent as one character followed by a line ending. State messages
are sent only when the state changes, except that command `4` always requests
a report.

| Character | Constant | Meaning |
| --- | --- | --- |
| `u` | `STATE_UP` | Forward motion reached the end switch |
| `d` | `STATE_DOWN` | Backward motion reached the end switch |
| `f` | `STATE_MOVING_FORWARD` | Forward/bending valve is active |
| `b` | `STATE_MOVING_BACKWARD` | Backward/releasing valve is active |
| `s` | `STATE_STOPPED` | No motion is commanded |
| `o` | `STATE_DOOR_OPEN` | Door interlock input is open |
| `x` | `STATE_UNKNOWN` | Unknown/initial state constant; setup initializes to stopped |

The `UP` and `DOWN` names describe the direction-associated endpoint inferred
when the shared end switch stops movement. They do not prove the physical
position independently.

## Implementation overview

- `is_valid_command()` filters incoming bytes against the command constants.
- `perform_command()` maps accepted commands to stop or movement actions.
- `move_forward()` and `move_backward()` check the door and end-switch
  conditions, switch the opposite valve off, then energize the requested valve.
- `stop_running()` is used by both input interrupts and the main loop. It
  de-energizes both outputs when an interlock is active and updates the state.
- `loop()` processes an available serial byte, rechecks interlocks, and emits
  state changes.

The sketch uses one shared end switch; it does not read separate up/down
position switches. Its `UP` and `DOWN` states are inferred from the direction
of movement when that shared switch is pressed.
