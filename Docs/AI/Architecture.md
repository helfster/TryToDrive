# Архитектура TryToDrive

Срез от 21.12.2026. Сверены файлы, конфигурация, исходники и строки путей в пакетах. Во всех заметках Systems пути относительно Content/content0/scripts, если не указано иное. Имя пакета внутри другого пакета помогает найти связь. Активный граф, направление вызова, сетевую роль и значения экземпляра проверяй в редакторе.

## Запуск

[TryToDrive.uproject](../../TryToDrive.uproject) задаёт UE 5.9, Windows и runtime-модуль TryToDrive. В [DefaultEngine.ini](../../Config/DefaultEngine.ini) заданы следующие значения.

| Настройка | Путь от /Game/content0 |
|---|---|
| GameDefaultMap | worlds/main_menu_new/mainMenu |
| EditorStartupMap | workspots/overworld_dev/overworld_dev |
| GameInstanceClass | scripts/base/myGameInstance |
| GlobalDefaultGameMode | scripts/base/gamemode_base |

При разнице между PIE и запуском игры сначала сравни карту и GameMode Override в World Settings. В gamemode_base найдены пути к controller_base, gameplay_state, hud_gameplay_base, player_bike, player_avatar и restartSystem. Проверь фактические Class Defaults и создание Pawn на нужной карте.

## Где искать владельца

| Область | Точка входа и граница ответственности при изменениях |
|---|---|
| Между картами | base/myGameInstance. Отделяй данные процесса от постоянного [сохранения](Systems/Saves.md) и серверного состояния. |
| Правила текущего мира | base/gamemode_base и base/gameplay_state. Для клиента выясни, где доступно реплицируемое состояние. |
| Управление | base/controller_base, interfaces/IBike и IController. Учитывай повторную привязку к [байку](Systems/Bike.md). |
| Заезд | systems/restartSystem, statSystem, trickSystem. Проверь границы сброса при [рестарте](Systems/Restart.md). |
| Отображение | base/hud_gameplay_base и ui/uw_gameplay_base. [UI](Systems/UI.md) должен уметь восстановить состояние после пересоздания. |
| Мир | content0/worlds, content0/workspots, scripts/level. Уточни экземпляр и родительский BP препятствия. |

## Нативный код и сборка

[Модуль](../../Source/TryToDrive/TryToDrive.Build.cs) · [редактор](../../Source/TryToDriveEditor.Target.cs) · [игра](../../Source/TryToDrive.Target.cs). После C++ собирай TryToDriveEditor Win64 Development. Для изменений упаковки проверь также игровой target и запуск сборки. После смены UE сверь EngineAssociation, оба Target.cs и совместимость включённых плагинов.

В [DefaultGame.ini](../../Config/DefaultGame.ini) указаны bCookAll=True, bCookMapsOnly=False, MapsToCook с /Game/content0/worlds/overworld/overworld и NonUFS-путь Data. Единственная строка MapsToCook не доказывает состав сборки. Проверь итоговый staged-каталог, запуск из меню и загрузку мира, особенно при строковых путях. Для проблем соединения см. [сеть](Systems/Network.md).
