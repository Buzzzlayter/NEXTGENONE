# NextGenOneTests

Тестовый плагин проекта **NEXTGENONE** на Unreal Engine 5.9. Отделяет тестовый код от runtime-модулей игры и использует штатную инфраструктуру UE (`CQTest`, `AutomationTest`, `FActorTestSpawner`, `FPIENetworkComponent`, `FunctionalTesting`).

## Модули

- **`NextGenOneTestsRuntime`** (`Type: DeveloperTool`) — runtime-совместимые тесты (`EAutomationTestFlags_ApplicationContextMask`). Компилируется в `Editor`, `Game` и `Server` (Debug/Development/Test) и исключается из `Shipping`. Зависимости от `UnrealEd` запрещены.
- **`NextGenOneTestsEditor`** (`Type: Editor`) — тесты, требующие редактор и PIE (`EAutomationTestFlags::EditorContext`), включая сетевые тесты `NETWORK_TEST_CLASS` (`FPIENetworkComponent`).

## Правила написания тестов

1. **Test behavior, not implementation** — проверять публичные контракты и наблюдаемое поведение, а не внутреннее устройство.
2. **Prefer real Unreal objects over mocks for integration tests** — использовать реальные `UWorld`, `ANextgenonePlayerState`, `ANextgenoneCharacter`, `UNGPlayerAbilitySystemComponent`, `UGameplayEffect` (через `FActorTestSpawner` / `FTestWorldWrapper` или `FPIENetworkComponent`).
3. **Do not duplicate production logic inside tests** — не повторять бизнес-логику внутри теста, проверять результат через реальный API.
4. **Do not expose private members just for testing** — не открывать приватные поля/методы и не менять production API только ради тестов без обоснования.
5. **Do not use arbitrary delays for asynchronous tests** — вместо фиксированных задержек использовать условное ожидание с таймаутом (`Until`, `UntilServer`, `UntilClient`).
6. **Do not modify failing assertions merely to make tests pass** — при падении ассерта исправлять причину или некорректное ожидание, а не подгонять проверку под баг.
7. **Compilation success is not test success** — успешная сборка не заменяет прогон тестов.
8. **Every bug fix should include a regression test where practical** — по возможности сопровождать исправление бага регрессионным тестом.
9. **Always report actual test execution results** — всегда приводить фактический результат запуска и путь к отчёту (`index.json`).
10. **Изоляция и чистота состояния** — тесты независимы друг от друга; все CVar-переопределения оборачивать в `FScopedTestEnvironment` / `FScopedCVarOverrideInt`.

## Существующие тесты

### GAS Integration (`NextGenOne.GAS.Integration`)
Файл: [NGGASIntegrationTests.cpp](Source/NextGenOneTestsRuntime/Private/GAS/NGGASIntegrationTests.cpp) (`CQTest` + `FActorTestSpawner`, runtime-совместимые).
- `Damage_AbsorbsShieldFirst_ThenHealth_AndBlocksCorpseDamage` — применение `UNGDamageEffect`, поглощение урона `Shield -> Health`, клампинг в 0 и блокировка урона при `TAG_NGDead` (`UNGDeadStateEffect`).
- `AbilitySet_GiveAndRemove_ManagesAbilitiesAndEffectsIdempotently` — выдача и идемпотентное удаление способностей и эффектов через `FNGAbilityGrant` и `FNGGrantedHandles`.
- `Respawn_RebindsPlayerStateASC_AndIsolatesOldPawn` — смена `Pawn` на `ANextgenonePlayerState` (`GetAvatarGeneration()` +1), сброс виталов новой жизни и изоляция старого `Pawn`.
- `Death_StateAndAbilityContract_RejectsLivingAvatar_AndAppliesDeadState` — отказ `UNGDeathAbility` при живом аватаре, переход `UNGCharacterStateMachineComponent::NotifyDeath()` и применение `TAG_NGDead`.
- `EquipmentDefinition_ResolveResources_GrantsAndRemovesAbilitySetCleanly` — разрешение `UNGEquipmentDefinition` / `UNGEquipmentAbilitySet`, выдача без дублей и чистое снятие.

### GAS Network PIE (`NextGenOne.Network.GAS`)
Файлы: [NGGASNetworkPIETests.h](Source/NextGenOneTestsEditor/Private/Network/NGGASNetworkPIETests.h), [NGGASNetworkPIETests.cpp](Source/NextGenOneTestsEditor/Private/Network/NGGASNetworkPIETests.cpp) (`NETWORK_TEST_CLASS` + `FPIENetworkComponent`, Editor-only).
- `ClientReceivesPlayerStateASC_AndReplicatedAbilityGrant` — запуск Dedicated Server + 1 Client в PIE с `ANGGASPIETestGameMode`, выдача способности на сервере и проверка репликации `AvatarActor` и `FGameplayAbilitySpec` на клиент.
- `ServerRespawn_RebindsClientPlayerStateASC_ToNewPawnWithFreshVitals` — респавн через `RestartPlayer` на сервере и проверка перепривязки `AvatarActor` + полных виталов на клиенте.

### Inventory Integration (`NextGenOne.Inventory.Integration`)
Файл: [NGInventoryIntegrationTests.cpp](Source/NextGenOneTestsRuntime/Private/Inventory/NGInventoryIntegrationTests.cpp) (`CQTest` + `FActorTestSpawner`).
- `ItemInstance_StatStacks_AddRemoveAndZeroClamp` — добавление, инкремент, игнорирование неположительных значений и удаление стаков тегов на `UNGInventoryItemInstance`.
- `PlayerInventory_MoveBetweenActionAndStorage_PreservesItemAndUpdatesSlots` — инициализация слотов `BP_NextgenonePlayerState`, перенос предмета между `Action` и `Storage` через `MoveEquipmentItemOnServer`.

### Combat Integration (`NextGenOne.Combat.Integration`)
Файл: [NGCombatIntegrationTests.cpp](Source/NextGenOneTestsRuntime/Private/Combat/NGCombatIntegrationTests.cpp) (`CQTest` + `FActorTestSpawner`).
- `BallisticWeaponDefinition_ValidateDefinition_ChecksContract` — проверка валидации `UNGBallisticWeaponDefinition`.
- `FireCooldown_BlocksImmediateReactivation_AndPersistsAcrossSlotTransfer` — блокировка повторной активации `UNGFireAbility` при активном `UNGFireCooldownEffect` и сохранение кулдауна при переносе оружия между слотами.
- `CombatComponent_IsAiming_TracksWeaponAimingTag` — отслеживание `TAG_NGWeaponAiming` в `UNGCombatComponent::IsAiming()`.

### GCFSM Lifecycle (`GCFSM.Lifecycle`)
Файлы: [GCFSMBaselineTest.cpp](Source/NextGenOneTestsRuntime/Private/GCFSM/GCFSMBaselineTest.cpp), [GCFSMPersistentLifecycleTest.cpp](Source/NextGenOneTestsRuntime/Private/GCFSM/GCFSMPersistentLifecycleTest.cpp).
- `GCFSM.Lifecycle.Baseline` — базовый цикл `UGCFSMSubsystem`, `UGCFSMRootState`, `UGCFSM`, пауза/события, очистка при уничтожении `UWorld` и GC.
- `GCFSM.Lifecycle.Persistent` — персистентный контекст `UGameInstance`, переживающий очистку `UWorld`, `StopPersistentFSMs` и защита от утечки пустого root.

### UIModule HFSM (`UIModule.HFSM`)
Файлы: [HFSMComponentActivationTest.cpp](Source/NextGenOneTestsRuntime/Private/HFSM/HFSMComponentActivationTest.cpp), [HFSMContextOwnershipTest.cpp](Source/NextGenOneTestsRuntime/Private/HFSM/HFSMContextOwnershipTest.cpp), [HFSMStateComponentBaselineTest.cpp](Source/NextGenOneTestsRuntime/Private/HFSM/HFSMStateComponentBaselineTest.cpp), [HFSMStateComponentWorldResolutionTest.cpp](Source/NextGenOneTestsRuntime/Private/HFSM/HFSMStateComponentWorldResolutionTest.cpp).
- `UIModule.HFSM.ComponentActivation` — активация/выход `UHFSMStateComponent` и сохранность прямых биндингов `UInputComponent`.
- `UIModule.HFSM.ContextOwnership` — разрешение владельца (`APlayerController`, `ULocalPlayer`, `AHUD`, `ULayoutWidget`, `UActorComponent`) для `UHFSMLibrary`.
- `UIModule.HFSM.StateComponentBaseline` — `Enter`/`Tick`/`Exit` с миром и проверка `ensure` без мира.
- `UIModule.HFSM.StateComponentWorldResolution` — динамическое разрешение `GetWorld()` и отсутствие висячей ссылки после `DestroyWorld` + GC.

## Запуск из CLI

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tools/Testing/Run-NGAutomation.ps1 -Suite All
```

Поддерживаются `-Suite All|Runtime|GAS|Network|GCFSM|HFSM`, `-Mode Editor|Game|Server` и `-FailOnWarnings`. Отчёты сохраняются в `Saved/Automation/NEXTGENONE/<runId>/index.json` и `summary.json`.
