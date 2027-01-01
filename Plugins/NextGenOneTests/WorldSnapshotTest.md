# WorldSnapshot: повтор одной солнечной системы

Статус: **экспериментальная ветка, UBT/PIE NOT RUN**. Настоящая карта `/Game/Space/L_SolarSystemPrototype` (LFS asset). Не меняем генератор, данные или ассеты.

## Запуск

В отдельном чистом Windows checkout с материализованными LFS assets и собранным UE 5.9 Editor:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tools/Testing/Run-NGAutomation.ps1 -Mode Editor -Filter NGPlaytest.World.SameSeedSnapshot -TimeoutSeconds 300
```

Сценарий отдельно от Suite All; только unattended. В процессе UnrealEditor-Cmd две отдельные, последовательно завершённые standalone PIE. Не использует чужую сессию. При таймауте или ошибке закрывает только свою PIE. Ожидание каждого мира до 90 секунд, завершения до 15. Runner сохраняет обычный index.json / summary.json / Run.log; искать именно NGPlaytest.World.SameSeedSnapshot. Неполный прогон не PASS.

Артефакты: `Saved/Automation/NEXTGENONE/WorldSnapshot/<guid>/run1.json`, `run2.json`, `diff.json` (конкретные пути в Run.log). При ранней ошибке может быть только первый снимок или ни одного.

## Контракт наблюдателя

- Один реальный ANGSolarSystemGenerator, его PCGComponent с запущенным графом, без активной генерации/очистки, доступные managed resources. Для этой карты ожидаются непустые игровые тела и пояс. Пустой результат, неподдерживаемый partitioned PCG или невалидные инстансы не считаются успехом. Не требуем, чтобы PCG выполнил запрос Count полностью (лимит попыток — часть алгоритма).
- Seed берём из реального PCGComponent (генератор устанавливает Definition.Seed). Не подменяем seed, не меняем config. NG celestial bodies только с owner == generator: ID, seed, радиус, локальная роль, зарегистрированные collision-enabled primitive components (профили и enum collision mode), позиция в мире. Дубликат ID, невалидные значения, отсутствие коллизии у игрового тела задерживают готовность и приводят к FAIL по deadline.
- Sun наблюдаем отдельно, исключаем из проверки равенства игровых тел; не сравниваем визуальные компоненты. Позиции тел сохраняем всегда, сравниваем только если generator tick выключен в обоих запусках (см. RebuildSystem / Tick: Tick двигает OrbitingBodies). Если орбиты движутся, позы остаются диагностикой, т.к. момент наблюдения может различаться.
- Из PCG берём только инстансы UPCGManagedISMComponent, предоставленные конкретным компонентом через ForEachManagedResource; никакого поиска всех ISM на уровне. Для каждого — mesh asset, позиция в мире, масштаб, ориентация, профиль/режим коллизии. Сравнение отсортированных мультимножеств, а не случайных object names или индексов. Позиции округлены до см, радиусы до 0.01 см, scale до 4 знаков, rotator до точности ToString. Это сравнение округлённых записей, не побитовая детерминированность и не проверка фактического collision trace. Снимки одного seed при разных входных данных не означают одно и то же состояние.
- diff.json содержит match, compared_body_positions, difference_count, differences; каждая строка представляет отсутствие/появление записи. Не замена полному snapshot gameplay world.

## Следующая проверка

Первый успешный локальный прогон: убедиться, что оба отчёта содержат реальные тела и пояс, проверить две независимые сессии, фактическое состояние карты, отсутствие зависших процессов. Повторить минимум три раза. Отрицательный контроль в отдельной временной копии теста, не меняя генератор: после первого снимка удалить одну запись из первого массива Belt перед CompareRecords. Ожидается FAILED с отличием в diff.json. Восстановить код и повторить. Эти проверки ещё не выполнены.

Не покрыты: dedicated/listen/client parity, физические трассировки, движение игрока, геометрия рельефа, авторские/спутниковые ANGPlayableAsteroid, материальные эффекты, производительность/рендер, сравнение движущихся орбит. Если карта использует другой тип PCG-managed ресурса, тест не доказывает покрытие такого ресурса; сначала адаптировать наблюдатель к фактическому виду ресурса. Проверка гипотезы о разных Sun exclusion spheres у dedicated/client — следующий этап, не подтверждённый баг.

UE API: [UPCGComponent](https://dev.epicgames.com/documentation/unreal-engine/API/Plugins/PCG/UPCGComponent), [UPCGManagedISMComponent](https://dev.epicgames.com/documentation/unreal-engine/API/Plugins/PCG/UPCGManagedISMComponent), [PIE ownership](https://dev.epicgames.com/documentation/unreal-engine/API/Editor/UnrealEd/FRequestPlaySessionParams).
