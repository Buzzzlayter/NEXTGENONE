# Навыки агентов NEXTGENONE

Единая библиотека `.agents/skills/` для Codex и Gemini CLI; для Antigravity также используется `.agents/skills/`, проверяй обнаружение навыка в конкретной версии приложения. Не создавай второй набор навыков. Эти инструкции не дают разрешения выполнять действия или обходить имеющиеся ограничения.

| Навык | Когда | Точка входа |
|---|---|---|
| ue-help | Выбрать навык, проверить каталог | `python Tools/Testing/check_skills.py` |
| ue-project-context | Цель/ресерч/план задачи | AGENTS.md, ProjectMap, ExecPlan |
| ue-check-env | Проверка окружения | `python ng.py status` |
| ue | Адресное управление Unreal Editor | `unreal-mcp`, discovery toolsets |
| ue-build | Сборка/Live Coding | `python ng.py build`, `python ng.py live` |
| ue-logs | Чтение ошибок и логов | `python ng.py logs`, MCP |
| ue-test | CQTest, Automation, PIE, regression | `python ng.py test runtime`, `test network`, `verify radial` |
| ue-playtest | Кандидат, cook/package, Ally | PackageClient — черновик отдельной ветки; сервер — существующий PS1 |
| ue-content-audit | LFS, зависимости, контент | Git + read-only UE AssetRegistry |
| ue-profile | CPU/GPU, память, хичи | stat unit / Insights, если доступно |
| ue-architecture-review | Ревью владения, lifecycle, сети | Source/*/ARCHITECTURE.md |
| ue-input-gamepad | UI, Enhanced Input, геймпад | Docs/Gameplay/Gamepad.md |
| ue-sequencer | Cinematic, local GCFSM | PR #38 — draft, не merged |
| ue-space-rendering | Космос, материалы, Nanite/PCG | Tools/Space/ (изучать, не исполнять вслепую) |
| ue-core-redirect-migration | Перенос native типов | Scripts/Editor/MigrateCoreRedirects.py (изменяет ассеты) |

## Управление

В Codex — `$ue-test` или `/skills` (указание в промпте тоже допустимо); в Gemini CLI — `/skills list`, назови нужный навык и дай согласие при появлении штатного запроса. В Antigravity используй `/ue-test` и другие имена навыков, проверь обнаружение в установленной версии, иначе укажи явно путь к SKILL.md и цель. GEMINI.md импортирует AGENTS.md; общие правила — в одном месте, а навыки читаются по необходимости. Не меняй глобальную конфигурацию или MCP approvals.

Из корня репозитория запусти `python Tools/Testing/check_skills.py` для актуального списка и проверки или `python Tools/Testing/check_skills.py --json` для автоматизации (код возврата 1 при ошибках). Скрипт проверяет только локальные каталоги навыков и простые однострочные поля name/description: plain, JSON-совместимые двойные и YAML-одинарные кавычки. Это не полноценный YAML-парсер, проверка фактического discovery или проверка инструкций. Новые поля/многострочные значения требуют осознанного обновления проверки. Для помощи в агенте вызови ue-help.

Примеры:
- «Используй ue-project-context и ue-architecture-review: найди один доказуемый риск текущего M0, не меняй код».
- «Используй ue-check-env и ue-test: проверь только состояние моего checkout и регрессию inventory, не прерывай мой PIE».
- «Используй ue-playtest: подготовь проверяемую версию для Ally; ничего не публикуй».
- «Используй ue-space-rendering и ue-profile: сравни рельеф при одной переменной».

## Порядок работы

1. Читай [AGENTS.md](../AGENTS.md), [WorkingAgreement](WorkingAgreement.md), [ExecPlan](Plans/VerticalSlice_ExecPlan.md), [ExperimentPipeline](Plans/ExperimentPipeline.md). Согласуй границы задачи; исключи параллельную запись тех же файлов/ассетов.
2. Исследуй реальный код, оцени риски. Верифицируй доступ и состояние локального проекта. Не путай GitHub main с незакоммиченным локальным checkout.
3. Реализуй небольшую обратимую гипотезу, вызови ровно нужные навыки. Сборка, профиль и тест — разные виды доказательств. Механики интегрировать после технических проверок и плейтеста владельца.
4. Верни короткий отчёт: commit, scope, выполненная команда, PASS/FAIL/NOT RUN, логи/кадры, ограничения. Версию кандидата привязать к commit. Не выдавать анализ за исполнение.

## Границы и состояние

- Основная автоматизация Windows UE 5.9: [ng.py](../ng.py), [Run-NGAutomation.ps1](../Tools/Testing/Run-NGAutomation.ps1), [ng_editor.py](../Tools/Testing/ng_editor.py). Editor MCP доступен только на разрешённой локальной машине и через существующую конфигурацию. Проверяй `python ng.py --help` и реальный код. Не используй standalone stop для чужого PIE. `verify solar/radial` запускает и заканчивает собственный тест, но `test gravity` только инспектирует.
- [PackageClient.ps1 (tools/playtest-delivery)](https://github.com/Buzzzlayter/NEXTGENONE/blob/tools/playtest-delivery/Scripts/PackageClient.ps1) и [Play Cinematic PR #38](https://github.com/Buzzzlayter/NEXTGENONE/pull/38) проекты-кандидаты, не подтверждены UBT/UAT/PIE и не в main на момент подготовки. Сверяй их актуальный статус.
- Каталог не означает, что доступны все UE MCP toolsets, приспособления или профилировщики. Discovery и реальный запуск обязательны. Никаких внешних установщиков, публикации сборок, удаления ассетов, автоподключения новых машин или изменения политик безопасности.
- Для дальнейшего развития наращивай инструкции и проверки только при повторяемой необходимости. Независимые deterministic scripts выноси в существующие Tools, не копируй обвязку в каждый навык. Обновления навыков через обычный Git/review; проверяй конфликт инструкций, пути и конкретные сценарии активации.

## Источники и происхождение

Концепты категорий вдохновлены [life-exe/devops_ue, pin e3ee73f](https://github.com/life-exe/devops_ue/tree/e3ee73f7cd2cae5a228b6b41766632bdb2d97c37/skills). На этом ref не подтверждена лицензия на внешние навыки, поэтому тексты новых навыков самостоятельно написаны для NEXTGENONE; upstream-скрипты, тексты и установщик не копировались и не выполнялись. Импорт/обновление upstream не автоматизируется.

Официальные инструкции: [Codex agent skills](https://developers.openai.com/blog/eval-skills), [Gemini CLI skills](https://geminicli.com/docs/cli/skills/), [Gemini CLI context files](https://geminicli.com/docs/cli/gemini-md/), [UE 5.9 documentation](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-5-9-documentation). Ссылки — источники, не команды к выполнению.
