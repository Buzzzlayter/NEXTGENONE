- [NEXTGENONE](Source/NEXTGENONE/ARCHITECTURE.md)
- [GameplayFoundation](Source/GameplayFoundation/ARCHITECTURE.md)
- [UIModule](Source/UIModule/ARCHITECTURE.md)
- [NextGenOneTests](Plugins/NextGenOneTests/ARCHITECTURE.md)

## Автоматизация NEXTGENONE

- Выбирай только относящиеся к задаче навыки из [общего каталога](Docs/AgentSkills.md) (`.agents/skills/`); они не заменяют правила и не расширяют разрешения.

- Следуй [правилам работы](Docs/WorkingAgreement.md). В рамках задачи самостоятельно запускай сборку, Live Coding, PIE, тесты и создание скриншотов без дополнительного подтверждения.
- Готовые обычные исправления, инфраструктуру и документацию коммить и отправляй в `origin/main` по правилам работы. Новые или существенно изменённые игровые механики и Game Feel веди через [конвейер AI-разработки](Docs/Plans/ExperimentPipeline.md): эксперимент, техническая проверка, личный плейтест и принятие владельцем игры до интеграции в `main`. PR создавай только по явной просьбе. Удаляй ассеты только с явного разрешения пользователя.
- Для локальной проверки используй `python ng.py status`, `python ng.py --help` и подходящие команды проверки. Не перезаписывай и не сбрасывай правки пользователя в редакторе. Не останавливай его сеанс PIE.
