<p align="center"><img src="docs/logo.svg" width="96" alt="HeadWay logo"></p>

<h1 align="center">HeadWay</h1>

<p align="center"><b>Speak with a turn of your head.</b><br>
A low-cost head mouse (ESP32 + MPU6050 on a headband) and a speech app in Kazakh, Russian and English<br>
for people who cannot use their hands.</p>

<p align="center">
<a href="https://github.com/Ainarrka/headway/actions/workflows/android.yml"><img src="https://github.com/Ainarrka/headway/actions/workflows/android.yml/badge.svg" alt="Android app"></a>
<a href="https://github.com/Ainarrka/headway/actions/workflows/firmware.yml"><img src="https://github.com/Ainarrka/headway/actions/workflows/firmware.yml/badge.svg" alt="Firmware"></a>
</p>

<p align="center"><img src="docs/screens.png" alt="HeadWay app: start screen, conversation, pain scale, Kazakh keyboard, SOS"></p>

**Try it:** product site <https://ainarrka.github.io/headway/about/> · web app <https://ainarrka.github.io/headway/> · Android APK in [Releases](https://github.com/Ainarrka/headway/releases) · [на русском](#на-русском) · [қазақша](#қазақша)

<p align="center"><img src="docs/site.png" alt="HeadWay product site: a head wearing the head mouse next to a phone with the app"></p>

---

## The problem

After a stroke, a spinal cord injury, with cerebral palsy or ALS many people lose the use of their hands, and often their speech too. They can still think, understand and move their head, but they cannot hold a phone, type or press a button to say "I am thirsty" or "call my mom".

Assistive devices that solve this (eye trackers, professional head mice, speech-generating devices) usually cost from hundreds to thousands of US dollars, and almost none of them speak Kazakh.

## The solution

HeadWay has two parts that work together:

1. **The head mouse.** A small motion sensor on a headband (or old headphones) and an ESP32 board. Turning the head moves the cursor, tilting it towards the shoulder clicks. It connects over Bluetooth as an ordinary mouse, so it works with Android, iPhone and iPad (through AssistiveTouch), Windows and macOS without drivers. Parts cost about **10–15 thousand tenge (≈ $20–30)**.
2. **The HeadWay app.** Large buttons designed for a head-controlled cursor: ready phrases that the phone says out loud, a big Kazakh keyboard with word prediction, a pain scale, SOS and sending a phrase to a relative. Kazakh is the first language, Russian and English are built in, and the app works offline.

## How it works

```
 head movement
      │
      ▼
 MPU6050 (gyroscope + accelerometer) ──I²C──►  ESP32
                                                 │  dead zone, smoothing, acceleration curve,
                                                 │  automatic drift compensation;
                                                 │  gestures: tilt right = click, tilt left = back,
                                                 │  hold the tilt 2 s = pause
                                                 ▼
                                      Bluetooth LE HID mouse "HeadWay"
                                                 │
                         phone / tablet / computer shows a normal mouse cursor
                                                 │
                                                 ▼
                       HeadWay app: phrases, keyboard, pain scale, SOS  ──►  speech
```

The phone does not need any special connection to the device: for the phone HeadWay is just a mouse. That is why the device also works with any other app (WhatsApp, calls, YouTube), and the app also works with a finger, a regular mouse or any other assistive switch.

## Hardware

| Part | Approx. price | Note |
|---|---|---|
| ESP32 DevKit V1 (ESP32-WROOM-32) | 3–4k ₸ | main board, has Bluetooth LE |
| MPU6050 module (GY-521) | 1–1.5k ₸ | gyroscope + accelerometer |
| 4 Dupont wires (female–female) | 300 ₸ | no soldering needed for the first build |
| USB cable with data lines | — | for flashing |
| Small power bank | 3–5k ₸ | power; a LOLIN32 Lite + Li-Po battery for the wearable version |
| Headband or old headphones, hot glue, zip ties | — | mount |

Wiring (4 wires):

| MPU6050 | ESP32 DevKit V1 |
|---|---|
| VCC | 3V3 (not 5V) |
| GND | GND |
| SCL | GPIO22 |
| SDA | GPIO21 |

The sensor lies flat on top of the headband, chip up, with the **Y** arrow pointing forward. Full illustrated guide (in Russian): [firmware/README.md](firmware/README.md).

## Firmware

[`firmware/HeadWayMouse/HeadWayMouse.ino`](firmware/HeadWayMouse/HeadWayMouse.ino), Arduino, ESP32 core **2.0.17**, library [T-vK/ESP32-BLE-Mouse](https://github.com/T-vK/ESP32-BLE-Mouse).

- Reads the raw MPU6050 data over I²C and converts head rotation speed (yaw, pitch) into cursor movement.
- A dead zone removes tremor, exponential smoothing removes jitter, an acceleration curve gives precise slow movements and fast long ones.
- The gyroscope zero is calibrated at start (2 s, head still) and slowly re-adjusted when the head is still, so the cursor does not drift.
- Head tilt (from the accelerometer) works as buttons: right = left click, left = right click (Back on Android), holding the right tilt for 2 s pauses the cursor. The cursor freezes during a tilt so the click lands where the person aimed.
- The BOOT button lets a helper recalibrate (short press) or pause (long press). The LED shows calibration, waiting and connected states.
- All settings (sensitivity, dead zone, axes, tilt angle) are at the top of the file, with a debug mode that prints the axes.

Every push that changes the firmware is compiled by GitHub Actions ([firmware.yml](.github/workflows/firmware.yml)); the compiled binaries are kept as an artifact.

## The app

Source: [`app-src/template.html`](app-src/template.html) (HTML, CSS, JavaScript, no frameworks) and [`app-src/phrases.json`](app-src/phrases.json). `python3 app-src/build.py` builds the single-file app [`app/index.html`](app/index.html).

- **Talk (Сөйлесу).** A conversation view: what the other person says is typed or dictated into the chat, the user answers with big phrase buttons. *Yes / No* are always on screen. Tapping a sent phrase repeats it.
- **Ready phrases** in four categories (basics, needs, health, conversation) plus the user's own phrases, in Kazakh, Russian and English, with pre-recorded voice files so they sound the same offline.
- **Pain scale (Ауырсыну).** Buttons 0–10 that fill up as the pain grows ("Ауырсынуым оннан жеті" – "my pain is seven out of ten") and ten body parts ("my head hurts", "my chest hurts" …).
- **Keyboard (Жазу).** A big keyboard with all nine Kazakh letters (ә і ң ғ ү ұ қ ө һ) on top, word completion and next-word prediction that learns from what the user says. On a phone every row is split in two, so each key is about 60 px wide.
- **SOS (Көмек).** A loud siren, a repeated spoken call for help, and buttons to call or text the relative, 112 and 103. Nothing is sent automatically: the person or a helper confirms.
- **Send to someone close.** One tap under the spoken phrase sends it, or every phrase goes out by itself when “Send to my contact” is on. It opens WhatsApp, Telegram or SMS, or goes straight to the other person's HeadWay when the two accounts are connected.
- **Call.** The phone button asks once, then calls the contact. The Android app starts the call directly on speakerphone, the web app opens the dialler. 112 and 103 always go through the dialler.
- **Dwell click.** Holding the cursor on a button for 0.8–2.5 s presses it, for people who cannot tilt their head. The button fills with colour while the time runs.
- **Page buttons.** A head mouse has no wheel and cannot swipe, so everything that scrolls also has large up and down buttons.
- **Profile and account.** Name, contact and click method are set in a short onboarding. Without an account everything stays on the device. An optional account (email and password) saves settings and own phrases, and connects a helper with a one-time code, so messages and SOS reach their HeadWay while it is open. See [`cloud/README.md`](cloud/README.md).
- **Measurement mode** for testing the device with real people (see below).
- **Voice.** Ready phrases use the recordings; typed text uses the phone's own text-to-speech (in the Android app through the native TTS engine).
- Experimental: when opened inside the Claude app, the AI can suggest replies to what the other person said. A standalone AI server is on the roadmap.

## Measurement mode

*Settings → Сынақ режимі.* Two tests, 10 rounds each, for a participant and a method (head mouse, finger, regular mouse):

- **Find the phrase**: a phrase is shown, the participant selects it among six buttons.
- **Hit the circle**: a target appears at random places on the screen (a pointing-accuracy test).

The app records seconds per selection, errors, accuracy and selections per minute, keeps all results in a table with averages per method, and exports them as CSV for charts.

Results of our tests will be published here.

## Install

- **Web:** open <https://ainarrka.github.io/headway/> on any phone or computer. In Chrome you can add it to the home screen.
- **Android:** download `HeadWay.apk` from [Releases](https://github.com/Ainarrka/headway/releases) (or from the latest run of [Android app (APK)](https://github.com/Ainarrka/headway/actions/workflows/android.yml) → Artifacts), open it and allow installing apps from this source. New versions install over the old one and keep your profile and test results.
- **Build it yourself:**

  ```bash
  python3 app-src/build.py          # app-src → app/index.html
  npm run build:cloud               # only after changing app-src/cloud.js
  npm ci                            # Capacitor
  npx cap add android
  npm run android:icons
  npx cap sync android
  cd android && ./gradlew assembleDebug
  ```

## Design

- **One accent.** Blue means "HeadWay acts": the cursor, speech and the main button. Red is used only for asking for help. Everything else is stone, paper and ink.
- **Targets.** Phrase buttons are at least 88 px high on an upright phone (72 px when it is held sideways), keyboard keys 44 px (40 px sideways), the main controls 48 px or more, and text contrast is at least 4.5:1.
- **Feedback.** A button fills with colour during a dwell click, and the phrase being spoken is shown large in blue.
- **Motion.** Movement shows what the head, the cursor or the message does. In the app it lasts under half a second after a press; the head beside the conversation turns after the cursor and shows a blue wave while the phone speaks. The site has a pause button, and with reduced motion or no WebGL both show still pictures.
- **Type.** Onest in light and regular weights, with all Kazakh letters. Without internet the system font is used.
- The tokens are at the top of the `<style>` block in `app-src/template.html` and `site/index.html`.

## Repository

```
app/                     the finished web app (also packed into the Android app)
  index.html             built from app-src/
  bust.js, bust.bin      the 3D head, copied from site/ by the build
  a/                     voice recordings of the ready phrases (kk, ru, en)
app-src/                 app source: template.html, phrases.json, cloud.js, build.py
cloud/                   access rules for accounts and messages, setup guide
plugins/call/            Android plugin that starts a phone call
site/                    the product site, published at /about/
  src/                   generator of the 3D head and its still pictures
firmware/                ESP32 head mouse firmware and the assembly guide
assets/                  Android icon and splash screen
docs/                    logo and screenshots
.github/workflows/       Android APK build, firmware compile check, website
.github/signing/         the APK signing key, encrypted (its password is a repository secret)
capacitor.config.json    Android app settings (Capacitor)
```

## Status and roadmap

- [x] App in Kazakh, Russian and English, works offline
- [x] Firmware for the ESP32 head mouse, compiled automatically
- [x] Android app build
- [x] Measurement mode for user testing
- [ ] Hardware prototype tested with volunteers (December 2026 – January 2027)
- [ ] Testing with people after a stroke or spinal cord injury
- [ ] A natural Kazakh voice (recordings by a native speaker)
- [ ] An own AI reply-suggestion server, without third-party branding
- [ ] Wearable version: battery board, 3D-printed case

## Credits and licenses

- Code: MIT license, see [LICENSE](LICENSE).
- Voice recordings of the ready phrases were generated with [Piper TTS](https://github.com/rhasspy/piper) voices (Kazakh `issai`, Russian `irina`, English `lessac`). Each voice has its own license, see the voice model cards before any commercial use.
- [T-vK/ESP32-BLE-Mouse](https://github.com/T-vK/ESP32-BLE-Mouse), [Capacitor](https://capacitorjs.com), [@capacitor-community/text-to-speech](https://github.com/capacitor-community/text-to-speech), the [Onest](https://fonts.google.com/specimen/Onest) font (SIL Open Font License).
- Parts of the code and documentation were written with the help of the AI assistant Claude (Anthropic).

---

## На русском

**HeadWay** — недорогая головная мышь и приложение для общения для людей, которые не могут пользоваться руками: после инсульта, травмы позвоночника, при ДЦП или БАС.

- **Устройство:** датчик MPU6050 и плата ESP32 на ободке или наушниках. Поворот головы двигает курсор, наклон к плечу = клик. Подключается по Bluetooth как обычная мышь к Android, iPhone/iPad, Windows и macOS, без драйверов. Детали стоят около 10–15 тысяч тенге. Инструкция по сборке: [firmware/README.md](firmware/README.md).
- **Приложение:** крупные кнопки под курсор головой; готовые фразы, которые телефон произносит вслух; большая казахская клавиатура с подсказками слов; шкала боли; SOS; отправка фразы близкому в WhatsApp, Telegram или SMS; клик задержкой; режим замеров для испытаний. Три языка, работает без интернета, данные хранятся только на телефоне.
- **Попробовать:** <https://ainarrka.github.io/headway/> или APK в [Releases](https://github.com/Ainarrka/headway/releases).

## Қазақша

**HeadWay** — қолы жұмыс істемейтін адамдарға арналған арзан бас тышқаны мен сөйлеу қосымшасы. Басты бұрып курсорды жылжытасыз, басты еңкейтіп басасыз, ал телефон таңдалған фразаны дауыстап айтады. Қосымша қазақ, орыс және ағылшын тілдерінде, интернетсіз жұмыс істейді.
