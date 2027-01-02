# NEXTGENONE

![NEXTGENONE](Docs/images/image_space.png)

Сетевой тактический экшен-шутер от третьего лица на **Unreal Engine 5.9** (C++ / Blueprint / UMG) с серверной авторитарностью, системой способностей (GAS), физикой передвижения ALS v4, иерархическими конечными автоматами (GCFSM), инвентарём, баллистикой, AI-ботами и поддержкой мультиплеера (Dedicated / Listen Server, EOS / Steam / Direct Connect).

---

> **Впервые в проекте?** Начни с [карты NEXTGENONE](Docs/ProjectMap.md): цель игры, первый запуск, архитектура, направления работы и первые задачи.

## Оглавление

- [Ключевые особенности](#ключевые-особенности)
- [Требования и установка](#требования-и-установка)
- [Скрипты сборки, запуска и тестирования](#скрипты-сборки-запуска-и-тестирования)
- [Консольные и debug-команды](#консольные-и-debug-команды)
- [Архитектура модулей](#архитектура-модулей)
- [Плагины](#плагины)
- [Мультиплеер и сервер](#мультиплеер-и-сервер)
- [Правила и документация](#правила-и-документация)

---

## Ключевые особенности

- **Серверно-авторитарная боевая система и баллистика**: физические снаряды (`ANGBallisticProjectile`), просчёт выстрелов, урона, перезарядки и кулдаунов на сервере через Gameplay Ability System (GAS), защита от атрибуции урона после респавна.
- **Передвижение и смерть (ALS v4)**: интеграция `ALSV4_CPP` (locomotion, mantle, ragdoll) с учётом сетевого authority.
- **Иерархические конечные автоматы (GCFSM)**: раздельные FSM для персонажа (`Character FSM`), интерфейса (`UI FSM`) и поведения AI (`NGAIBehavior`), управляющие выдачей способностей, эффектов, контекстов ввода (Enhanced Input) и жизненным циклом виджетов.
- **Сетевой инвентарь и экипировка**: `FastArray`-репликация слотов со стабильными индексами, репликация экземпляров предметов как subobjects, фрагменты данных (оружие, экипировка, боеприпасы), общие механизмы интеракции с контейнерами и подбираемыми предметами.
- **AI-боты**: серверный `ANGAIController`, `ANGBotCharacter`, поведение на базе `GCFSM`, пространственные запросы через EQS и навигация по NavMesh.
- **Авторизация и лобби**: поддержка входа через Steam (передача билета в EOS) и Epic Games, EOS Lobby до 4 игроков, а также прямое подключение по IPv4/DNS и UDP-порту.

---

## Требования и установка

### Требования
- **OS**: Windows 10/11 (Win64), графика DX12 / SM6 (для Linux-сервера требуется соответствующий toolchain и source build движка).
- **Движок**: **Unreal Engine 5.9** (`EngineAssociation: "5.9"` в [NEXTGENONE.uproject](NEXTGENONE.uproject)).
  - Для запуска редактора и разработки достаточно установленного UE 5.9.
  - Для сборки и упаковки отдельного dedicated-сервера (`NEXTGENONEServer`) требуется **source build** UE с поддержкой server target.
- **IDE / Компилятор**: Visual Studio с поддержкой C++ для Unreal Engine 5.9 (или JetBrains Rider).
- **Git LFS**: обязателен для клонирования бинарных ассетов (`.uasset`, `.umap`, текстуры, меши, аудио и т.д. — см. [.gitattributes](.gitattributes)).

### Первоначальная настройка

1. Установите Git LFS и клонируйте репозиторий:
   ```bash
   git lfs install
   git clone <URL_репозитория>
   cd NEXTGENONE
   ```
2. Сгенерируйте файлы проекта для IDE:
   - Запустите [GenerateProjectFiles.bat](GenerateProjectFiles.bat) (скрипт сам найдёт `.uproject` и путь к UE 5.9 в реестре Windows).
3. Соберите проект:
   - Запустите [Build.bat](Build.bat) или соберите таргет `NEXTGENONEEditor` (`Win64 Development`) из IDE.
4. Запустите редактор:
   - Используйте [RunEditor.bat](RunEditor.bat) или двойной клик по [NEXTGENONE.uproject](NEXTGENONE.uproject).
5. *(Опционально)* Для настройки Steam / EOS ориентируйтесь на шаблон [Config/Steam.example.ini](Config/Steam.example.ini) — реальные ключи и App ID в репозиторий не коммитятся.

---

## Скрипты сборки, запуска и тестирования

### Корневые скрипты (Windows)

| Скрипт | Назначение | Примечание |
| :--- | :--- | :--- |
| [GenerateProjectFiles.bat](GenerateProjectFiles.bat) | Генерирует `.sln` / `.slnx` и проектные файлы | Определяет движок через `EngineAssociation` в реестре |
| [Build.bat](Build.bat) | Собирает `NEXTGENONEEditor Win64 Development` | Перед запуском закройте Unreal Editor, чтобы не блокировать DLL |
| [RunEditor.bat](RunEditor.bat) | Запускает Unreal Editor с текущим проектом | Определяет движок автоматически через реестр |
| [StartEditorFast.cmd](StartEditorFast.cmd) | Собирает `NEXTGENONEEditor` и запускает редактор с флагом `-DDC=...` | Внутри жёстко указан путь `NG_ENGINE=E:\UE_5.9\Engine` (поправьте под свою машину при необходимости) |
| [DeepClean.bat](DeepClean.bat) | Полная очистка сгенерированных файлов | Удаляет `Binaries`, `Intermediate`, `DerivedDataCache`, `Saved`, бинарники плагинов и `*.sln`/`*.slnx`. `Content`, `Config`, `Source` не трогает. Требует подтверждения `[y/N]` |

### Скрипты сервера и автотестов

- **Локальный headless-сервер (для разработки на обычном UE)**:
  ```powershell
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/StartDedicatedServer.ps1 -EditorServer -Port 7777
  ```
  Запускает `UnrealEditor-Cmd.exe` в режиме `-server -NullRHI -nosound` на карте `/Game/Maps/Gameplay` и пишет лог в `Saved/Logs/DedicatedServer.log`.

- **Сборка и упаковка Dedicated Server (требуется source build UE)**:
  ```powershell
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/PackageDedicatedServer.ps1 -EngineRoot X:/UE_Source -Platform Win64
  ```
  Вызывает `RunUAT.bat BuildCookRun -server -noclient`, результат сохраняется в `Saved/ServerPackages/<Platform>`.

- **Запуск собранного Dedicated Server**:
  - Windows:
    ```powershell
    powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/StartDedicatedServer.ps1 -ServerExecutable X:/ServerPackage/NEXTGENONEServer.exe -Port 7777
    ```
  - Linux ([Scripts/StartDedicatedServer.sh](Scripts/StartDedicatedServer.sh)):
    ```bash
    bash Scripts/StartDedicatedServer.sh /path/to/NEXTGENONEServer 7777
    ```

- **Сетевой smoke-тест боевой системы** ([Tools/Testing/Run-NGCombatSmoke.ps1](Tools/Testing/Run-NGCombatSmoke.ps1)):
  Поднимает headless-сервер и 2 клиента с опциональной эмуляцией задержки и потери пакетов (`-LagMs`, `-LossPercent`).

---

## Консольные и debug-команды

Вводятся в игровой/редакторской консоли (`~`).

### AI и навигация

| Команда | По умолчанию | Описание |
| :--- | :--- | :--- |
| `ng.ai.DebugGraph <0\|1>` | `0` | Рисует над ботами активные дорожки, состояния, роли (`Vanguard`/`Flanker`/`Overwatch`) и боевую диагностику C++ AI Graph VM (`UNGAIGraphBehavior`) |
| `ng.AI.DebugJetpack <0\|1>` | `0` | Отрисовывает цели приземления, вектор скорости и EQS-кандидаты джетпака AI |
| `ng.PlanetNav.Debug <0\|1>` | `0` | Визуализирует 360°-покрытие планетарной навигации (`NGPlanetNavComponent`) вокруг камеры/игрока |
| `ng.PlanetNav.AvoidanceWeight <float>` | `1.0` | Сила локального обхода других Pawn в касательной плоскости на `NGPlanetNavComponent` (`0` — выкл) |

### Строительство (Building)

| Команда | По умолчанию | Описание |
| :--- | :--- | :--- |
| `ng.Build.DebugSnap <0\|1\|2>` | `0` | Отладочная отрисовка привязки блоков: `0` — выкл, `1` — polyhedra + кандидаты, `2` — дополнительно `IsClear`-боксы |
| `ng.Build.PreviewInterpSpeed <float>` | `18.0` | Скорость визуальной интерполяции превью-призрака блока (`0` — мгновенно) |
| `ng.Build.SnapHysteresis <float>` | `22.0` | Запас гистерезиса для удержания предыдущей точки привязки (защита от дрожания) |
| `ng.Build.MaxTerrainEmbed <0..0.85>` | `0.60` | Допустимая доля погружения блока в неровный грунт астероида |

### UI и настройки

| Команда | По умолчанию | Описание |
| :--- | :--- | :--- |
| `ng.UI.ShowFPS <0\|1>` | `1` | Показывает или скрывает счётчик FPS в правом верхнем углу экрана |
| `GameSettings.ShowDebugInfo <0\|1\|2>` | `0` | Показывает отладочные имена и классы параметров в панели `GameSettings` |

### Редакторские команды (Editor-only)

| Команда | Описание |
| :--- | :--- |
| `NG.WireBuildingGameRoot` | Подключает `FSMState_GameBuilding` в граф `FSMState_GameRoot` (GCFSM) |
| `NG.WireBuildingSubStates` | Подключает подсостояния `Active`, `Picker` и `Demolish` в граф `FSMState_GameBuilding` (GCFSM) |

---

## Архитектура модулей

Исходный код в `Source/` разделён на 6 runtime-модулей со строгим направлением зависимостей:

| Модуль | Назначение | Документация |
| :--- | :--- | :--- |
| **NEXTGENONE** | Основной игровой модуль: GameMode, PlayerController, PlayerState, Character, GAS-способности, баллистика, экипировка, интеракция, команды, AI-боты | [Source/NEXTGENONE/ARCHITECTURE.md](Source/NEXTGENONE/ARCHITECTURE.md) |
| **GameplayFoundation** | Независимое runtime-ядро (без зависимостей от проектных классов, ALS, `UIModule` и `GCFSM`): общие GAS-теги, атрибуты, конфиги состояний, Enhanced Input, серверный `FastArray`-инвентарь и фрагменты предметов | [Source/GameplayFoundation/ARCHITECTURE.md](Source/GameplayFoundation/ARCHITECTURE.md) |
| **UIModule** | Общие механизмы UI и HFSM: базовые состояния (`UHFSMState`), `UPlayerInputSubsystem`, шаблоны и монтирование виджетов, UI-слоты инвентаря, подсистема маркеров | [Source/UIModule/ARCHITECTURE.md](Source/UIModule/ARCHITECTURE.md) |
| **OnlineServices** | Авторизация (Steam, Epic Games), EOS Lobby (до 4 игроков) и прямое подключение по IPv4/DNS (`UNGConnectionSubsystem`, `UNGConnectionPanel`) | [Source/OnlineServices/ARCHITECTURE.md](Source/OnlineServices/ARCHITECTURE.md) |
| **GameSettings** | Пользовательские настройки игры (`UNGGameUserSettings`), аудио/модуляция, настройки управления | — |
| **CommonLoadingScreen** | Экран загрузки и его настройки (`CommonLoadingScreenSettings`) | — |

### Базовые правила зависимостей и владения состоянием
- `GameplayFoundation` не зависит от `NEXTGENONE`, `UIModule`, `ALSV4_CPP` и `GCFSM`.
- `UIModule` не зависит от игровых классов `NEXTGENONE` и `GameplayFoundation`.
- `PlayerState` владеет `AbilitySystemComponent` (ASC), `HealthSet` и инвентарём игрока (`UNGPlayerInventoryManagerComponent`), а `Pawn` выступает текущим Avatar.
- `Character FSM` и `UI FSM` независимы: контроллер не хранит флаги открытых окон для блокировки геймплея — каждый слой управляет своими `InputMappingContext` (IMC) и политикой ввода.

---

## Плагины

В директории `Plugins/` находятся ключевые проектные плагины:
- **ALSV4_CPP** — система анимации и передвижения персонажа (locomotion, mantle, ragdoll).
- **GCFSM** — иерархические конечные автоматы (HFSM) для логики состояний персонажа, UI и AI.
- **GameplayMessageRouter** — шина событий для слабосвязанной коммуникации подсистем.

Также в [NEXTGENONE.uproject](NEXTGENONE.uproject) подключены встроенные плагины UE: `GameplayAbilities`, `Niagara`, `AudioModulation`, `OnlineSubsystemEOS`, `OnlineSubsystemSteam` (Win64), `ModelContextProtocol`, `EditorToolset`.

---

## Мультиплеер и сервер

- **Карта и режим по умолчанию** (см. [Config/DefaultEngine.ini](Config/DefaultEngine.ini)):
  - Карта: `/Game/Maps/Gameplay.Gameplay`
  - GameMode: `/Game/Gameplay/BP_NextgenoneGameMode.BP_NextgenoneGameMode_C`
- **Подключение в игре**: через меню **Esc → Настройки → Сеть** (подключение по IPv4/DNS и порту, последний адрес сохраняется в `GameUserSettings`) либо через панель авторизации и EOS Lobby.
- **Порты**: по умолчанию сервер слушает **UDP 7777**.

---

## Правила и документация

- [AGENTS.md](AGENTS.md) — индекс архитектурных документов модулей.
- [AGENTS.md](AGENTS.md) — общие правила разработки, сборки, работы с кодом, C++/Blueprint и Git.
- Подробная документация по подсистемам находится в папке [Docs/](Docs/):
  - **Геймплей**: `Docs/Gameplay/` (баллистика, экипировка, инвентарь, интеракция, ввод, Character FSM, настройка ботов и EQS, респавн).
  - **Сеть**: `Docs/Networking/` ([ALSAuthority.md](Docs/Networking/ALSAuthority.md), [DedicatedServer.md](Docs/Networking/DedicatedServer.md)).
  - **Тестирование**: [Docs/Testing/MultiplayerCombat.md](Docs/Testing/MultiplayerCombat.md).
