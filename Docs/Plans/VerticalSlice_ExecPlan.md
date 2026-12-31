# Вертикальный срез NEXTGENONE: «Крушение на астероиде — Вылазка, Бой, Добыча, База»

Этот ExecPlan является живым документом. Секции `Progress`, `Surprises & Discoveries`, `Decision Log` и `Outcomes & Retrospective` должны обновляться по мере продвижения работы.

Этот документ ведётся в соответствии с `PLANS.md` в корне репозитория (`S:\NEXTGENONE\PLANS.md`).

---

## Purpose / Big Picture

После выполнения этого плана **NEXTGENONE** перестанет быть разрозненной технологической песочницей и станет **цельным, воспроизводимым и сетевым (1–2+ игрока) 10–15-минутным вертикальным срезом** коммерческого качества на карте `Content/Space/L_SolarSystemPrototype.umap`.

Что игрок (на клавиатуре/мыши или геймпаде, в одиночку или в кооперативе) сможет сделать от начала до конца без единой ручной консольной команды:

1. **Пробудиться среди обломков шаттла** на реалистичном 4K Nanite-астероиде под живым солнцем и кольцами газового гиганта, сразу увидеть аварийно мигающий контейнер и без «стены текста» понять первый шаг.
2. **Подобрать снаряжение и базовые ресурсы**, перелететь на джетпаке (с управляемым 0G-дампером на границе гравитации) к оторванному грузовому отсеку и спокойно встать на наклонную обшивку.
3. **Принять динамичный бой против отряда роботов** (3 пехотинца + 2 меха `BP_NGBot_Mech`) с мгновенным откликом выстрелов, серверными hit/kill-маркерами и плотным звуком, а после победы собрать **Энергоядро** и стройматериалы из выпавшего лута.
4. **Вернуться на точку крушения и построить/укрепить первый аванпост** через модульную систему строительства (`NGBuildComponent` с 3D-иконками, расходом ресурсов из инвентаря и прочностью блоков), вставить Энергоядро в генератор — в жилом модуле загорится тёплый свет и включится маяк базы, видимый издалека и на карте.
5. **Отразить короткую контратаку ботов из собственного укрытия**, наблюдая реальный урон пуль и ракет по постройкам, обрушение неподдержанных блоков и выпадение ресурсов.
6. **Открыть плавную планетарную карту**, отдалиться от своего освещённого аванпоста до масштаба всей солнечной системы и увидеть **дальний орбитальный сигнал** на другом небесном теле — эмоциональный финал вертикального среза и мотивацию строить собственный корабль.

---

## Progress

- [x] (2026-12-31 19:45Z) Проведён аудит всех 39 веток Codex и 9 чатов Antigravity, зафиксирована сводная выжимка в `Docs/Plans/AllChatsWorkSummary.md` и стандарт `PLANS.md`.
- [ ] **Milestone 0 — Стабилизация WIP и чистый базовый срез:** проверить и довести до зелёной сборки текущие локальные правки (`BuildCost`/урон построек, 0G-полёт, плавная карта, материал астероида, 5 ботов), исправить раннюю подписку `NGInventoryPanel`, прогнать `Run-NGAutomation.ps1 -Suite All` и зафиксировать чистый коммит в `origin/main`.
- [ ] **Milestone 1 — Сценарий и Core Loop «Крушение»:** реализовать реплицируемый серверный контроллер этапов вертикального среза (`ANGVerticalSliceDirector` / компонент состояния), 5 этапов пролога, генератор базы (включение света и маяка), дроп Энергоядра и стройматериалов с ботов/контейнеров, а также компактный виджет цели и маркеры точек интереса. Подготовить короткую черновую катсцену первого появления в космосе и безопасную передачу управления к началу вылазки по [дизайну «Крушение»](../GameDesign/Крушение.md); доводка постановки относится к M3.
- [ ] **Milestone 2 — Ощущение стрельбы, полёта, боя и стройки (Game Feel):** внедрить локальный отклик выстрела без двойной косметики и серверные hit/kill-маркеры (`WeaponTODO.md` п. 2 и 4), плотные звуки оружия/джетпака/стройки, мягкую границу/авто-возврат в 0G, доводку поведения отряда ботов на астероиде (включая стрельбу по укрытиям и волну контратаки).
- [ ] **Milestone 3 — Визуальная режиссура сцены, читаемость и UX (KBM + Gamepad):** собрать на `L_SolarSystemPrototype.umap` 3 читаемых ориентира (обломки шаттла + жилой модуль со светом, разлом + грузовой отсек с маяком, дальний орбитальный сигнал на карте), добавить `VertexColor` в `NGCelestialBody` для планет на горизонте, настроить единый HUD, хинты управления и пройти полный маршрут на геймпаде и KBM.
- [ ] **Milestone 4 — Кооперативная верификация, автотесты и шоукейс:** добавить интеграционные/сетевые тесты в `Plugins/NextGenOneTests` (сценарий + late join, цикл стройки и разрушения, 0G-дампер), провести прогон Dedicated Server + 2 клиента (включая RTT/loss и респавн) и снять контрольную серию скриншотов / 60–90-секундный ролик цикла.

---

## Surprises & Discoveries

- **Observation:** На 2026-12-31 в рабочем дереве `S:\NEXTGENONE` накопилось **284 незакоммиченных изменения** (из них 50 в `Source/`/`Plugins/`/`Config/`/`Tools/` и 234 в `Content/`), включая часть файлов, уже добавленных в индекс Git (`A`/`AM` — UI-материалы и `InputAction` строительства).
  **Evidence:** Вывод `git status -s` от 2026-12-31: несохранённый/незакоммиченный комбайн сегодняшних фич (стоимость/прочность/обрушение построек, 0G-дампер, плавный UV-зум карты, 4K displacement материал астероида, 5 ботов на `L_SolarSystemPrototype.umap`). Перед стартом новых фич этот срез нужно аккуратно проверить, сохранить карту/ассеты в редакторе и чисто закоммитить, чтобы иметь надёжную точку отката.

- **Observation:** В `NGInventoryPanel` источник инвентаря сейчас разрешается однократно в `NativeConstruct`, из-за чего при раннем создании панели до репликации `PlayerState` панель может остаться без подписки на инвентарь.
  **Evidence:** Зафиксировано в `Docs/Architecture/ScenarioFlow.md` (раздел «Инвентарь и исходная проблема Action-панели»). В вертикальном срезе, где подбор предметов и расход `BuildCost` критичны, это нужно починить в Milestone 0.

- **Observation:** Новый 22-сантиметровый Nanite-дисплейсмент в `M_Asteroid_IcelandicCrackedRock` визуально скрывает часть зелёной сетки `RecastNavMesh-Default` под выступающими камнями (чисто визуально — `Draw Offset` по умолчанию мал) и может требовать согласования `MaxStepHeight` / коллизии капсулы на резких стыках (`SM_Panel_1_Merged4`, `SM_Panel_1_Merged152`).
  **Evidence:** Чат Antigravity #1 и Codex #1 от 2026-12-31.

- **Observation:** В `Source/NEXTGENONE/Gameplay/Space/NGCelestialBody.cpp` процедурный рельеф меняет геометрию вершин, но `VertexColors` не заполняются — из-за этого материалы дальних планет не видят высоту гор, склоны и кратеры.
  **Evidence:** Аудит `NGCelestialBody.cpp` из чата Antigravity #3.

- **Observation:** При открытом Unreal Editor с активным Live Coding полная сборка `NEXTGENONEEditor` может блокироваться DLL или фоновым `UnrealEditor-Cmd.exe` (`LNK1104`).
  **Evidence:** Чат Antigravity #2 от 2026-12-31 (`PID 34060` держал `UnrealEditor-UIModule.dll`). Для проверки компиляции при открытом редакторе используется `python ng.py live` (или таргет `NEXTGENONE Win64 Development`), а полная сборка `NEXTGENONEEditor` выполняется в согласованном окне при закрытом редакторе.

---

## Decision Log

- **Decision:** Строить вертикальный срез вокруг **уже существующей карты `Content/Space/L_SolarSystemPrototype.umap`**, объединив задумку `Docs/GameDesign/Крушение.md` и уже работающий отряд ботов + модульное строительство.
  **Rationale:** На этой карте уже работают процедурная солнечная система, Nanite-астероид с 4K-дисплейсментом, радиальная гравитация, 0G-дампер, многомасштабная карта и 5 ботов на NavMesh. Создание новой пустой карты откатило бы проект на недели назад.
  **Date/Author:** 2026-12-31 / Antigravity (по материалам всех чатов и `Docs/GameDesign/`).

- **Decision:** Для вертикального среза реализовать **компактный серверно-авторитарный контроллер этапов (`ANGVerticalSliceDirector` + реплицируемый снимок состояния)**, совместимый с `GCFSM` и контрактами `Docs/Architecture/ScenarioFlow.md`, вместо немедленного построения гигантского универсального редактора графов для всех будущих квестов.
  **Rationale:** `ScenarioFlow.md` прямо требует не вводить избыточную абстракцию до подтверждённого игрового цикла, но при этом соблюдать главный контракт: сервер владеет этапами, реплицирует актуальный снимок (поддержка late join), а клиенты/UI только подписываются на изменение снимка.
  **Date/Author:** 2026-12-31 / Antigravity.

- **Decision:** Сохранить строгие границы модулей: никакой логики вертикального среза в `GameplayFoundation` и `UIModule`; вся игровая оркестрация живёт в `Source/NEXTGENONE/`, универсальные виджеты/маркеры/карта — в `Source/UIModule/`, а все новые тесты — в `Plugins/NextGenOneTests/`.
  **Rationale:** Закреплено в `Source/NEXTGENONE/ARCHITECTURE.md`, `Source/GameplayFoundation/ARCHITECTURE.md`, `Source/UIModule/ARCHITECTURE.md`, `Plugins/NextGenOneTests/ARCHITECTURE.md`.
  **Date/Author:** 2026-12-31 / Antigravity.

- **Decision:** Отложить постройку и пилотирование собственного космического корабля, систему крафта верстаков и кастомизацию сменных конечностей робота за пределы этого вертикального среза — обозначить их в финале среза через **дальний орбитальный сигнал на карте**.
  **Rationale:** Эти системы требуют отдельных крупных циклов разработки; вертикальный срез должен сфокусироваться на идеальном исполнении уже имеющихся механик (космос, гравитация/джетпак/0G, шутер, AI-боты, инвентарь, модульное строительство с разрушаемостью, кооператив) и дать завершённый эмоциональный опыт за 10–15 минут.
  **Date/Author:** 2026-12-31 / Antigravity.

---

- **Decision:** Добавить ASUS ROG Ally со SteamOS, подключённый к телевизору, как целевое устройство личного плейтеста владельца. Сначала проверить упакованный Win64-клиент через Proton (совместимость пока не установлена), а не только PIE: пройти путь от запуска и меню до окончания игрового цикла с геймпадом, без необходимости брать мышь или клавиатуру. Если обнаружатся блокирующие ограничения Proton или выигрыш от нативного Linux-клиента окажется существенным, отдельно оценить Linux toolchain и упаковку.
  **Rationale:** Управление на диване входит в целевой опыт игры. Упаковка и доставка идентифицируемых по коммиту Development-сборок позволят быстрее сравнивать гипотезы управления и Game Feel. Профиль графики, разрешение, режим питания и измеримые бюджеты производительности согласовать после первого базового прогона на реальном устройстве; не считать их уже проверенными.
  **Date/Author:** 2027-01-01 / Александр (направление плейтестов).

- **Decision:** Первый личный плейтест на Ally строим вокруг цельной первой вылазки с интересной начальной катсценой появления в космосе, а не отдельной демонстрации технологии.
  **Rationale:** Важно сначала показать масштаб и загадку мира, затем дать игроку управление и понятную причину для первой вылазки. Черновой вариант катсцены и критерии предложены в [Крушение](../GameDesign/Крушение.md); постановку утвердим по прототипу, не подменяя ей игровой цикл.
  **Date/Author:** 2027-01-01 / Александр (направление первой игровой сессии).

## Outcomes & Retrospective

*Секция будет заполняться после завершения каждого Milestone. На момент создания плана (2026-12-31) выполнен полный аудит истории разработки, зафиксирован `PLANS.md`, подготовлена сводная выжимка всех чатов (`Docs/Plans/AllChatsWorkSummary.md`) и сформирован настоящий ExecPlan.*

---

## Context and Orientation

**NEXTGENONE** — сетевой проект на **Unreal Engine 5.9** (`E:\UE_5.9`), расположенный в `S:\NEXTGENONE\NEXTGENONE.uproject`.

### Модульная структура и ключевые файлы

- **`Source/GameplayFoundation/`** — независимое runtime-ядро (GAS-теги, `HealthSet`, `UNGControlStateDefinition`, Enhanced Input, `FastArray`-инвентарь `UNGInventoryManagerComponent`, `UNGInventoryItemInstance`). Не зависит от `NEXTGENONE`, `UIModule`, `ALSV4_CPP`, `GCFSM`.
- **`Source/UIModule/`** — общие UI- и HFSM-механизмы (`UHFSMState`, `UHFSMStateComponent`, `UPlayerInputSubsystem`, `UUILayoutTemplate`, `UUIWidgetMounterComponent`, универсальные хинты `Source/UIModule/Public/Input/UIInputHintWidget.h`, карта `Source/UIModule/Public/Map/UIMapCapture.h` и `Source/UIModule/Private/Map/UILevelMapWidget.cpp`, маркеры `UUIMarkerSubsystem`). Не зависит от `NEXTGENONE` и `GameplayFoundation`.
- **`Source/NEXTGENONE/`** — основной игровой модуль:
  - Космос и гравитация: `Gameplay/Space/NGSolarSystemGenerator.{h,cpp}`, `NGCelestialBody.{h,cpp}`, `NGPlayableAsteroid.{h,cpp}`, `NGPlayableAsteroidBake.cpp`, `NGPlayableAsteroidScatter.cpp`, `Gameplay/Gravity/NGGravityWorldSubsystem.{h,cpp}`, `NGGravitySourceComponent.{h,cpp}`.
  - Передвижение и джетпак/0G: `Gameplay/Character/NGCharacterMovementComponent.{h,cpp}` + `Plugins/ALSV4_CPP/Source/ALSV4_CPP/Private/Character/ALSBaseCharacter.cpp`, `ALSCharacterMovementComponent.{h,cpp}`, `ALSCharacterAnimInstance.cpp`.
  - Боёвка и оружие: `Gameplay/Combat/NGBallisticProjectile.{h,cpp}`, `NGRocketProjectile.{h,cpp}`, `NGDamage.{h,cpp}`, `NGWeaponActor.{h,cpp}`, `Gameplay/Abilities/` (`GA_PrimaryAttack`, `GA_Fire`, `GA_Death` и др.).
  - Строительство: `Gameplay/Building/NGBuildComponent.{h,cpp}`, `NGBuiltStructure.{h,cpp}`, `NGBuildPlacement.{h,cpp}`, `NGBuildSnapGeometry.{h,cpp}`, `NGFastBuilding.{h,cpp}`, `NGBuildDefinition.{h,cpp}`, `NGBuildHUD.{h,cpp}`, `NGBuildBlockPickerWidget.{h,cpp}`, `NGBuildIconRenderer.{h,cpp}`.
  - AI и боты: `Gameplay/AI/` (`ANGAIController`, `ANGBotCharacter`, `NGAIGOAPPlanner`, `States/NGAIMoveState.cpp`, `States/NGAIJetpackMoveState.cpp`, `States/NGAITacticalPlanningState.cpp`).
  - UI-адаптеры: `Gameplay/UI/NGWeaponAmmoWidget.{h,cpp}`, `NGAbilitySetVitalsWidget.{h,cpp}`, `NGCharacterMarkerWidget.{h,cpp}`, `NGInteractionWidget.{h,cpp}`, `NGPawnMarkerModel.{h,cpp}`.
- **`Plugins/NextGenOneTests/`** — единый тестовый плагин (`NextGenOneTestsRuntime` для `CQTest`, `NextGenOneTestsEditor` для сетевых PIE-тестов `FPIENetworkComponent`).
- **`Plugins/DynamicItemCapture/`** — студийный рендер 3D-иконок строительных блоков.
- **`Source/OnlineServices/`**, **`Source/GameSettings/`**, **`Source/CommonLoadingScreen/`** — сеть (Steam/EOS/Direct), настройки и экран загрузки.

### Локальные инструменты разработки

- `python ng.py status` — проверка состояния редактора, MCP и проекта.
- `python ng.py build` / `python ng.py live` — офлайн-сборка или Live Coding.
- `python ng.py play` / `python ng.py screenshot` / `python ng.py logs` / `python ng.py test` — запуск PIE, съёмка скриншотов, чтение логов и тестов.
- `powershell -NoProfile -ExecutionPolicy Bypass -File Tools/Testing/Run-NGAutomation.ps1 -Suite All` — прогон всех автотестов с отчётами в `Saved/Automation/NEXTGENONE/<runId>/index.json`.

### Определения проектных терминов

- **ASC (`AbilitySystemComponent`)** — компонент Unreal GAS; в NEXTGENONE им владеет `ANextgenonePlayerState`, а текущий живой `ANextgenoneCharacter` выступает его `AvatarActor`.
- **Character FSM / UI FSM** — независимые иерархические конечные автоматы на плагине `GCFSM`. Character FSM выдаёт и снимает геймплейные способности и `InputMappingContext` (IMC); UI FSM управляет окнами и UI-вводом.
- **0G-дампер (Zero-Gravity Auto-Stabilizer)** — режим полёта в `UNGCharacterMovementComponent`, включающийся при `LocalGravityScale <= ZeroGravityThreshold` (0.08): даёт 3D-ускорение по взгляду камеры и гасит инерцию при отпускании стика/клавиш.
- **Вертикальный срез (Vertical Slice)** — короткий, но полностью законченный по качеству фрагмент игры (10–15 минут), в котором все ключевые системы соединены в единый игровой цикл на финальном или близком к финальному уровне визуала, звука, UX и сети.

---

## Plan of Work

### Milestone 0: Стабилизация сегодняшнего WIP и чистое базовое состояние

Цель этого этапа — превратить текущие 284 локальные правки в стабильную, проверенную и закоммиченную базу, на которую безопасно наращивать игровой цикл.

Сначала проверяем состояние открытого редактора (`python ng.py status`) и убеждаемся, что нет зависших процессов `UnrealEditor-Cmd.exe`. Далее завершаем проверку компиляции и линковки текущего WIP (`BuildCost`, `MaxHealth`/`Health`, обрушение `NGBuiltStructure`, 0G-дампер в `NGCharacterMovementComponent`, плавный GPU UV-зум в `UILevelMapWidget`/`UIMapCapture`, 5 ботов и `M_Asteroid_IcelandicCrackedRock` на `L_SolarSystemPrototype.umap`). Вместе с этим закрываем два локальных дефекта, которые напрямую бьют по качеству вертикального среза:

1. В `Source/NEXTGENONE/Gameplay/UI/` (`NGInventoryPanel` / адаптер инвентаря) исправляем однократную подписку в `NativeConstruct`, чтобы панель гарантированно переподписывалась при поздней репликации `PlayerState` и при респавне `Pawn` (без задержек и таймеров, строго по событию смены `PlayerState`/`Pawn`).
2. Доводим проходимость проблемных стыков `SM_Panel_1_Merged4` и `SM_Panel_1_Merged152` на `L_SolarSystemPrototype.umap` и проверяем, что `RecastNavMesh-Default` корректно покрывает площадку у базы и зону отряда ботов.

После сборки прогоняем полный набор автотестов (`Run-NGAutomation.ps1 -Suite All`), снимаем контрольный скриншот `L_SolarSystemPrototype` в PIE и коммитим проверенный базовый срез.

### Milestone 1: Сквозной игровой цикл и сценарный слой «Крушение»

Цель этого этапа — соединить разрозненные механики (инвентарь, джетпак, бой, боты, строительство, карта) в единую серверно-авторитарную цепочку из 5 этапов с поддержкой кооператива и позднего подключения (`late join`).

В новом подкаталоге `Source/NEXTGENONE/Gameplay/Scenario/` создаём компактную, чисто разделённую систему:

- **`ENGVerticalSliceStage` (`UENUM`) и `FNGVerticalSliceSnapshot` (`USTRUCT`)**: перечисление этапов (`CrashWakeup`, `ScavengeAndCross`, `ClearCargoHold`, `PowerAndFortifyBase`, `DefendOutpost`, `SignalDiscovered`), текущий прогресс (счётчик оставшихся врагов, собрано ли Энергоядро, построено ли минимальное укрытие, запитан ли генератор) и активная точка интереса (мировая позиция + локализованный краткий заголовок цели).
- **`ANGVerticalSliceDirector` (реплицируемый `AActor`, `bAlwaysRelevant = true`, владелец — сервер)**: хранит `ReplicatedUsing=OnRep_Snapshot` снимок `FNGVerticalSliceSnapshot`, подписывается на события существующих систем без дублирования их состояния:
  - открытие/подбор стартового аварийного контейнера (`UNGInventoryManagerComponent` / интеракция) переводит этап `CrashWakeup` → `ScavengeAndCross`;
  - вход любого игрока в зону грузового отсека или начало боя с отрядом переводит `ScavengeAndCross` → `ClearCargoHold`;
  - уничтожение стартового отряда ботов гарантированно спавнит пикап/контейнер с **Энергоядром** и пакетом стройматериалов (`ANGItemPickup` с нужным `ItemDefinition`); подбор Энергоядра переводит `ClearCargoHold` → `PowerAndFortifyBase`;
  - вставка Энергоядра в актор **`ANGBasePowerSocket`** (реплицируемый интерактивный актор на базе) + установка не менее 2 строительных блоков через `UNGBuildComponent` включает освещение жилого модуля, активирует визуальный маяк базы (`UUIMarkerModel`) и запускает этап `DefendOutpost`;
  - на этапе `DefendOutpost` директор спавнит короткую, зрелищную волну контратаки (например, 2 пехотинца + 1 мех на джетпаках с фланга), атакующих игрока и построенное укрытие; после её отражения активируется этап `SignalDiscovered`: на орбите соседнего небесного тела включается **дальний сигнал-маяк** (`UUIMarkerModel`), видимый при отдалении `UILevelMapWidget` до планетарного масштаба.
- Важное правило кооператива из `Docs/GameDesign/Крушение.md`: при входе в этап директор проверяет фактическое состояние мира (если напарник уже принёс Энергоядро или запитал базу — этап не зависает). Поздно подключившийся клиент сразу получает `FNGVerticalSliceSnapshot` через `OnRep_Snapshot`, включает нужный свет на базе и видит актуальную цель.
- В `Source/NEXTGENONE/Gameplay/UI/` добавляем лёгкий `Blueprintable` виджет **`UNGObjectiveBannerWidget`** (`BindWidgetOptional`: заголовок этапа, краткая строка прогресса, опциональная иконка/анимация смены этапа), монтируемый через существующий UI HFSM маунтер без прямых ссылок на `GameMode`.

### Milestone 2: Ощущение стрельбы, полёта, боя и стройки (Game Feel & Combat Juice)

Цель этого этапа — сделать каждую секунду геймплея физически ощутимой и «дорогой», устранив главные шероховатости из `WeaponTODO.md` и чатов.

1. **Отклик стрельбы и подтверждение попаданий (`Source/NEXTGENONE/Gameplay/Combat/`)**:
   - Реализуем пункт 2 из `Docs/Gameplay/WeaponTODO.md`: на `owning client` выстрел немедленно проигрывает локальную вспышку, звук и отдачу с локальным `PredictionKey`/идентификатором, а серверное мультикаст-событие пропускает дублирующую косметику на владельце, но воспроизводит её на наблюдателях. При серверном отказе косметика не списывает патроны и не наносит урон.
   - Реализуем серверно-авторитарную обратную связь попаданий (`ClientNotifyHitFeedback` на контроллере/боевом компоненте): раздельные сигналы для попадания по щиту, по корпусу/здоровью, по строительному блоку (`NGBuiltStructure`) и подтверждения убийства — привязываем к лаконичному UI-индикатору перекрестия (`hit marker`) и короткому звуковому клику.
   - Заменяем затянутые звуки пистолета, автомата и дробовика на короткие плотные выстрелы (упомянуто в Codex-чате #13) и проверяем баланс времени убийства (TTK) для пехотинцев и мехов, чтобы бой ощущался динамичным, а не «губкой для пуль».
2. **Полёт в 0G и мягкая граница космоса (`Source/NEXTGENONE/Gameplay/Character/NGCharacterMovementComponent.*`)**:
   - Дополняем уже внедрённый 0G-дампер мягким «навигационным барьером» (например, при удалении от стартового астероида дальше настраиваемого радиуса `MaxSafeOrbitalRadius` включается предупреждение на HUD «Возврат в зону гравитации» и плавный корректирующий импульс к астероиду, чтобы игрок никогда не потерялся навсегда в пустоте во время демо).
   - Подключаем звук/VFX работы джетпака и торможения дампера, а также индикатор топлива/энергии джетпака в `UNGAbilitySetVitalsWidget`.
3. **Тактильность строительства и боты против базы (`Source/NEXTGENONE/Gameplay/Building/`, `Gameplay/AI/`)**:
   - Добавляем события (C++ делегаты / `GameplayCue` или `BlueprintImplementableEvent`) на установку блока, снос, попадание по блоку и обрушение, чтобы подключить звук и искры/пыль без жёстких `/Game`-путей в C++.
   - Убеждаемся, что `ANGAIController` и тактические стейты (`NGAITacticalPlanningState`, `NGAIJetpackMoveState`) умеют атаковать игрока за укрытием (включая разрушение блоков ракетой/огнём) и корректно восстанавливаются, если бот слетел со склона астероида.

### Milestone 3: Визуальная режиссура сцены, читаемость и UX (KBM + Gamepad)

Цель этого этапа — превратить `L_SolarSystemPrototype.umap` в запоминающуюся, интуитивно читаемую локацию без «костыльных» текстовых подсказок поверх экрана.

1. **Три визуальных ориентира на астероиде (`L_SolarSystemPrototype.umap`)**:
   - **Точка старта (Обломки шаттла + Жилой модуль):** полутёмный остов, рядом мигающий аварийный контейнер (визуальный магнит первых 5 секунд), пустое гнездо генератора `ANGBasePowerSocket` с тусклым красным/янтарным индикатором, который после подачи Энергоядра зажигает тёплый свет внутри и вокруг модуля + вертикальный луч/маяк базы.
   - **Разлом и Грузовой отсек (Точка боя и добычи):** на расстоянии уверенного перелёта на джетпаке (25–45 м), освещённый холодным аварийным светом, с наклонной обшивкой и позициями для 2 мехов + 3 пехотинцев.
   - **Дальний орбитальный сигнал:** визуальный маяк в пространстве и на `UILevelMapWidget` при отдалении камеры в эклиптику.
2. **Визуальный апгрейд планет на горизонте (`Source/NEXTGENONE/Gameplay/Space/NGCelestialBody.cpp`)**:
   - В `GenerateSurface` записываем в `VertexColors` вершин нормализованную высоту (`R`), крутизну склона (`G`) и маску кратеров/широты (`B`), чтобы материал планет на небе заиграл реальным рельефом (горы, низменности, кратеры).
3. **Единый HUD, карта и полный проход на геймпаде**:
   - Проверяем, что на экране одновременно нет визуального шума: виталы (щит/HP/джетпак), патроны, компактная цель сценария, контекстная панель хинтов `UUIInputHintsWidget` (автоматически меняющаяся при переключении KBM ↔ Gamepad).
   - На карте `UILevelMapWidget` отображаются маркеры игрока, базы (после запитки), грузового отсека, напарников и дальнего сигнала.
   - Выполняем полный контрольный прогон с геймпадом: ходьба по дуге астероида, джетпак, посадка на наклонную обшивку, прицеливание и стрельба, открытие инвентаря и контейнера, выбор блоков в `UNGBuildBlockPickerWidget`, постройка укрытия, зум планетарной карты.

### Milestone 4: Кооперативная верификация, автотесты и шоукейс-ролик

Цель этого этапа — доказать цифрами, логами и видео, что вертикальный срез стабильно работает в сети и готов к показу игрокам/издателям.

1. **Автотесты в `Plugins/NextGenOneTests/`**:
   - `NGVerticalSliceScenarioTests.cpp` (`NextGenOneTestsRuntime` + сетевой тест в `NextGenOneTestsEditor`): проверка переходов всех 5 этапов, защиты от повторного срабатывания и получения актуального снимка при `late join`.
   - Расширение `NGBuildSnapTests.cpp` / новый `NGBuildLoopIntegrationTests.cpp`: проверка списания `BuildCost`, отказа при нехватке ресурсов, возврата при `Demolish`/`Undo`, нанесения урона постройке, каскадного обрушения неподдержанных блоков и спавна `ANGItemPickup`.
   - Расширение `NGGravityMovementTests.cpp`: проверка входа в `IsZeroGravityFlightActive()`, затухания скорости при отпускании управления и срабатывания мягкого возврата на границе орбитального радиуса.
2. **Сетевая проверка (Dedicated Server + 2 клиента)**:
   - Запуск локального headless-сервера (`Scripts/StartDedicatedServer.ps1 -EditorServer`) и 2 клиентов на `L_SolarSystemPrototype` (плюс прогон с эмуляцией `PktLag=80`, `PktLoss=2`): проверка синхронизации движения по астероиду и наклонным панелям, совместного боя с 5 ботами, строительства/разрушения укрытий, общего света базы, респавна и позднего подключения.
3. **Шоукейс-материалы**:
   - Серия чистых скриншотов через `python ng.py screenshot` (общий план космоса и астероида, бой с мехами, строительство укрытия с ПКМ-пикером, освещённая база после вставки Энергоядра, планетарная карта с дальним сигналом) и запись 60–90-секундного геймплейного ролика одного непрерывного прохода.

---

## Concrete Steps

Все команды выполняются из корня репозитория `S:\NEXTGENONE` в Windows PowerShell 5.1.

### Шаг 1. Проверка статуса окружения и чистоты процессов (Milestone 0)

```powershell
python ng.py status
git status -s
```

Ожидаемый результат: видно состояние редактора/MCP, отсутствуют посторонние зависшие процессы `UnrealEditor-Cmd.exe`.

### Шаг 2. Сборка и прогон базовых автотестов (после каждого Milestone)

Если Unreal Editor открыт (Live Coding):

```powershell
python ng.py live
```

Если Unreal Editor закрыт (полная офлайн-сборка Editor target):

```powershell
& "E:\UE_5.9\Engine\Build\BatchFiles\Build.bat" NEXTGENONEEditor Win64 Development -project="S:\NEXTGENONE\NEXTGENONE.uproject" -waitmutex
```

Прогон всех автотестов с отчётом:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tools/Testing/Run-NGAutomation.ps1 -Suite All
```

Ожидаемый результат: код возврата `0`, `0 failed` в `Saved/Automation/NEXTGENONE/<runId>/summary.json` и `index.json`.

### Шаг 3. Проверка в PIE и визуальная фиксация

```powershell
python ng.py play
python ng.py screenshot
python ng.py logs
```

### Шаг 4. Сетевой прогон (Milestone 4)

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/StartDedicatedServer.ps1 -EditorServer -Port 7777
```

Подключение двух клиентов и проверка логов `Saved/Logs/DedicatedServer.log` на отсутствие `Error`, `Ensure`, `Accessed None` и рассинхронов репликации.

---

## Validation and Acceptance

Вертикальный срез считается принятым, когда выполнены **все** следующие наблюдаемые критерии:

1. **Сборка и тесты:** `NEXTGENONEEditor Win64 Development` и `NEXTGENONE Win64 Development` собираются без ошибок; `Run-NGAutomation.ps1 -Suite All` завершается с `0` падений (включая новые тесты сценария, цикла стройки и 0G-полёта).
2. **Полный одиночный проход без консоли:** на карте `L_SolarSystemPrototype.umap` игрок проходит все 5 этапов (`CrashWakeup` → `ScavengeAndCross` → `ClearCargoHold` → `PowerAndFortifyBase` → `DefendOutpost` → `SignalDiscovered`) за 8–15 минут без единой консольной команды и без потери ориентации в 0G.
3. **Качество стрельбы и разрушаемости:** локальный выстрел ощущается мгновенно и без двойного звука/вспышки; попадания по врагам и постройкам дают серверно-подтверждённый отклик; разрушение опоры укрытия ракетой обрушивает зависимые блоки и роняет лут.
4. **Комфорт KBM + Gamepad:** переключение между клавиатурой/мышью и геймпадом на лету обновляет все хинты (`UUIInputHintsWidget`), а полёт, ходьба по астероиду, выбор блоков стройки и зум карты работают плавно на обоих устройствах.
5. **Кооператив (Dedicated Server + 2 клиента):** второй игрок видит ту же ориентацию корпуса на астероиде, те же постройки и их разрушение, общий свет базы и актуальный этап сценария даже при подключении в середине прохождения и после респавна.
6. **Чистота логов и визуал:** в логах PIE и Dedicated Server нет критических ошибок и спама `Accessed None`; снята контрольная серия скриншотов и записан 60–90-секундный ролик полного цикла.

---

## Idempotence and Recovery

- **Защита текущей работы пользователя:** перед любыми Git-операциями проверяется `git status -s`. Нельзя выполнять `git reset --hard`, `git clean` или массово пересохранять несвязанные `.uasset`/`.umap`. Если редактор открыт и у пользователя идёт сеанс PIE — не прерывать его.
- **Идемпотентность этапов сценария:** все переходы `ANGVerticalSliceDirector` проверяют текущий этап и фактическое состояние мира; повторное событие подбора, смерти или взаимодействия не вызывает двойного перехода или двойного спавна волны.
- **Откат:** каждый Milestone фиксируется отдельным чистым коммитом в `origin/main` только после зелёной сборки и прогона тестов; при регрессии конкретный Milestone можно откатить точечным `git revert`, не ломая предыдущие этапы.
- **Восстановление генерации материалов/ассетов:** процедурные скрипты в `Tools/Space/` (`Apply-RealisticAsteroidMaterial.py`, `Apply-PanelTraversal.py` и др.) идемпотентны и позволяют повторно применить настройки материала астероида при необходимости.

---

## Artifacts and Notes

- Сводная выжимка всех чатов Codex и Antigravity: `Docs/Plans/AllChatsWorkSummary.md`.
- Геймдизайн-основа вертикального среза: `Docs/GameDesign/00 NEXTGENONE.md`, `Docs/GameDesign/Замысел NEXTGENONE.md`, `Docs/GameDesign/Крушение.md`, `Docs/GameDesign/Полигон движения.md`.
- Технические ориентиры и открытые проверки: `Docs/Gameplay/WeaponTODO.md`, `Docs/Architecture/ScenarioFlow.md`, `Docs/TechnicalTODO.md`.
- Последний контрольный скриншот отряда ботов на астероиде: `Saved/Automation/NG/pie-squad-mechs-humans-20261231-220614.png`.
- Отчёты автотестов: `Saved/Automation/NEXTGENONE/<runId>/index.json` и `summary.json`.

---

## Interfaces and Dependencies

### Допустимые зависимости модулей

- `Source/NEXTGENONE/Gameplay/Scenario/` зависит только от `NEXTGENONE`, `GameplayFoundation`, `UIModule` (через модели маркеров и UI-контракты) и `GCFSM`.
- `Source/GameplayFoundation/` и `Source/UIModule/` **не получают** обратных зависимостей на `NEXTGENONE`.
- `Plugins/NextGenOneTests/` тестирует только публичные контракты, не открывая приватные члены через `friend`.

### Ключевые новые C++ контракты (Milestone 1–2)

В `Source/NEXTGENONE/Gameplay/Scenario/NGVerticalSliceTypes.h`:
- `UENUM(BlueprintType) enum class ENGVerticalSliceStage : uint8 { CrashWakeup, ScavengeAndCross, ClearCargoHold, PowerAndFortifyBase, DefendOutpost, SignalDiscovered };`
- `USTRUCT(BlueprintType) struct FNGVerticalSliceSnapshot` — `Stage`, `RemainingHostiles`, `bHasPowerCore`, `BuiltBlocksCount`, `RequiredBlocksCount`, `bBasePowered`, `ActiveObjectiveTitle`, `ActiveObjectiveLocation`, `Revision`.

В `Source/NEXTGENONE/Gameplay/Scenario/NGVerticalSliceDirector.h`:
- `class NEXTGENONE_API ANGVerticalSliceDirector : public AActor` (`bReplicates = true`, `bAlwaysRelevant = true`).
- `const FNGVerticalSliceSnapshot& GetSnapshot() const;`
- `DECLARE_MULTICAST_DELEGATE_OneParam(FOnVerticalSliceSnapshotChanged, const FNGVerticalSliceSnapshot&);`
- Серверные точки уведомления (`NotifyCrashContainerLooted`, `NotifyPowerCoreCollected`, `NotifyBasePowered`, `NotifyStructurePlaced`, `NotifyScenarioBotEliminated`) с проверкой `HasAuthority()` и идемпотентностью.

В `Source/NEXTGENONE/Gameplay/Scenario/NGBasePowerSocket.h`:
- `class NEXTGENONE_API ANGBasePowerSocket : public AActor` — интерактивный реплицируемый актор базы (`bIsPowered`, `OnRep_IsPowered`, `BlueprintImplementableEvent OnPowerStateChanged(bool bPowered)` для включения света, эмиссива и звука в Blueprint).

В `Source/NEXTGENONE/Gameplay/Combat/`:
- Локальный `FNGPredictedShotId` / фильтр дублирования косметики на `owning client` и клиентский RPC `ClientReceiveHitFeedback(ENGHitFeedbackType FeedbackType, FVector_NetQuantize HitLocation)` для серверно-подтверждённых hit/kill-маркеров (с различением `Shield`, `Health`, `Structure`, `Kill`).
