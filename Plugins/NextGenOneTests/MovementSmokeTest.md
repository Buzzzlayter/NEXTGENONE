# Первый маршрут: движение и остановка

Статус: **инфраструктура в main, сценарий экспериментальный, UBT/PIE NOT RUN**. Первый MVP для базовой карты
`/Game/Maps/Gameplay` (EditorStartupMap в Config/DefaultEngine.ini, карта существует
как Git LFS asset). Содержание карты, начальный spawn/коллизия и реальное поведение
требуют проверки в UE 5.9. Не подменяем реальный мир ручным спауном Pawn или подставной IMC.
Солнечная система и фиксированный старт на астероиде — следующая самостоятельная задача,
а не проверенное покрытие этого теста.

## Запуск

В отдельном чистом checkout на Windows с материализованными LFS assets,
собрать NEXTGENONE Editor UE 5.9 стандартным способом. Не прерывать редактор владельца.
Из корня этого checkout:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tools/Testing/Run-NGAutomation.ps1 -Mode Editor -Filter NGPlaytest.Movement.MoveAndStop
```

Runner запускает свой UnrealEditor-Cmd с -unattended и -nullrhi.
Тест намеренно отказывается от интерактивного процесса и уже активной/очередной PIE.
Проверить, что `Saved/Automation/NEXTGENONE/<runId>/index.json` содержит именно
`NGPlaytest.Movement.MoveAndStop` со статусом Success, и что в Run.log
есть action path, стартовая точка, длительность/дистанция, скорость/величина action после
остановки. Отсутствие теста, timeout, ошибки и NotRun не являются PASS.
Сценарий пока opt-in: пространство имён NGPlaytest не входит в Suite All или Runtime.
До перевода в общую регрессию установить стабильность в трёх отдельных запусках.

## Почему так

1. Один editor-only latent command владеет отдельной standalone PIE с реальными GameMode,
   GameInstance, LocalPlayer и настроенным Pawn. Настройки PIE временные, assets не меняются.
   Проверяем единственный мир и карту, единственного LocalPlayer и его Controller.
2. Ждём CharacterStateMachine.IsGameplayReady(TAG_NGAlive), корректного ASC owner/avatar,
   живого персонажа, IsMovingOnGround, отсутствия блокировки PlayerInputSubsystem,
   EnhancedPlayerInput и реальных mapping keys. До действия убеждаемся, что персонаж и
   action неподвижны. Не ждём фиксированную задержку «на всякий случай».
3. Разрешаем конкретный UInputAction через `Pawn.GameplayInput.InputConfig.FindNativeInputAction(TAG_InputMove)`.
   Это тот же конфиг, который связывает `UNGGameplayInputComponent` с native-обработчиком
   `UNGCharacterInputComponent`; его X направлен вправо, Y вперёд. Проверяем Axis2D и активный
   mapping, а не угадываем asset name или клавишу.
4. FNGInputDriver ограничен одной инжекцией. Enhanced Input получает (0, 1) каждый тик
   в течение 1 игровой секунды. Не вызываем ForwardMovementAction, AddMovementInput,
   Teleport или искусственный RPC из теста: проверяем наблюдаемое поведение настоящего
   входного маршрута. Драйвер снимает только собственную инжекцию на явном Stop, ошибке и
   при разрушении. Не меняет mappings или production API.
5. Должны появиться ненулевой action и горизонтальное перемещение > 50 см, а затем после
   прекращения инжекции скорость <= 10 см/с и величина action <= 0.01 не менее 0.25 игровой
   секунды; персонаж остаётся тем же, живым, grounded и готовым к управлению.
   Дистанция и состояние проверяются с допусками; побитовой повторяемости физики не обещаем.
   Wall-clock deadline для readiness 45 с, для движения/торможения/cleanup по 10 с: зависший
   game time не может повесить латентный сценарий.
6. Завершение фиксирует причину ошибки, прекращает только свою инжекцию и запрашивает
   завершение только своей PIE, ждёт окончания перед переходом к следующему тесту.

### Проверка красного теста

На временной локальной копии теста, без изменения ассетов/production-кода, замените в
единственном вызове Driver.Start значение (0,1) на (0,0). Пересоберите и повторите тот же
фильтр: action/displacement должны дать FAILED и описательную ошибку, а PIE завершиться.
Восстановите строку и повторите три раза. Это **план проверки, ещё не выполнен**.

Тест проверяет инжекцию gameplay action, не физический геймпад, IMC модификаторы конкретной
клавиши, Slate/UI, сеть, рендер, камеру, реальный астероид или путь вылазки. Стартовый map
опирается на реальные PlayerStart и настройки проекта; если он не стабилен, сначала
выделить подходящий проверенный старт, не ослаблять ожидания теста и не обходить readiness.

UE API: [StartContinuousInputInjectionForAction](https://dev.epicgames.com/documentation/unreal-engine/API/Plugins/EnhancedInput/IEnhancedInputSubsystemInterface/StartContinuousI-?lang=en-US),
[FRequestPlaySessionParams](https://dev.epicgames.com/documentation/unreal-engine/API/Editor/UnrealEd/FRequestPlaySessionParams),
[Enhanced Input](https://dev.epicgames.com/documentation/unreal-engine/enhanced-input-in-unreal-engine).
