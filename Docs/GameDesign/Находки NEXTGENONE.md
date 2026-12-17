# Находки NEXTGENONE

[[00 NEXTGENONE]] · [[Полигон движения]] · [[Крушение]]

## Окружение

[Rocky Swampy Planet на Fab](https://www.fab.com/listings/9190e4a3-1f44-4715-a3a4-342846002b2c) — кандидат для модульных интерьеров, наружных платформ и скал. Попробовать собрать один отсек и проверить стыки, масштаб рядом с персонажем и коллизии. Готовое крушение в описании не заявлено.

## Гравитация

[Directional & Planet Gravity от Tefel](https://www.fab.com/listings/5e47876e-8dc9-457f-870b-77ba2a7e65da) — автор проекта хочет посмотреть математику. Изучена карточка, исходники плагина пока не разбирали. [SetGravityDirection в UE](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/GameFramework/UCharacterMovementComponent/SetGravityDirection?application_version=5.5) — отдельно проверить синхронизацию клиента и сервера в установленной версии движка.

## Что уже видно в проекте

Наблюдения по исходникам, без проверки в игре. Пути относительно S:\NEXTGENONE.

- `Source/NEXTGENONE/Gameplay/Character/NGCharacterMovementComponent.cpp` — в джетпаке есть GetGravityDirection и GetGravitySpaceZ.
- `Source/NEXTGENONE/Gameplay/Space/NGCelestialBody.cpp` — у TerrainMesh коллизия QueryOnly. Проверить отдельно ходьбу и поведение физических предметов.
- `Plugins/ALSV4_CPP` — в ALSBaseCharacter и ALSCharacterAnimInstance проверить Size2D, мировой Yaw, расчёт падения и постановку стоп относительно Z.
- `Docs/Architecture/ScenarioFlow.md` — свериться перед реализацией пролога. План сценария и готовые игровые этапы нужно различать.
- `Content/Space/L_SolarSystemPrototype.umap` — прототип окружения. Для проверки движения хватит простой геометрии.
