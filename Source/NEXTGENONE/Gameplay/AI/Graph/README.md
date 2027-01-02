# C++ Async AI Graph VM (`UNGAIGraphBehavior`)

Нативная асинхронная машина состояний для AI-поведений на C++. Позволяет описывать граф поведения декларативно в коде (без Blueprint-графов GCFSM) и переиспользовать существующие C++ действия `UNGAIActionState`.

## Интеграция с `ANGAIController`

- `UNGAIBehavior::UsesNativeGraph()` возвращает `true` у наследников `UNGAIGraphBehavior`.
- `ANGAIController` автоматически определяет тип поведения при готовности `Pawn`/ASC:
  - для `UsesNativeGraph() == true` создаёт (или переиспользует) объект поведения и вызывает `StartNativeBehavior` / `TickNativeBehavior` / `StopNativeBehavior` напрямую из C++;
  - для Blueprint-поведений GCFSM сохраняется прежний путь `OnStartBehavior` / `OnStopBehavior`.
- Существующие `UNGAIActionState` (`UNGAIMoveState`, `UNGAIFireBurstState`, `UNGAIEquipItemState`, `UNGAIAbilityState` и др.) подключаются через `BindNativeHost` / `ClearNativeHost` / `NativeTick` без изменений их GCFSM-контракта.

## Модель графа

Граф объявляется один раз в `BuildGraph()`:

- **Дорожки (`AddLane`)** — независимые параллельные конечные автоматы (например, `Locomotion` и `Combat`).
- **Узлы:**
  - `AddState(Name, OnEnter, OnTick, OnExit)` — лёгкое C++ состояние;
  - `AddWaitState(Name, DurationSeconds, CompletedEvent)` — асинхронная пауза по таймеру;
  - `AddActionState<ActionT>(Name, Configure)` — переиспользуемый `UNGAIActionState`, результат которого (`Succeeded` / `Failed` / кастомное событие) маршрутизируется обратно в дорожку.
- **Переходы:**
  - `AddTransition(From, Event, To, Guard)` — переход из конкретного состояния (приоритетнее wildcard);
  - `AddAnyTransition(Event, To, Guard)` — переход из любого состояния дорожки.
- **Асинхронность:** `PostEvent` / `PostEventAll` ставят событие в очередь и выполняют переходы на следующем тике (`SetTimerForNextTick`), исключая реентрантность внутри `Enter` / `Exit` и GAS/PathFollowing коллбэков. Защита от циклов — `MaxTransitionsPerPump = 16`.

## Союзный робот (`UNGAlliedRobotBehavior`)

Расположение: `Gameplay/AI/Behaviors/NGAlliedRobotBehavior.{h,cpp}`.

- **Дорожка `Locomotion`:** `Standby` ↔ `EscortLeader` (`FollowLeader`) ↔ `AdvanceToTarget` (`LastKnownTarget`, только в пределах поводка `EscortLeashDistance`) + `MoveCooldown`.
- **Дорожка `Combat`:** `CombatIdle` → `EquipWeapon` (автопоиск оружия в инвентаре или `WeaponItemClass`) / `Reload` (`TAG_NGReloadInput`) / `FireBurst` (`UNGAIFireBurstState` при чистой линии огня) → `FireCooldown` → `CombatIdle`.
- **Наблюдатель:** подписка на `UNGAIMemoryComponent::OnMemoryUpdated` + лёгкий таймер `BrainEvaluateInterval` (`0.25s`).

### Настройка бота

На экземпляре или Blueprint наследника `ANGBotCharacter`:
1. `AI Behavior Class` = `AI Behavior - Allied Robot (C++ Graph)` (`UNGAlliedRobotBehavior`).
2. `InitialTeamName` = команда игрока.
3. `bEscortTeamLeader = true`, при необходимости настроить `EscortDistance`, `EscortAngleDegrees`, `EscortLeashDistance`.

## Отладка и тесты

- Консольная переменная `ng.ai.DebugGraph 1` рисует активные состояния всех дорожек над роботом в 3D.
- `ExportGraphMermaid()` генерирует `stateDiagram-v2` из фактической топологии графа; `GetGraphDebugSummary()` возвращает компактную строку состояния.
- Runtime-тесты: `NextGenOne.AI.GraphVM` (`Plugins/NextGenOneTests/Source/NextGenOneTestsRuntime/Private/AI/NGAIGraphVMTests.cpp`).
