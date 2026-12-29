# Horizon Drift — Pro Drift Scoring HUD & Telemetry Hub (GTA VI)

[![Build Horizon Drift](https://github.com/Yuskay0/Horizon-Drift-GTA-VI/actions/workflows/build.yml/badge.svg)](https://github.com/Yuskay0/Horizon-Drift-GTA-VI/actions/workflows/build.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![C++20](https://img.shields.io/badge/C%2B%2B20-x86__64--pc--windows--msvc-orange.svg)](src/hd_main.cpp)
[![LibertyCity.net](https://img.shields.io/badge/LibertyCity.net-GTA%20VI%20Mods-2ea44f.svg)](https://libertycity.net/files/gta-6/251928-horizon-drift-drift-scoring-hud.html)

**Horizon Drift** is a standalone, zero-stutter C++20 `.asi` mod for **Grand Theft Auto VI (Build 1.0.2.1 · VODKA / VISE / ViceHook)** that brings a **Forza Horizon 6–inspired** drift skill-chain scoring HUD, **35+ real-telemetry drift & street tricks**, volumetric fluid-fire chain-burn VFX, crisp procedural glass chimes, 12 career ranks, and a fully clickable **`F2` Drift Hub** right into Vice City.

> Also featured on **[LibertyCity.net](https://libertycity.net/files/gta-6/251928-horizon-drift-drift-scoring-hud.html)**. Author: **[Yuskay0](https://libertycity.net/user/Yuskay0/)**. Source code and the latest releases are always available here on GitHub.

![Horizon Drift In-Game](assets/ingame_drift.jpg)

![Horizon Drift HUD Showcase](assets/hud_showcase.png)

- **Zero handling overrides** — works seamlessly with stock GTA VI cars (including *Drift Setup* kits) and alongside any custom handling or camera mod.
- **Zero-stutter 60 FPS architecture** — Direct2D HUD rendering, volumetric fire animation, LUT-accelerated RGBA conversion, and atomic career saves all run off-thread (`< 0.04 ms` on GTA VI's script fiber; 0 uploads when cruising; compatible with DLSS / FSR Frame Generation).
- **Zero external dependencies** — built-in Windows system libraries only (`Direct2D`, `DirectWrite`, `WIC`, `WinMM`). Just drop `horizon_drift.asi` and `horizon_drift.toml` into `VODKA\mods\` and drive.

## Features

### 35+ Real-Telemetry Drift & Street Tricks (26 Tracked Categories)
- **Dual-Side Gap & Traffic Proximity**: `SPLIT THE GAP` (`+1,250`) and `DRIFT GAP` (`+1,400`) via simultaneous left/right trajectory-aligned proximity probes when slicing cleanly between two vehicles, plus `THREAD THE NEEDLE`, `ONCOMING DRIFT`, `CLOSE SHAVE` (`< 2.7 m`), `DOOR TO DOOR`, `DRIFT PASS`, `WALL TAP`, and `KISS THE WALL`.
- **Core & Endurance**: `DRIFT` → `GREAT` → `AWESOME` → `ULTIMATE` (plus `E-DRIFT` handbrake variants), `180° DRIFT`, `LONG SLIDE` (`180 m`), `ENDLESS DRIFT` (`350 m`), and `UNTOUCHABLE` (`45,000+` clean streak).
- **Initiation Styles**: `REVERSE ENTRY` (`84°–148°` whip & recovery), `FEINT ENTRY` (Scandinavian flick), `CLUTCH KICK`, `BRAKE DRIFT`, `POWER OVER`, `360° ENTRY`, `ZERO TO HERO`, and `DRIFT LANDING`.
- **Flow, Angle, Speed & Stunts**: `TRANSITION`, `LINKED TRANSITION`, `SNAP TRANSITION`, `MANJI CHAIN ×3 / ×4 / …`, `CHOKU DORI`, `FIGURE EIGHT`, `DEEP ANGLE`, `EXTREME ANGLE` (`70°–84°`), `HIGH SPEED DRIFT`, `HYPER DRIFT` (`155+ km/h`), `FULL LOCK`, `NITRO DRIFT`, `SIDEWAYS AIR`, `DONUT` / `DOUBLE DONUT`, `360°` / `720° SPIN`, `J-TURN`, `TWO WHEELS`, and `BURNOUT`.
- **High-FPS Rolling-Window Crash Burn**: 160–260 ms velocity-impulse & damage detector burns unbanked chains on heavy crashes across 30–240 FPS while letting controlled wall grazes award `WALL TAP` / `KISS THE WALL`.

### Visuals, Volumetric Fire VFX & Audio
- **FH6 Editorial Fusion HUD**: satin championship-gold score, slanted white `/` divider, stark white multiplier with embedded charge rail, live micro-telemetry (`distance / slip angle / grade or Manji count`), smoked-glass active skill ribbon with sheen & custom vector icons, and floating cascading history lines.
- **Championship Podium Payout (`BANKED`)**: animated count-up, `NEW PERSONAL BEST` crown badge, 8-tier single-chain Grade medallion (`D` → `GOD`), and telemetry chips.
- **Volumetric Fluid-Fire Combustion (`SKILL CHAIN BURNED`)**: procedural 8-frame domain-warped blackbody flame atlas & rising optical bokeh embers engulf and dissolve lost scores cleanly before smoothly fading out.

![Volumetric Fire Burn VFX](assets/fire_burn_fx.png)

- **Forza-Inspired Procedural Glass Audio**: understated (`0.22` default volume) crystalline UI pops, rising pentatonic multiplier pulses, airy bank lock-in shimmer, and soft ember-crackle burn cue — zero external `.wav` files.

### Interactive 4-Tab `F2` Drift Hub
Press **`F2`** anytime to open the interactive overlay (mouse click + custom gold cursor, or keys `1–4` / `Esc`). GTA VI's camera movement and mouse clicks are cleanly isolated while the Hub is open.

![Interactive F2 Drift Hub In-Game](assets/ingame_hub.jpg)

![Interactive F2 Drift Hub All Tabs](assets/drift_hub.png)

1. **Overview**: 12-Tier Career Rank progression (`I Street Rookie` → `XII Horizon Legend`), All-Time / Session / Career hero cards, Distance, Peak Telemetry, Consistency bar, and `SIGNATURE HIGHLIGHTS`.
2. **Tricks (26)**: filterable encyclopaedia (`ALL / INITIATION / FLOW & ANGLE / PROX & STUNT`) with execution tips and lifetime counts.
3. **Ranks (12)**: full career rank ladder + single-chain Grade table (`D` → `GOD`).
4. **Settings**: live clickable `Active HUD ON/OFF`, Theme switcher (`FH6 Gold` / `Crimson` / `Clean`), HUD Scale, Audio Volume + `Test Chime`, HUD module toggles, Crash Burn sensitivity (`Forgiving` / `Balanced` / `Strict`), optional GTA$ payout, **`Launch HUD Demo`**, `Reset Session`, and 2-click Career Reset — saved automatically to `horizon_drift.toml`.

## Installation

1. Download the latest release archive from [Releases](../../releases).
2. Extract `horizon_drift.asi` and `horizon_drift.toml` into your VODKA / larp `mods\` folder (usually `%LOCALAPPDATA%\VODKA\mods\`).
3. Launch GTA VI — works immediately out of the box!
4. Press **`F2`** in-game to inspect stats, browse all 26 trick categories, tweak settings live, or launch the built-in HUD Demo.

> Never uses VODKA-reserved keys (`F5–F8`, `F10`) or trainer menu keys (`F4`, `Insert`).

---

## Описание (RU)

**Horizon Drift** — автономный, не вызывающий фризов C++20 `.asi` мод для **Grand Theft Auto VI (билд 1.0.2.1 · VODKA / VISE / ViceHook)**, добавляющий полноценную систему начисления очков дрифта с HUD в духе **Forza Horizon 6**, **35+ реальных дрифт-трюков**, кинематографичный объёмный огонь при сгорании цепочки, мягкие стеклянные звуки начисления, 12 карьерных рангов и интерактивный хаб на клавишу **`F2`**.

> Мод также опубликован на **[LibertyCity.net](https://libertycity.net/files/gta-6/251928-horizon-drift-drift-scoring-hud.html)**. Автор: **[Yuskay0](https://libertycity.net/user/Yuskay0/)**. Исходный код и свежие сборки всегда выходят здесь на GitHub.

- **Не трогает физику и handling машин** — идеально работает как на стоковых авто GTA VI (включая тюнинг *Drift Setup*), так и вместе с любыми дрифт-хэндлинг модами.
- **35+ трюков по реальной телеметрии (26 отслеживаемых категорий)**: `SPLIT THE GAP` / `DRIFT GAP` (проход между двумя машинами одновременно), `REVERSE ENTRY`, `FEINT ENTRY`, `CLUTCH KICK`, `BRAKE DRIFT`, `POWER OVER`, `MANJI CHAIN`, `CHOKU DORI`, `FIGURE EIGHT`, `KISS THE WALL`, `DOOR TO DOOR`, `THREAD THE NEEDLE`, `ONCOMING DRIFT`, `CLOSE SHAVE`, `180° DRIFT`, `LONG SLIDE`, `ENDLESS DRIFT`, `360° / 720° SPIN`, `DONUT / DOUBLE DONUT`, `J-TURN`, `TWO WHEELS`, `SIDEWAYS AIR`, `UNTOUCHABLE` и др.
- **Объёмный огонь при аварии**: при сильном столкновении несохранённый счёт красиво сгорает в живом пламени с искрами, а лёгкие касания стен в заносе награждаются `WALL TAP` / `KISS THE WALL`.
- **Интерактивный хаб `F2`**: 4 кликабельные вкладки (*Overview*, *Tricks (26)*, *Ranks (12)*, *Settings*) с полной блокировкой камеры и кликов GTA VI, пока открыто меню, и живым сохранением настроек в `horizon_drift.toml`.
- **Плавные 60 FPS анимации без лагов**: весь Direct2D-рендер, анимация огня и сохранение рекордов работают в отдельных фоновых потоках (`< 0.04 мс` на главном потоке игры, 0 загрузок в покое).

**Установка:**
1. Скачайте последний архив из раздела [Releases](../../releases).
2. Скопируйте `horizon_drift.asi` и `horizon_drift.toml` в папку `mods\` лаунчера VODKA (обычно `%LOCALAPPDATA%\VODKA\mods\`).
3. Запускайте игру — мод работает сразу по умолчанию.
4. Нажмите **`F2`** в игре для открытия хаба статистики и настроек (там же в *Settings → Launch HUD Demo* можно сразу посмотреть демо всех состояний HUD).

## Build from Source

Requires Visual Studio 2022 Build Tools (x64):

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

## License

[MIT](LICENSE) — Author: **Yuskay0** ([GitHub](https://github.com/Yuskay0) · [LibertyCity](https://libertycity.net/user/Yuskay0/))
