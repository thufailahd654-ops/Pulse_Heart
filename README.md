# pulseHeart ❤️

**An LED heart that beats with your real heartbeat, built with a MAX30003 ECG chip and an ESP32.**

A live ECG monitor, a 28-LED heart and a hospital-style web dashboard, all built on a perfboard.

![The finished build: 28 LEDs, the ESP32 and the screen](images/finished-build.jpg)

![ESP32](https://img.shields.io/badge/board-ESP32%20DevKitC%20v4-blue)
![ECG](https://img.shields.io/badge/ECG-MAX30003-red)
![Arduino](https://img.shields.io/badge/Arduino%20IDE-2.x-00979D)
![Status](https://img.shields.io/badge/status-working-brightgreen)

> [!WARNING]
> This is a hobby and learning project, not a medical device. Do not use it for self-diagnosis. Whenever the electrodes are in contact with your body, power the ESP32 from a power bank or a laptop that is running on battery. Do not power it from anything that is plugged into the mains.

---

## Table of contents

- [About](#about)
- [Features](#features)
- [Specifications](#specifications)
- [How it works](#how-it-works)
- [Hardware](#hardware)
- [Software](#software)
- [Wiring](#wiring)
- [Building the LED heart](#building-the-led-heart)
- [Electrode placement](#electrode-placement)
- [Getting started](#getting-started)
- [Troubleshooting](#troubleshooting)
- [Code overview](#code-overview)
- [Demo](#demo)
- [What we learned](#what-we-learned)
- [Roadmap](#roadmap)
- [Repository structure](#repository-structure)

---

## About

Pretty much all ‘heartbeat’ LED projects you’ll find online are faking it. They run a timer and blink the LEDs on some fixed interval, so there’s absolutely nothing ‘live’ about those projects. We wanted the LED heart to actually be controlled by a real heartbeat.

pulseHeart samples the minute electrical pulse your heart emits for each beat with three ECG electrodes, converts it to a useful signal with a medical grade ECG IC and then drives a 28-LED heart display in time with your heartbeat using an ESP32. The live ECG is also displayed on a 1.8” TFT and streamed via Wi-Fi to any nearby phone or laptop, similar to the display seen in a hospital environment.

Since the signal is real, your heart can essentially ‘control’ the device. Exercise to increase your heart rate and the LEDs will reflect this, as will the displayed BPM count.

## Features

- ❤️ **Real heartbeat, not a timer.** The LEDs flash on every R peak picked up by the ECG electrodes.
- 💡 **28-LED “lub-dub” heart** driven by one IRLZ44N MOSFET, with 20 kHz PWM so it looks smooth on phone video.
- 📈 **Live ECG on a 1.8" TFT** with a big BPM readout and a sweeping, hospital-monitor style trace.
- 📱 **Wi-Fi dashboard** on any phone or laptop browser. The ESP32 runs its own hotspot, so no router or app is needed.
- 🧪 **Three firmware modes** (simulated ECG, chip self-test and real ECG) so every part can be built and tested step by step.
- 🌙 **Idle breathing glow** when there’s no signal, and an auto-scaling trace on both the TFT and the dashboard.

## Specifications

| Parameter | Value |
|---|---|
| ECG front end | MAX30003 (on the MAX30003WING board), single lead |
| ADC resolution | 18-bit, about 15.5 effective bits |
| Sample rate | 128 samples per second |
| Filters | 0.5 Hz digital high-pass, 40 Hz digital low-pass |
| Heart rate range | 30 to 220 BPM (270 ms refractory period) |
| Beat detection | Software R-peak detector on the ESP32 (chip detector also available) |
| LED heart | 28 red LEDs, 5 V, about 9 mA each, driven by one IRLZ44N MOSFET |
| LED PWM | 20 kHz, 10-bit, so phone cameras see no flicker |
| Local display | 1.8" ST7735 TFT, 160 × 128, BPM + sweeping ECG trace |
| Remote display | Web dashboard over Wi-Fi (WebSocket), no app needed |
| Power | USB power bank (battery only while electrodes are on the body) |

## How it works

![pulseHeart block diagram](images/block-diagram.png)

The project breaks down into three stages, each with its own job.

1. **Signal capture.** Three disposable sticky electrodes pick up the heart’s electrical signal, which is only about 1 millivolt. The ECG cable plugs into the MAX30003WING through its 3.5 mm jack. The MAX30003 boosts that tiny signal, cleans it up and turns it into 18-bit numbers, 128 of them every second. It keeps them in a 32-sample buffer (FIFO) and pulls its INTB pin low when there’s data ready for the ESP32 to collect.
2. **Processing.** The ESP32 reads samples via SPI and identifies the prominent R peak for each beat, and the interval between two peaks gives the heart rate. It simultaneously updates the TFT display and serves the web dashboard over Wi-Fi.
3. **Output.** Each sensed beat triggers a “lub-dub” flash on the LED heart (switched via a MOSFET). Each sample is rendered on the TFT and transmitted via a WebSocket to the browser, where it is re-plotted on a green, hospital-monitor style display.

## Hardware

| Qty | Part |
|---|---|
| 1 | MAX30003WING ECG expansion board |
| 1 | ESP32 DevKitC v4 |
| 1 | 3-lead ECG cable with a 3.5 mm plug and snap ends (often sold as part of AD8232 ECG sensor kits, which also include a few pads) |
| 1 pack | Disposable Ag/AgCl wet-gel ECG electrodes, 50 mm, snap type |
| 1 | 1.8" TFT display, ST7735, 160 × 128 SPI |
| 28 + spares | 5 mm red LEDs, diffused |
| 28 | 330 Ω resistors, ¼ W (one per LED) |
| 1 (2 optional) | IRLZ44N logic-level N-channel MOSFET (a second one for a two-zone heart) |
| 1 + 1 | 100 Ω and 10 kΩ resistors for the MOSFET gate |
| – | Perfboard 7 × 9 cm, male header strips, jumper wires and hookup wire |
| 1 | USB power bank and a micro-USB data cable |
| – | Alcohol swabs for skin preparation |

## Software

- [Arduino IDE 2](https://www.arduino.cc/en/software) with the **esp32 by Espressif Systems** board package (board: *ESP32 Dev Module*)
- **Adafruit ST7735 and ST7789 Library** (installs Adafruit GFX with it)
- **WebSockets** library by Markus Sattler
- Any web browser on a phone or laptop for the dashboard

## Wiring

The MAX30003WING and the TFT share the same SPI clock (GPIO18) and data-out (GPIO23) lines. Each has its own chip-select pin, so the ESP32 talks to only one at a time.

| Function | ESP32 pin | Module pin | Connected part |
|---|---|---|---|
| Power 3.3 V | 3V3 | H1-2 (3V3) | MAX30003WING |
| Ground | GND | H1-4 (GND) | MAX30003WING |
| SPI clock | GPIO18 | H1-11 (SCK) | MAX30003WING + TFT SCK |
| SPI data out | GPIO23 | H1-12 (MOSI) | MAX30003WING + TFT SDA |
| SPI data in | GPIO19 | H1-13 (MISO) | MAX30003WING only |
| ECG chip select | GPIO5 | H3-8 (SSEL) | MAX30003WING |
| ECG interrupt | GPIO4 | H3-7 (INTB) | MAX30003WING |
| TFT chip select | GPIO26 | CS | 1.8" TFT |
| TFT data/command | GPIO27 | A0 / DC | 1.8" TFT |
| TFT reset | GPIO33 | RESET | 1.8" TFT |
| TFT power + backlight | 3V3 | VCC, LED | 1.8" TFT |
| LED heart switch | GPIO25 | Gate (via 100 Ω) | IRLZ44N MOSFET |
| LED heart power | 5V | 5 V rail | 28 LEDs via 330 Ω |
| Optional second LED zone | GPIO17 | Gate (via 100 Ω) | Second IRLZ44N |

> [!TIP]
> **Finding the pins on the MAX30003WING.** The MAX30003WING doesn’t have pin labels on it as it is designed to be stacked on a Feather style board. If you look at the module with the white Pmod socket at the top and the 3.5 mm jack at the bottom, then the left header (H1) has 16 pins and the right header (H3) has 12, with pin 1 on both being the top pin. Figure 1 of the MAX30003WING datasheet shows this. All other pins on the MAX30003WING, along with the Grove and Pmod ports, are left unconnected.

![Complete pulseHeart wiring](images/wiring-diagram.png)

The MAX30003WING was placed on the left side of the breadboard with the ESP32 placed on the right. There were seven connections between the two boards: 3V3, GND, the four SPI pins and INTB. Keep these wires short. We found that long SPI connections caused most of our failed read-backs.

![MAX30003WING and ESP32 on a breadboard](images/breadboard.jpg)

![The complete setup: breadboard, LED heart perfboard and the three ECG electrodes](images/complete-setup.jpg)

## Building the LED heart

Now we should probably take a closer look at the LED heart, as it is the only portion of the circuit drawing a respectable amount of current.

![LED heart driver: 28 LEDs switched by one IRLZ44N MOSFET](images/led-driver.png)

Each LED has its own 330 Ω series resistor connected between 5 V and the long (+) anode of the LED. The 28 short (−) cathodes are all joined together and connected to the drain (middle leg) of the MOSFET. The source (right-hand leg) is connected to ground and the gate (left-hand leg) is connected to GPIO25 via a 100 Ω series resistor. A 10 kΩ resistor from gate to ground ensures the MOSFET is turned off whilst the ESP32 initialises, preventing the heart from flashing randomly on power-up.

**IRLZ44N pin order:** looking at the MOSFET with the printed side facing you and the legs pointing down, the legs are (from left to right) Gate, Drain and Source. The metal tab is internally connected to the drain and so should not be allowed to come into contact with any other conductors.

![Example 28-LED heart outline](images/heart-outline.png)

We spaced the 5 mm LEDs three perfboard holes (7.6 mm) apart. With this spacing the light from adjacent LEDs overlaps and the heart appears as a single soft shape rather than a line of dots. Using diffused LEDs helps; clear LEDs produce unpleasantly bright pinpoints of light, particularly noticeable in photographs and video.

### Why a MOSFET instead of driving the LEDs straight from the ESP32?

You may be tempted to connect each LED (with its current limiting resistor) directly to a GPIO pin. This might seem acceptable for a small number of LEDs. For 28, the consequences are as follows:

- Fed from a 3.3 V GPIO pin through 330 Ω, a red LED (roughly 2 V forward drop) takes about (3.3 − 2) ÷ 330 ≈ **4 mA**.
- 28 LEDs × 4 mA ≈ **112 mA** out of a single pin. An ESP32 pin is rated for around 20 mA, and about 40 mA is the absolute limit.
- Overload a pin this far and its voltage will sag, the LEDs will appear dim, and eventually the pin may be harmed.

With a MOSFET in the way, the ESP32 pin is only flipping a switch, which needs next to no current. The LED current runs from 5 V, through the LEDs and the MOSFET, down to ground. Each LED now gets (5 − 2) ÷ 330 ≈ **9 mA**, so the heart is about twice as bright. All 28 LEDs together pull around **250 mA**, which a power bank handles easily through the ESP32’s 5V pin.

**Matching brightness.** Don’t mix resistor values for the LEDs – the odd ones will stand out as dim or bright spots. A 1 kΩ resistor, for example, will only allow about 3 mA to pass, and the LED will be roughly half as bright as its neighbours. If you’re short of 330 Ω, try three 1 kΩ in parallel (333 Ω) as an alternative.

**Test without code:** power the board from USB and briefly touch the MOSFET gate to 3V3. All 28 LEDs should light; a dark one indicates an LED connected the wrong way round.

## Electrode placement

![Chest placement used for pulseHeart](images/electrode-placement.png)

Our cable is colour coded European (IEC) style. The two upper pads are placed 1 to 2 inches below the collarbones (not on the bone) and the third on the lower left ribs. This position produced a tall, clean spike for each beat.

| Cable colour (IEC) | US equivalent | Position |
|---|---|---|
| 🔴 Red | White (RA) | Below the right collarbone |
| 🟡 Yellow | Black (LA) | Below the left collarbone |
| 🟢 Green | Red (LL) | Lower left ribs |

![LED heart board and the 3-lead ECG cable with snap electrodes](images/led-board-and-cable.jpg)

### Skin preparation (more important than exact placement)

1. Clip off any hair where the pads will go. Hair will prevent the gel from contacting your skin.
2. Swab each site with an alcohol pad and allow it to dry. Make sure there is no lotion or oil on the skin.
3. Attach the lead clip to the pad before applying it to the skin, then press around the edges of the pad for 10 seconds or so.
4. Sit still, breathe normally and allow the gel 15 to 30 seconds to settle.

If the spikes are inverted, swap the red and yellow pads. The pads are designed for one-time use. Stored on their backing in a sealed bag they will last a few short sessions, but if you want clean recordings use fresh pads.

## Getting started

We built pulseHeart one step at a time and made sure each step worked before moving on. To make that easy, the firmware has three modes, picked by changing a single line at the top of the sketch:

```cpp
const Mode MODE = MODE_SIM;   // MODE_SIM, MODE_CAL or MODE_REAL
```

1. **Toolchain check.** Install Arduino IDE 2 and the ESP32 board package, select ESP32 Dev Module, and upload an example sketch. All the code resides on the ESP32. The MAX30003WING has no processor of its own, so you never program it directly.
2. **`MODE_SIM` (ESP32 only).** The firmware generates a synthetic ECG at roughly 72 BPM. Because of this we managed to finish (and test) the TFT, the LEDs and the dashboard before the ECG cable and MOSFET arrived.
3. **`MODE_CAL` (MAX30003WING wired, no electrodes).** The MAX30003 sends its built-in 1 Hz test signal into its own inputs. Serial Monitor shows `CNFG_ECG readback ... OK`, which means the SPI wiring works both ways, and the square wave on screen shows the full data path is working.
4. **LED heart.** We began with the gate-to-3V3 touch test, then did a small blink-and-fade sketch on GPIO25, then ran the whole firmware in `MODE_SIM`.
5. **`MODE_REAL`.** Electrodes attached, power bank connected, and your heartbeat is displayed on the TFT, on the dashboard and in the LED heart.

### Uploading

1. Install the two libraries from the [Software](#software) section.
2. Open [`firmware/pulseHeart/pulseHeart.ino`](firmware/pulseHeart/pulseHeart.ino), choose **ESP32 Dev Module** and set `MODE` at the top of the sketch.
3. Connect the ESP32 with a data-capable USB cable, select the port under **Tools → Port**, and click **Upload**.
4. Open Serial Monitor at **115200 baud** to see the startup checks and the address of the dashboard.

If no port appears, try a different cable, then install the CP210x (or CH340) USB driver. If it stops at "Connecting...", hold the BOOT button down until the upload starts.

### Opening the dashboard

The ESP32 creates its own Wi-Fi hotspot:

| | |
|---|---|
| Network | `pulseHeart` |
| Password | `pulse1234` |
| Address | `http://192.168.4.1` |

To use your home Wi-Fi instead, fill in `WIFI_SSID` and `WIFI_PASS` at the top of the sketch. The address is then printed in Serial Monitor.

## Troubleshooting

| Problem | Cause | Fix |
|---|---|---|
| Example code online showed a perfect square wave instead of an ECG | Several copied configs enable the chip's internal calibration signal | Used ADI's recommended settings with calibration off (`CNFG_CAL = 0x000000`) |
| No COM port appears, or upload freezes at "Connecting..." | Charge-only USB cable, missing USB driver, or the ESP32 not entering boot mode | Use a data USB cable, install the CP210x or CH340 driver, hold BOOT until the upload starts |
| `CNFG_ECG` readback shows MISMATCH or INFO reads `0x000000` / `0xFFFFFF` | A loose or swapped SPI wire, or the wrong chip-select pin | Recheck the seven MAX30003WING wires against the pin table, keep them short |
| Fuzzy, noisy trace with no clear spikes | Poor skin contact, dried-out pads, body movement or nearby mains chargers | Fresh pads, alcohol-cleaned dry skin, sit still, run from a power bank away from chargers |
| Spikes point downward | The two upper electrodes are swapped | Swap the red and yellow pads |
| Pin overloaded when driving many LEDs directly | 28 LEDs ≈ 112 mA from one GPIO pin | IRLZ44N MOSFET low-side switch from the 5 V rail |
| Pad colours didn't match online guides | US (white/black/red) vs IEC (red/yellow/green) colour codes | Mapped the colours by position (see the electrode table) |
| Clean ECG, but BPM stuck at `--` and LEDs very dim in `MODE_REAL` | The chip's R-to-R detector was not enabled, so no beats were reported and the LEDs stayed in their dim idle glow | Added a software R-peak detector on the ESP32 and set the RTOR enable bit (`CNFG_RTOR1 = 0x3FC600`) |

## Code overview

The whole firmware is contained in one Arduino sketch, organised in sections, each responsible for a single task.

| Block | Job |
|---|---|
| MAX30003 driver | SPI register access, chip setup, reading the FIFO |
| Simulated ECG | Generates a realistic fake heartbeat for `MODE_SIM` |
| Beat detector | Finds R spikes in the live ECG and computes BPM |
| LED heart | 20 kHz PWM "lub-dub" animation and idle breathing glow |
| TFT display | Big BPM number, flashing heart icon and sweeping trace |
| Web dashboard | Wi-Fi hotspot, web page and WebSocket streaming |
| Event handlers | `onSample()` and `onBeat()` connect everything together |

<details>
<summary><b>Talking to the MAX30003 over SPI</b></summary>

Each transaction with the MAX30003 is 32 bits in length. The first byte is the register address, left shifted one bit, with the bottom bit set to 1 for reads and 0 for writes. The following three bytes contain the 24-bit register value, MSB first. SPI is clocked at 1 MHz, slow enough to be safe over jumper wires.

```cpp
uint32_t regRead(uint8_t reg) {
  SPI.beginTransaction(maxSPI);
  digitalWrite(PIN_MAX_CS, LOW);
  SPI.transfer((uint8_t)((reg << 1) | 1));
  uint32_t v = (uint32_t)SPI.transfer(0xFF) << 16;
  v |= (uint32_t)SPI.transfer(0xFF) << 8;
  v |= SPI.transfer(0xFF);
  digitalWrite(PIN_MAX_CS, HIGH);
  SPI.endTransaction();
  return v;
}
```

`maxInit()` resets the chip, checks that it responds and then writes the configuration registers. The settings that matter most are 128 samples per second with the 0.5 Hz high-pass and 40 Hz low-pass filters (`CNFG_ECG = 0x805000`), plus an INTB interrupt every time eight new samples are ready. Reading `CNFG_ECG` back afterwards doubles as a quick wiring check: if we get back what we wrote, both data lines are fine. In `MODE_CAL` two more registers connect the chip’s internal test signal to its inputs in place of the electrodes.

</details>

<details>
<summary><b>Reading ECG samples from the FIFO</b></summary>

Each FIFO word contains an 18-bit signed sample in the high bits, along with a 3-bit ETAG. The ETAG allows you to determine the validity of the sample, if it is the last one, or if the FIFO is empty or has overflowed. A left shift by 8 and an arithmetic right shift by 14 extracts the 18-bit value (signed) in one statement.

```cpp
onSample(((int32_t)(w << 8)) >> 14);   // 18-bit signed
```

**Worked example:** at 128 samples per second, and with an interrupt raised every 8 samples, the ESP32 will read the FIFO every 8 ÷ 128 = 62.5 ms. The 32-sample buffer is equal to 250 ms, so there’s plenty of headroom before it overflows.

</details>

<details>
<summary><b>Finding the heartbeat (R-peak detection)</b></summary>

The R spike is the highest and sharpest feature of each heartbeat. The detector maintains an estimate of a slowly varying baseline, computes the deviation of each sample from the baseline, and stores the maximum deviation over a recent interval. A heartbeat is registered when a sample exceeds 60% of the maximum deviation, as long as at least 270 ms have passed since the last registered heartbeat. Following this event the detector is re-armed only after the deviation has fallen below half the threshold, which prevents double-counting a single spike.

```cpp
void detectBeat(int32_t v) {
  detCount++;
  detBase += (v - detBase) * 0.02f;           // slow baseline
  float d = fabsf(v - detBase);
  detPeak = fmaxf(d, detPeak * 0.998f);       // tallest recent spike, slowly forgotten
  float thr = detPeak * 0.6f;
  uint32_t since = detCount - detLastBeat;

  if (detArmed && d > thr && since > (uint32_t)(SPS * 0.27f)) {
    if (detLastBeat > 0) {
      float bpm = 60.0f * SPS / since;
      if (bpm >= 30 && bpm <= 220) onBeat(bpm);
    }
    detLastBeat = detCount;
    detArmed = false;
  }
  if (!detArmed && d < thr * 0.5f) detArmed = true;
}
```

**Worked example:** if two R spikes are 102 samples apart, the heart rate is 60 × 128 ÷ 102 ≈ **75 BPM**. The 270 ms refractory period limits detection to 60 ÷ 0.27 ≈ 222 BPM, which stops a T wave from being read as an extra beat. `onBeat()` then averages the last four beats so the number on screen doesn’t jump around.

</details>

<details>
<summary><b>The lub-dub LED animation</b></summary>

Because a heartbeat sounds like "lub-dub", the LEDs show two pulses for each beat: one at full intensity for the beat and a second pulse at 55% of intensity 180 ms later. The intensity decays with a 120 ms time constant and is gamma-corrected for the eye’s perception of brightness. The PWM frequency is 20 kHz, above the frequency at which a phone camera would display bands or flicker. If there are no beats for 3 seconds the heart shows a breathing glow instead of sitting dark.

```cpp
void ledBeat() {
  uint32_t t = millis();
  kicks[0][0] = {t,       1.00f, true};
  kicks[0][1] = {t + 180, 0.55f, true};
  kicks[1][0] = {t + 60,  1.00f, true};
  kicks[1][1] = {t + 240, 0.55f, true};
}
```

</details>

<details>
<summary><b>The TFT display</b></summary>

The screen runs in landscape (160 × 128). At the top is the BPM, next to a small heart symbol that flashes red once per beat. Below this, the ECG is drawn as a sweeping trace, similar to that on a hospital monitor. A black bar, a few columns wide, is kept clear just in front of the plotting pen; it erases the previous trace as the new one is drawn. The trace is auto-scaled to its largest recent excursion, so the display adapts whether the electrodes are on a chest or on wrists.

</details>

<details>
<summary><b>The live web dashboard</b></summary>

The ESP32 creates its own Wi-Fi hotspot named **pulseHeart** (password **pulse1234**), so the dashboard works anywhere, no router needed. Go to **192.168.4.1** in a browser and you get a single web page that’s stored inside the firmware. That page opens a WebSocket on port 81, and the ESP32 pushes batches of samples every 50 ms (`s:120,135,...`) and a beat message (`b:74`) on every heartbeat. The browser draws the trace on a canvas over a hospital-monitor grid made in CSS. It plays samples back at exactly 128 per second, so the sweep stays smooth even when the Wi-Fi delivers packets in bursts.

</details>

<details>
<summary><b>Simulated ECG for testing</b></summary>

In SIM mode a heartbeat is constructed from the sum of five Gaussians, corresponding to each of the P, Q, R, S and T waves of the heartbeat. The heart rate meanders with a mean of approximately 72 BPM and random fluctuations superimposed, so the generated ECG signal is fairly realistic. It was this mode of operation which allowed us to complete the display, dashboard and LED code prior to the arrival of the ECG hardware.

```cpp
float ecgShape(float t) {
  return gauss(t, 0.12f, -0.20f, 0.025f)   // P wave
       + gauss(t, -0.15f, -0.03f, 0.010f)  // Q
       + gauss(t, 1.00f,  0.00f, 0.012f)   // R
       + gauss(t, -0.25f,  0.03f, 0.010f)  // S
       + gauss(t, 0.30f,  0.25f, 0.040f);  // T wave
}
```

</details>

## Demo

![The live dashboard in MODE_REAL showing a real ECG](images/dashboard.jpg)

Each component of the heartbeat is clearly visible in the photograph above: the small P wave, the large R spike followed by the S-wave trough, and the broad T wave. Once the heartbeat detection was implemented, the BPM was displayed next to the heart symbol, and both the LED heart and the TFT heart pulsed on each R spike.

> **Try this:** you’ll see the BPM change when you do a few squats or watch a suspenseful film. After a few heartbeats you’ll notice the BPM increase, confirming that the microcontroller is sampling the real heartbeat and not playing an animated sequence.

## What we learned

- **Simulate first.** Due to SIM mode, the display, dashboard and LED code were completed and tested before the ECG cable and MOSFET arrived. When the components finally arrived, there was nothing else but the new hardware to debug.
- **Read the datasheet before copying code.** Settings copied from forum threads may enable test modes, and even the suggested settings may leave something disabled. A quick register readback can spot wiring errors early.
- **Skin contact beats clever code.** Most noisy traces were remedied by fresh pads, clean skin and stillness; software filtering played only a small part.
- **Respect GPIO limits.** A circuit that functions is not the same as a circuit that meets its specifications. The MOSFET costs a couple of rupees and saves the microcontroller.

## Roadmap

**Done**

- [x] Software R-peak detection, so the LEDs flash right on the spike with no lag
- [x] 20 kHz LED PWM, so the heart looks smooth on phone video
- [x] A soft breathing glow when there’s no signal
- [x] Self-scaling trace on both the TFT and the dashboard

**Next**

- [ ] Use the second MOSFET (GPIO17) to split the heart into an outline and a fill zone for a ripple effect (the firmware already supports this)
- [ ] Use the MAX30003’s lead-off detection to show "check electrodes" on its own
- [ ] A 3D-printed case, plus a LiPo battery and charging module
- [ ] Save ECG sessions from the dashboard and export them as CSV
- [ ] Change colour with heart rate using addressable RGB LEDs

## Repository structure

```
pulseHeart/
├── README.md
├── firmware/
│   └── pulseHeart/
│       └── pulseHeart.ino     # complete ESP32 firmware
└── images/                    # photos and diagrams used in this README
```

---

<p align="center">Made with ❤️ and a real heartbeat.</p>
