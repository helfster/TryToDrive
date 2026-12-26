# Прогресс и настройки

## Два связанных пути сохранения

1. **Прогресс.** [Контрольная точка](Restart.md) вызывает base/SavDataLib → Push Sav. В ветках функции есть Pull Sav или создание объекта, Collect PlaySav Data и обновление массива PlaySav в SavData_struct. Успешный путь записи проходит Save Mapper → SaveGameToSlot → MoveFile → DeleteFile. Далее есть StoreStats и условный UpdateCloudSave. У каждой файловой операции проверяй фактический путь и выход ошибки.
2. **Состояние карты.** В SavDataLib → Save Mapper вызываются Make Slot, Map Save Data и Save Game Map у myGameInstance. В этой ветке используется отдельный класс /Game/content0/data/1_Save/Save_Mapper. В Load Game Map видны FileExists, CopyFile, LoadGameFromSlot, приведение к Save_Mapper, сохранение ссылки, Difficult Temp, Bike Transform и Checkpoint Key. При отсутствии данных есть ветка CreateSaveGameObject.

Pull Sav читает через FileExists → CopyFile → LoadGameFromSlot → приведение к base/SavData/SavData, обновляет cachedData и удаляет временный файл. В одной из веток вызывается LoadSavData. Для выбора записи проверь Select Single SavData и Select Coop SavData. При неверном ключе изучи Fix Checkpoint Error, где перебираются ключи и обновляется cachedData. Отдельно проверь, вызывалась ли функция в проблемном сценарии.

Для Steam проверь обёртки UpdateCloudSave и LoadFromCloud и настройку Steam Cloud Setup в systems/configSystem/configComp. Граф вызова не подтверждает завершение облачной операции. При диагностике сравни прогресс PlaySav, объект карты и фактическую позицию после OnPlaySavLoad в [GameMode](../Architecture.md).

## Нативные функции

- [UFileOperationsLib](../../../Source/TryToDrive/FileOperationsLib.cpp) читает весь файл в массив и возвращает false при отсутствии или ошибке. Запись отвергает пустой массив, при необходимости вызывает CreateDirectory и синхронно сохраняет массив. Проверь результат до обновления UI. Наличие FileWriteAsyncTask.h не доказывает фоновую запись этим методом.
- [GetAppVersion](../../../Source/TryToDrive/GetProjectVersion.cpp) читает ProjectVersion из GGameIni. В [DefaultGame.ini](../../../Config/DefaultGame.ini) на дату среза стоит 3.0.0. Отдельно установи, как версионируется структура сохранения.

## Безопасная проверка

В [локальных тестах](../DeepSeekHarness.md#локальные-тесты) можно перезаписывать текущий прогресс без отдельного слота и резервной копии. Steam и облачная синхронизация должны быть выключены.

При изменении формата сохранений проверь совместимость старых полей, чистый старт, отсутствующий и повреждённый файл, запись и повторное чтение после перезапуска. Сравни [точку возврата](Restart.md), статистику и отображение в ui/savesLoaderUI.
