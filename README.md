# Drift HUD (GTA VI)

[![Build Drift HUD](https://github.com/Yuskay0/Drift-HUD-GTA-VI/actions/workflows/build.yml/badge.svg)](https://github.com/Yuskay0/Drift-HUD-GTA-VI/actions/workflows/build.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![C++20](https://img.shields.io/badge/C%2B%2B20-x86__64--pc--windows--msvc-orange.svg)](src/hd_main.cpp)
[![LibertyCity.net](https://img.shields.io/badge/LibertyCity.net-GTA%20VI%20Mods-2ea44f.svg)](https://libertycity.net/files/gta-6/251928-drift-hud-drift-scoring-telemetry-hub.html)

Drift scoring HUD and telemetry menu for **GTA VI (build 1.0.2.1 · VODKA / VISE / ViceHook)** with 35+ drift and street tricks, animated chain-burn fire effects, procedural UI sounds, 12 career ranks, and an interactive **`F2`** menu.

> Also featured on **[LibertyCity.net](https://libertycity.net/files/gta-6/251928-drift-hud-drift-scoring-telemetry-hub.html)**. Author: **[Yuskay0](https://libertycity.net/user/Yuskay0/)**. Source code and the latest releases are always available here on GitHub.

![Drift HUD In-Game](assets/ingame_drift.jpg)

![HUD States Showcase](assets/hud_showcase.png)

## Features

- **Real-time drift scoring** — calculates points and multipliers from speed, slip angle, distance, and traffic proximity without touching car handling (works with stock cars, Drift Setup kits, and any handling mods).
- **35+ drift & street tricks (26 tracked categories)** — entries, transitions, wall grazes, close passes, slicing between two cars, spins, donuts, and more, with soft procedural UI chimes.
- **Animated chain-burn & payout** — heavy crashes burn unbanked chains in volumetric flames and sparks, while clean chains bank with a grade and personal best tracking.
- **Interactive `F2` menu** — career stats, 12 ranks, full tricks list with counters, and live settings (theme, scale, sound volume, crash sensitivity, HUD demo). Mouse movement and clicks are blocked for the game while the menu is open.
- **Background rendering** — Direct2D rendering, fire animation, and saving run on background threads so it doesn't stutter the game. Zero external DLL dependencies.

![Drift Hub Menu](assets/drift_hub.png)

## Installation

1. Download the latest archive from [Releases](../../releases).
2. Drop `drift_hud.asi` and `drift_hud.toml` into your VODKA `mods\` folder (usually `%LOCALAPPDATA%\VODKA\mods\`).
3. Launch GTA VI — works right away. Press **`F2`** in-game for stats and settings.

---

## Описание (RU)

Мод на систему дрифта и HUD для **GTA VI (билд 1.0.2.1 · VODKA / VISE / ViceHook)** — счётчик очков и множителей, 35+ дрифт-трюков, анимация сгорания серии при аварии, мягкие звуки начисления, 12 рангов и интерактивное меню на **`F2`**.

> Мод также опубликован на **[LibertyCity.net](https://libertycity.net/files/gta-6/251928-drift-hud-drift-scoring-telemetry-hub.html)**. Автор: **[Yuskay0](https://libertycity.net/user/Yuskay0/)**. Исходный код и свежие сборки всегда выходят здесь на GitHub.

- **Не трогает физику и хэндлинг машин** — работает как на стоковых авто (включая Drift Setup), так и с любыми дрифт-модами.
- **35+ дрифт-техник и уличных трюков** — разные виды входов, перекладки, касания стен, проход между двумя машинами, развороты, пончики и т.д.
- **Сгорание при аварии** — при сильном столкновении несохранённый счёт сгорает в анимации огня, а чистая серия сохраняется с оценкой и личным рекордом.
- **Меню на `F2`** — статистика, 12 рангов, список трюков со счётчиками и живые настройки (тема, масштаб, громкость, чувствительность аварий, демо HUD). Пока меню открыто, камера и клики в игре блокируются.
- **Без просадок FPS** — рендер и сохранение работают в фоновых потоках, сторонние библиотеки не нужны.

**Установка:**
1. Скачайте последний архив из раздела [Releases](../../releases).
2. Закиньте `drift_hud.asi` и `drift_hud.toml` в папку `mods\` лаунчера VODKA (обычно `%LOCALAPPDATA%\VODKA\mods\`).
3. Запускайте игру — всё работает сразу. Статистика и настройки открываются на **`F2`**.

## Build from Source

Requires Visual Studio 2022 Build Tools (x64):

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

## License

[MIT](LICENSE)
