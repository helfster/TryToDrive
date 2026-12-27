# Прогресс и настройки

## Два связанных пути сохранения

1. **Прогресс.** [Контрольная точка](Restart.md) вызывает base/SavDataLib → Push Sav. В ветках функции есть Pull Sav или создание объекта, Collect PlaySav Data и обновление массива PlaySav в SavData_struct. Успешный путь записи проходит Save Mapper → SaveGameToSlot → MoveFile → DeleteFile. Далее есть StoreStats и условный UpdateCloudSave. У каждой файловой операции проверяй фактический путь и выход ошибки.
2. **Состояние карты.** В SavDataLib → Save Mapper вызываются Make Slot, Map Save Data и Save Game Map у myGameInstance. В этой ветке используется отдельный класс /Game/content0/data/1_Save/Save_Mapper. В Load Game Map видны FileExists, CopyFile, LoadGameFromSlot, приведение к Save_Mapper, сохранение ссылки, Difficult Temp, Bike Transform и Checkpoint Key. При отсутствии данных есть ветка CreateSaveGameObject.

Pull Sav читает через FileExists → CopyFile → LoadGameFromSlot → приведение к base/SavData/SavData, обновляет cachedData и удаляет временный файл. В одной из веток вызывается LoadSavData. Для выбора записи проверь Select Single SavData и Select Coop SavData. При неверном ключе изучи Fix Checkpoint Error, где перебираются ключи и обновляется cachedData. Отдельно проверь, вызывалась ли функция в проблемном сценарии.

Для Steam проверь обёртки UpdateCloudSave и LoadFromCloud и настройку Steam Cloud Setup в systems/configSystem/configComp. Граф вызова не подтверждает завершение облачной операции. При диагностике сравни прогресс PlaySav, объект карты и фактическую позицию после OnPlaySavLoad в [GameMode](../Architecture.md).

### Локальный вход в редакторе

С 26.12.2026 [TTDLocalEditor](../../../Source/TTDLocalEditor/Private/TTDLocalEditorModule.cpp) добавляет `-NoSteam` до загрузки OnlineSubsystem только для цели Editor, включая `UnrealEditor -game`. [IsLocalEditorSession](../../../Source/TryToDrive/FileOperationsLib.h) проверяет `WITH_EDITOR`. В `uw_wait_init.Construct` редактор ждёт следующий кадр для привязки OnCompleted, вызывает `Pull Sav(false)` и передаёт `init.sync_progress` штатному обработчику. Обёртки SavDataLib пропускают чтение и запись Steam Cloud. В Game условие ложно, обычная инициализация Steam сохраняется.

Для [проверки](../../../Source/TryToDrive/Tests/TTDLocalMenuTest.cpp) на карте `/Game/content0/worlds/main_menu_new/mainMenu` запусти редактор с `-game -NoSteam -ExecCmds="ttd.TestLocalMenu"`. Тест нажимает Enter на старте, ждёт две секунды устойчивого состояния виджетов и проверяет их непрозрачность. `TTDLocalMenu PASS` подтверждает только состояние виджетов. При наличии локального прогресса проверь также `Data pulled successfully`.

Для проверки изображения добавь `-TTDMenuFrame` при запуске с рендером. Unreal сохранит кадр игры с интерфейсом в `Saved/TTDMenu-<PID>.png`. Открой его и проверь фон и кнопки. Вывод на монитор и подключение Steam в поставляемой игре проверяются отдельно.

## Восстановление при выборе карты

Одиночный заезд и локальная пара используют `Data/0/<карта>Single.sav` в тестах без Steam. Сетевой хост использует `<карта>Mult.sav`. В `savdata.rcf` лежит последний заезд, он может относиться к другой карте. В пути загрузки выбранной карты `uw_load_level` читает ключ, положение, сложность и статистику из одного `Save_Mapper`. Исправление старой точки через `Fix Checkpoint Error` сохранено в ветке продолжения из общего прогресса.

В `Checkpoint.EventGraph` сбрасывать `Is Map Saver?` можно только на принятой точке. Пока подгружаются уровни, на любой вход в объём могут сработать и чужие компоненты. В `gamemode_base.ReceiveBeginPlay` до доступа к `restartSystem` дождаться валидного велосипеда и `bIsLoadingFinished`. Если загрузчик уже установил нужный ключ, не отправлять `OnCheckpointAchieved` повторно.

До `Is Checkpoint Valid` проверить, что заезд ведёт хост и доступен `restartSystem`. Сам макрос уже читает ключ. При первом подключении по сети `controller_base` запрашивает у хоста статистику и сложность также в удалённой ветке `Request Client`, после отправки данных игрока. При проверке подключаться к уже загруженной карте. Переход на следующую карту в той же сессии может скрыть пропуск первой синхронизации.

Для [проверки](../../../Source/TryToDrive/Tests/TTDSaveMatrix.cpp) запускать редактор в игровом режиме с `-game -NoSteam`, OSS Null, выключенным Steam и `-MULTIHOME=127.0.0.1`. На `/Game/content0/worlds/overworld/overworld` передать `-TTDSaveMatrix=single -TTDSavePhase=write`, затем запустить новый процесс с `-TTDSavePhase=read`. Повторить для `local` после одиночной проверки. Для сети запускать `host` с адресом карты `?listen` и второй процесс `peer` с адресом хоста на loopback и той же фазой. На одной карте добавить `-TTDSaveOnly`. Тест перезаписывает локальный прогресс. Для чтения последней сложности можно задать при записи `-TTDSaveLast=Hard` или другую доступную сложность.

В журнале `SaveMatrix` различать `overlap` (вход игрового велосипеда в объём), `position` (запись координат без промежуточной точки) и `checkpoint-call` (прямой вызов вместо срабатывания триггера). Сверять `file`, `aggregate`, `reload`, а при перезапуске ещё и итоговое расстояние от сохранённой позиции. У клиента положение и сложность приходят от хоста. Авторитетный ключ проверяется на хосте.

В редакторском тесте сохранения на Chaos хост или одиночный игрок вызывает штатный `DebugEffect(Stop)` при готовности менеджера. Иначе круиз-контроль T05 может увезти велосипед с точки до итогового замера. В журнале искать `SaveMatrix stopped automatic Chaos effects`. Для проверки самого эффекта нужен обычный заезд без `-TTDSaveMatrix`.

## Нативные функции

- [UFileOperationsLib](../../../Source/TryToDrive/FileOperationsLib.cpp) читает весь файл в массив и возвращает false при отсутствии или ошибке. Запись отвергает пустой массив, при необходимости вызывает CreateDirectory и синхронно сохраняет массив. Проверь результат до обновления UI. Наличие FileWriteAsyncTask.h не доказывает фоновую запись этим методом.
- [GetAppVersion](../../../Source/TryToDrive/GetProjectVersion.cpp) читает ProjectVersion из GGameIni. В [DefaultGame.ini](../../../Config/DefaultGame.ini) на дату среза стоит 3.0.0. Отдельно установи, как версионируется структура сохранения.

## Безопасная проверка

В [локальных тестах](../DeepSeekHarness.md#локальные-тесты) можно перезаписывать текущий прогресс без отдельного слота и резервной копии. Steam и облачная синхронизация должны быть выключены.

При изменении формата сохранений проверь совместимость старых полей, чистый старт, отсутствующий и повреждённый файл, запись и повторное чтение после перезапуска. Сравни [точку возврата](Restart.md), статистику и отображение в ui/savesLoaderUI.
