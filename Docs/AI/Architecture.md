# Архитектура TryToDrive

21.12.2026, UE 5.9.0. Через штатный MCP проверены World Settings, значения классов по умолчанию, графы и флаги событий. [Индекс 215 Blueprint](Blueprints.md) · [границы аудита](../Audit.md). Пути в Systems идут от Content/content0/scripts, если не указано иное. Цепочки показывают связи в графах. Результат конкретной ветки в PIE проверяется отдельно.

## Запуск

[TryToDrive.uproject](../../TryToDrive.uproject) задаёт UE 5.9, Windows и runtime-модуль TryToDrive. В [DefaultEngine.ini](../../Config/DefaultEngine.ini) заданы следующие значения.

| Настройка | Путь от /Game/content0 |
|---|---|
| GameDefaultMap | worlds/main_menu_new/mainMenu |
| EditorStartupMap | workspots/overworld_dev/overworld_dev |
| GameInstanceClass | scripts/base/myGameInstance |
| GlobalDefaultGameMode | scripts/base/gamemode_base |

## Карты и назначенные классы

Для каждой карты проверен Default GameMode в World Settings. Остальные столбцы взяты из Class Defaults этого режима.

| Карта | GameMode | Controller | Default Pawn | HUD | PlayerState |
|---|---|---|---|---|---|
| main_menu_new/mainMenu | mm_gamemode | mm_controller | mm_pawn | mm_hud | PlayerState |
| lobby_new/lobby_new | gamemode_lobbyNew | controller_lobby_new | pawn_lobbyNew | hud_lobbyNew | playerState_lobby |
| overworld/overworld и workspots/overworld_dev/overworld_dev | gamemode_base | controller_base | player_avatar | hud_gameplay_base | gameplay_state |

У всех трёх режимов GameStateClass равен стандартному GameStateBase. **gameplay_state наследует PlayerState** и относится к отдельному игроку. Здесь находятся события подсказок, DoJumpCount и Send Checkpoints Ach. Для смены правил всего заезда сначала проверь gamemode_base. Старый gamemode_menu с controller_menu и hud_menu существует отдельно от mm_gamemode.

## Как начинается заезд

1. В myGameInstance (AdvancedFriendsGameInstance) событие ReceiveInit вызывает родительскую инициализацию, Load Game Map и Load Customization. [Меню и лобби](Systems/Lobby.md) обслуживают переходы между мирами.
2. В gamemode_base → BeginPlay есть проверка файла по имени уровня и ветки восстановления сложности, точки и трансформации с уведомлением OnPlaySavLoad. Подробности в [сохранениях](Systems/Saves.md).
3. В controller_base → BeginPlay порядок внутри графа такой — Get Bike Reference → Setup Input → Setup Controller Index → Sync Stats - Server. Get Bike Reference ищет player_bike через GetActorOfClass, при отсутствии создаёт его. Обе ветки вызывают Set Bike Reference у myGameInstance, записывают _bikeReference контроллера и вызывают OnBikeInitialized.
4. Стартовый player_avatar наследует Pawn. Его BeginPlay содержит AttachToActor и настройку поворота. Сам player_bike наследует WheeledVehiclePawn. В его BeginPlay есть ветка Switch Has Authority с Possess через controller_base. При поиске потери управления сверяй текущий Pawn и ссылку на байк раздельно.

Это независимые точки входа. Порядок BeginPlay между разными акторами этим списком не установлен.

## Где искать владельца

| Область | Точка входа и граница ответственности при изменениях |
|---|---|
| Между картами | base/myGameInstance. Отделяй данные процесса от постоянного [сохранения](Systems/Saves.md) и серверного состояния. |
| Мир и игрок | base/gamemode_base задаёт правила, base/gameplay_state содержит операции конкретного игрока. Сверь [флаги RPC](Systems/Network.md). |
| Управление | base/controller_base, interfaces/IBike и IController. Учитывай повторную привязку к [байку](Systems/Bike.md). |
| Заезд | systems/restartSystem, statSystem, trickSystem. Проверь границы сброса при [рестарте](Systems/Restart.md). |
| Отображение | base/hud_gameplay_base и ui/uw_gameplay_base. [UI](Systems/UI.md) должен уметь восстановить состояние после пересоздания. |
| Мир | content0/worlds, content0/workspots, scripts/level. См. [препятствия и финиш](Systems/Track.md). |

## Нативный код и сборка

[Модуль](../../Source/TryToDrive/TryToDrive.Build.cs) · [редактор](../../Source/TryToDriveEditor.Target.cs) · [игра](../../Source/TryToDrive.Target.cs). После C++ собирай TryToDriveEditor Win64 Development. Для изменений упаковки проверь также игровой target и запуск сборки. После смены UE сверь EngineAssociation, оба Target.cs и совместимость включённых плагинов.

В [DefaultGame.ini](../../Config/DefaultGame.ini) указаны bCookAll=True, bCookMapsOnly=False, MapsToCook с /Game/content0/worlds/overworld/overworld и NonUFS-путь Data. Единственная строка MapsToCook не доказывает состав сборки. Проверь итоговый staged-каталог, запуск из меню и загрузку мира, особенно при строковых путях. Для проблем соединения см. [сеть](Systems/Network.md).

## Сборка для Steam через браузер

22.12.2026, UE 5.9, Win64. Загрузка ZIP через Steamworks прошла с **Shipping**. Ветка Steam называется `development` (App ID 3621700, Depot ID 3621701). Причина прежнего `Failure` после 100% загрузки Development не установлена.

1. Подготовь актуальную копию проекта без данных входа и собери для неё TryToDriveEditor Win64 Development. Для игры используй следующую команду с абсолютными путями к проекту и новой папке результата.

```bat
RunUAT.bat BuildCookRun -project="<project>\TryToDrive.uproject" -noP4 -platform=Win64 -clientconfig=Shipping -build -cook -allmaps -stage -pak -compressed -archive -archivedirectory="<output>" -nopublish -nocompileeditor -utf8output
```

2. Оставь отладочные файлы, не передавай `-nodebuginfo`. Включи в ZIP содержимое `<output>\Windows` без внешней папки. В корне должны быть `TryToDrive.exe`, `Engine`, `TryToDrive`, `NOTICES.txt` и все три свежих `Manifest_{DebugFiles,NonUFSFiles,UFSFiles}_Win64.txt`. Сохрани PDB текущей сборки. Исключи `steam_appid.txt`.
3. Сохрани `Engine/Binaries/ThirdParty/Steamworks/Steamv164/Win64/steam_api64.dll` и добавь её копию рядом с `TryToDrive/Binaries/Win64/TryToDrive-Win64-Shipping.exe`. При смене SDK проверь версию DLL.
4. Проверенный вариант — `TTD-Shipping.zip`, Deflate уровня 2 без ZIP64, меньше 2048 МБ. Проверь CRC, файлы DebugFiles и NonUFS, пути UFS через UnrealPak -List с учётом точек монтирования и запуск распакованной игры. Для ручной загрузки передай ZIP пользователю. Старый Upload-Dev.cmd привязан к хешу прежнего Development-архива.
