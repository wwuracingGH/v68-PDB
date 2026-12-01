# PDB Rev A bench test

Bring-up procedure for the partly populated Rev A board, using the `HW_TEST` firmware build.

**Wired on this board:** DAC53608, CH0 (12 V and 5 V rails), CH5, CH7 (fans), one CAN transceiver, one WS2812, shutdown tap level shifters.
**Not wired:** CH1–CH4, CH6, CH8 (pump), LV charge path, lamp check. Their enable pins still toggle, but there's nothing to measure on them.

**Rev A DAC swap:** VOUTH drives CH5's current limit and VOUTG drives CH6's. The firmware handles this in `dac_vout_map[]` ([channel_control.c](Core/Src/channel_control.c)). Step 2.4 checks it.

## Setup

| | |
|---|---|
| Firmware, Windows | Install STM32CubeProgrammer (accept the ST-LINK driver), ST-Link on SWD, then double-click `tools\flash_hwtest.bat`. It flashes the prebuilt `tools/firmware/v68pdb_hwtest.hex` |
| Firmware, Linux | ST-Link on SWD, then `make hwtest`: builds the test firmware and flashes it. `make flash` does the same for the normal firmware. After changing the firmware, `make hwtest-hex` refreshes the prebuilt .hex for Windows testers; commit it |
| PC, Windows + Kvaser | Install the Kvaser driver package and Python 3 (3.12+) from python.org, then double-click `tools\pdb_hwtest.bat`. It installs python-can the first time (needs internet once), picks the first real Kvaser and finds the bitrate. The `definitions` submodule isn't needed |
| PC, Linux | `pip install python-can`, `sudo ip link set can0 up type can bitrate 500000` (250000 for CAN2), then `python3 tools/pdb_hwtest.py` |
| Bitrate | CAN1 (PA11/PA12) is 500 kbit/s, CAN2 (PB5/PB13) is 250 kbit/s (`can.h`). With the Kvaser the console finds it by itself |
| Equipment | Bench PSU with current limit, DMM, scope, electronic load or power resistors |

The console finds the PDB, prints the self-test, then gives you a `pdb>` prompt. Every command below is typed there (`help` lists them). Channel changes, shutdown-tap changes and shutdown events print by themselves. `watch` prints every frame and `status` shows the latest logged currents.

What the test firmware does differently from the normal build:
- **Channels stay off at boot.** There's no automatic startup sequence. Turn channels on with `ch`, or run the real sequence with `startup`.
- At boot the LED shows red, green, blue, white, then blue while the self-test runs, then the result: **green** = pass, **red** = DAC problem, **yellow** = no CAN bus with a working transceiver.
- It sends a heartbeat (`0x3F1`) every 500 ms on both buses with channel states, shutdown pin levels and uptime.
- Everything else runs as normal: current logging, shutdown logging, param change/request, flash save, LV charge logic.

---

## 0. Power-up and clock

- [ ] PSU at 12 V with the current limit at ~0.5 A. Record idle current: ______ mA
- [ ] The LED colour walk starts within ~1 s.
  - If it doesn't, the firmware may be stuck in `sys_clk_init()`. It waits forever for the 16 MHz oscillator on PH0 (`HSERDY`). Halt in the debugger to check, and probe PH0 with a scope.
- [ ] `selftest` shows `sysclk=250 MHz`.

> **LV charge gotcha:** if the charge-voltage sense (PA6) sees more than 14.0 V for 1 s, `LV_Charge_Task` turns every channel off and closes the charge path. The heartbeat then shows `charging=1`. Keep the supply under 14 V unless you are testing that path.

## 1. WS2812

- [ ] The boot walk is **red → green → blue → white**, in that order.
  - Red and green swapped means a byte-order problem: the driver sends GRB.
  - Random colours or flicker point to the data level: 3.3 V data into a 5 V LED is marginal (VIH = 3.5 V). Timing is the other suspect: on PC12, a `0` bit is 0.31 µs high and a `1` bit is 0.78 µs high, on a 1.25 µs period.
- [ ] `led 255 0 0`, `led 0 255 0`, `led 0 0 255` and `led 0 0 0` each give the matching colour, or off. Brightness is scaled to 25 % (`ADR_LED_BRIGHTNESS`).

## 2. DAC53608 (I2C1, PB6 SCL / PB7 SDA, address 0x49 on Rev A: A0 is on VDD)

### 2.1 Self-test
- [ ] `selftest` → `ack=1 id_ok=1 pattern_fail=0x00 apply_fail=0x00`, status `0x03xx` (ID 0x0C in bits 11:6)

| If you see | Meaning |
|---|---|
| `ack=0`, `other_i2c=0x48–0x4B` | A0 strap doesn't match `dac_addr`: 0x48 = A0 on AGND, 0x49 = on VDD, 0x4A = on SDA, 0x4B = on SCL. Fix the strap or `dac_addr` |
| `ack=0`, `other_i2c=0x47` | The DAC is alive (it ACKs the 0x47 broadcast address) but answers at none of 0x48–0x4B. A0 is probably floating or open. Firmware built before 2026-12-01 always stops at 0x47, so reflash before you trust this |
| `ack=0`, `other_i2c=0xFF` | Bus stuck low: missing pull-ups, or SDA/SCL shorted |
| `ack=0`, `other_i2c=0x00` | Nothing answers: check DAC VDD, and whether SDA/SCL are swapped |
| `ack=1`, `pattern_fail` on every pin | Writes or reads of the data registers fail. Use 2.2 to see whether the voltages move |

The pattern test skips VOUTA/B, because the rails are live, and any pin whose channel is on.

### 2.2 Every pin, raw
Raw writes bypass the channel mapping. Measure at the DAC pin **and** at the ILIM net it should reach. First measure VREFIN: ______ V. The table assumes 3.3 V.

> **VOUTA/B set the live 12 V / 5 V rail limits.** Do them with no load on the rails, and finish with `dacapply`.

| Pin | Should reach | `dac <pin> 0` | `256` (0.825 V) | `512` (1.65 V) | `768` (2.475 V) | `1023` (3.297 V) |
|---|---|---|---|---|---|---|
| A | 12 V rail ILIM | | | | | |
| B | 5 V rail ILIM | | | | | |
| C | CH1 ILIM | | | | | |
| D | CH2 ILIM | | | | | |
| E | CH3 ILIM | | | | | |
| F | CH4 ILIM | | | | | |
| G | **CH6** ILIM | | | | | |
| H | **CH5** ILIM | | | | | |

- [ ] Each reply shows `readback` equal to the code you sent.
- [ ] VOUT = code / 1024 × VREFIN, within ±1 %.
- If the readback is right but the pin sits at ~0 V, the pin is still powered down. Check the `config` value in the reply: bit n = VOUTn powered down. If the wrong bit is clearing, the PDN bit order is reversed from what the code assumes.

### 2.3 Restore
- [ ] `dacapply` → `fail mask=0x00 config=0x0000`

### 2.4 Logical mapping (the Rev A swap)
This goes through the real path: param → `efuse_cur_ctrl()` → `dac_vout_map[]`.
- [ ] `param set CH5_LIMIT 600` → reply `value=600`. **VOUTH** = 1.93 V, VOUTG unchanged.
- [ ] `param set CH6_LIMIT 300` → **VOUTG** = 0.97 V, VOUTH unchanged.
- [ ] `param set 12V_LIMIT 100` → VOUTA = 0.32 V. `param set 5V_LIMIT 100` → VOUTB = 0.32 V.
- [ ] Put them back: `param set CH5_LIMIT 0`, then the same for `CH6_LIMIT`, `12V_LIMIT` and `5V_LIMIT`. Or run `defaults`.

## 3. CH0, 12 V and 5 V rails (TPS25921, always on, limits on VOUTA / VOUTB)

- [ ] No load: 12 V rail ______ V, 5 V rail ______ V
- [ ] Before tripping a rail, check that the MCU isn't powered from it.
- [ ] Limit sweep. Set the code with `param set 12V_LIMIT <code>` (or `5V_LIMIT`), ramp the e-load until the eFuse limits, then record the current. `flash_defaults.h` still has TODO limits (all code 0). This table is where the real defaults come from.

| Code | 12 V trip (A) | 5 V trip (A) |
|---|---|---|
| 0 | | |
| 256 | | |
| 512 | | |
| 768 | | |

- [ ] Put both back to their defaults afterwards.

## 4. CH5 (EN PB0, IMON PA0, limit on VOUTH)

### 4.1 Switching
- [ ] `ch 5 on` → output ≈ input voltage, and the heartbeat shows `on=CH5`.
- [ ] `ch 5 off` → output ≈ 0 V.

### 4.2 Current sense (calibrates `IMON_V_PER_A_PER_OHM`, still TODO in `sys_params.h`)
Load CH5 at a few currents. `adc` prints the CH5 counts, the pin voltage and the firmware's mA.

| DMM current (A) | `adc` CH5 pin mV | firmware mA | 0x302 CH5 (A) |
|---|---|---|---|
| | | | |
| | | | |
| | | | |

- [ ] Actual V/A = pin mV / 1000 / A = ______. Firmware assumes **0.3794 V/A** (R_IMON 4.3 k). If they differ, update the constant.
- [ ] `param set CH5_LOGGED 0` → CH5 in 0x302 goes to 0.000. Then `param set CH5_LOGGED 1`.

### 4.3 Current limit
Expected trip from `sys_params.h`: I = 5.891 − 1.7905 × V_DAC, where V_DAC = code/1024 × 3.3 V. Start low so the first trip is gentle.

| `param set CH5_LIMIT` | Expected | Measured trip |
|---|---|---|
| 900 | 0.70 A | |
| 800 | 1.28 A | |
| 512 | 2.94 A | |

- [ ] If the trip doesn't move with the code, recheck 2.4: the limit is landing on the wrong pin.
- Note: the comments disagree on the range. `pdb.csv` and `flash_defaults.h` say code 0 ≈ 2.8 A; the `sys_params.h` formula gives 5.89 A. This test settles which is right.

## 5. CH7, fans (EN PB2, INA240 on PA2, PWM on PB3)

- [ ] `ch 7 on` / `ch 7 off` → output follows.
- [ ] Current sense: load CH7 and compare `adc` CH7 with the DMM. Expect 50 mV/A at the pin (16.1 mA/count), and ~0 counts at 0 A.

| DMM current (A) | CH7 pin mV | firmware mA |
|---|---|---|
| | | |

- [ ] PWM: `param set FAN_PWM 0`, then `25`, `50` and `100`. Scope PB3, or the fan PWM pin on the connector: 1 kHz, matching duty. Record whether the connector side is inverted: ______
  - Boot duty is 0 % no matter what FAN_PWM is saved as. `pwm_init()` doesn't apply the setting, so the first `param set` is what turns it on.
  - PB3 is also SWO. If the debugger has SWV/trace enabled, turn it off.
  - `FAN_FREQ_PWM` has no runtime effect yet (TODO in `control.c`).

## 6. Bus voltage and current (PA5, PA4), if populated

- [ ] `adc` BUS_VOLT vs DMM at the input: ______ / ______ V. Scaling is ÷7.5 divider, 6.04 mV/count.
- [ ] BUS_CUR at no load ≈ 2048 counts (zero is half scale). With a known total load: ______ A vs DMM ______ A.
- [ ] `PD_Status` (0x300) voltage and current agree.

## 7. CAN

- [ ] `selftest` CAN lines. On the populated bus, expect `NO_ACK` with nothing else connected, or `OK` with the adapter at the right bitrate. On the empty bus, `NO_XCVR`/`BUS_OFF` is expected.

| Result | Meaning |
|---|---|
| `OK` | Another node ACKed. The bus works |
| `NO_ACK` | The frame comes back through the transceiver but nobody ACKs. The transceiver is fine: connect the adapter, or check its bitrate |
| `NO_XCVR` | Bit errors: TX never shows up on RX. Check transceiver power, the standby/S pin, and TXD/RXD routing |
| `BUS_ERR` | Stuff/form/CRC errors: bitrate mismatch, noise or termination |

- [ ] Termination: CANH–CANL resistance with power off = ______ Ω (60 Ω with both ends terminated, 120 Ω with one).
- [ ] `watch` shows the heartbeat at 2 Hz.
- [ ] `PD_Status` / `PD_LowChannels` / `PD_HighChannels` at 10 Hz on **CAN2 only** (`adc_dma.c`), and `ShutdownTap` frames on **CAN1 only** (`shutdown_log.c`). If your transceiver is on CAN1, you won't see the 10 Hz logs, but `adc` gives the same readings.
- [ ] `param get CH5_LIMIT` → `Param_Reveal` comes back.
- [ ] `param set 0x7F 1` (unknown ID) → `Param_Reveal` with the error flag.
- [ ] `canstat` → TEC=0 and REC=0 on the populated bus, with the adapter connected.

## 8. Shutdown taps (level shifters → EXTI)

The firmware treats **pin high = shutdown active**: a rising edge logs "ACTIVE" and a falling edge logs "cleared". For each tap, drive the input with 0 V and then with the tap voltage (12 V). Watch `pins_high` / `tracked` in the heartbeat, and the `ShutdownTap` frames on CAN1.

| Tap | MCU pin | 0 V in → pin | 12 V in → pin | `tracked` follows | 0x308 on each edge |
|---|---|---|---|---|---|
| CP_ESTOP | PC6 | | | | |
| BSPD | PC7 | | | | |
| BOTS | PD2 | | | | |
| R_ESTOP | PB8 | | | | |
| LVBB | PC11 | | | | |
| L_ESTOP | PB14 | | | | |
| I_SWITCH | PB15 | | | | |

- [ ] Polarity: in the car, a healthy (closed) loop puts 12 V on the tap. If your shifters are non-inverting, a healthy loop then reads as "shutdown active", which is backwards. Record which way they go and decide on a fix: invert in firmware, or swap the EXTI callbacks.
- [ ] Power up with one tap already at 12 V → `tracked` shows it straight away. This branch seeds the state from the pin levels at task start.
- [ ] Flick a mechanical switch on a tap a few times, then run `sd`: `dropped=0`, and `tracked` equals `pins_high` once it settles.

## 9. Startup sequence

Default delays: CH1 0 ms, CH2 100, CH3 200, CH4 450, CH5 700. CH6, CH7 and CH8 never start.
- [ ] `param set CH7_DELAY 300`, then `alloff`, then `startup`. Scope the CH7 and CH5 outputs: CH7 comes up at 300 ms and CH5 at 700 ms. The reply arrives when the sequence finishes.
- [ ] `param set CH7_DELAY 65535` to put it back.

## 10. Flash persistence

- [ ] `param set FAN_PWM 42 --save`
- [ ] `reset`. The LED walk runs again.
- [ ] `param get FAN_PWM` → 42
- [ ] `defaults --save` → `save rc=0`, which puts the defaults back in flash.

---

## Protocol reference

Command frames go to `0x3F0`, accepted on either bus. Replies come back on `0x3F1`, on the same bus. All frames are 8 bytes, little endian.
- OK reply: `[op][frame idx][payload 6]`
- Error reply: `[op | 0x80][err][payload]`. err: 1 = bad args, 2 = I2C failed, 3 = read-back mismatch, 4 = unknown op.

| Op | Name | Args | Reply payload |
|---|---|---|---|
| 0x00 | ping | | uptime ms u32 |
| 0x01 | selftest | | 3 frames: DAC / CAN / summary (decoded by the script) |
| 0x10 | ch | ch 1–8 (9 = LV charge path), 0/1 | channel states, charge path |
| 0x11 | alloff | | channel states, charge path |
| 0x12 | startup | | channel states, after the sequence |
| 0x20 | dac | pin 0–7 (A–H), code u16 | pin, readback u16, DEVICE_CONFIG u16 |
| 0x21 | dacreg | register | register, raw u16 |
| 0x22 | dacapply | | fail mask (PDB_DAC_t bits), DEVICE_CONFIG u16 |
| 0x30 | led | idx (0xFF = all), r, g, b | |
| 0x40 | adc | | 4 frames × 3 raw u16: CH1-3, CH4-6, CH7 CH8 BUS_CUR, BUS_VOLT CHARGE |
| 0x50 | sd | | pin levels, tracked state u16, dropped u16 |
| 0x60 | canstat | | frame per bus: PSR low byte, TEC, REC, INIT, rx dropped u16 |
| 0x70 | defaults | 1 = also save | DAC fail mask, save rc |
| 0x7E | heartbeat | (PDB → PC, 2 Hz) | channel states, pin levels, tracked, charging, uptime s u16 |
| 0x7F | reset | | then `NVIC_SystemReset()` |

Bit orders: channel states bit n = CH(n+1). Shutdown bit n is CP_ESTOP, BSPD, BOTS, R_ESTOP, LVBB, L_ESTOP, I_SWITCH, in that order.

## Without a CAN adapter (debugger only)

- `hwt_report` holds the self-test results as named fields. Add it to Live Expressions or a watch.
- `hwt_dbg` is a command mailbox using the same bytes as the CAN frames. Halt, fill `cmd`, set `go = 1`, then resume. The replies land in `reply[0..n_reply-1]`. In GDB, for `ch 5 on`:

```
set var hwt_dbg.cmd[0] = 0x10
set var hwt_dbg.cmd[1] = 5
set var hwt_dbg.cmd[2] = 1
set var hwt_dbg.go = 1
continue
```
