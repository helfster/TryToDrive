# Прогресс и настройки

В base/myGameInstance встречаются base/SavDataLib, base/SavData/SavData и SavData_struct. В SavDataLib также найдены SavType, Checkpoint, lib_restart, restartSystem и statRecorder. Для настроек проверь base/ConfDataLib и systems/configSystem/configComp. По [карте связей](../Architecture.md) нельзя определить фактический слот и формат. Найди вызывающий граф.

## Нативные функции

- [UFileOperationsLib](../../../Source/TryToDrive/FileOperationsLib.cpp) читает весь файл в массив и возвращает false при отсутствии или ошибке. Запись отвергает пустой массив, при необходимости вызывает CreateDirectory и синхронно сохраняет массив. Проверь результат до обновления UI. Наличие FileWriteAsyncTask.h не доказывает фоновую запись этим методом.
- [GetAppVersion](../../../Source/TryToDrive/GetProjectVersion.cpp) читает ProjectVersion из GGameIni. В [DefaultGame.ini](../../../Config/DefaultGame.ini) на дату среза стоит 3.0.0. Отдельно установи, как версионируется структура сохранения.

## Безопасная проверка

Работай на копиях в отдельном тестовом слоте, исключи перезапись пользовательского прогресса и синхронизацию теста с рабочим слотом. До изменения структуры определи совместимость старых полей и поведение при ошибке. Проверь чистый старт, старую копию, отсутствующий и повреждённый файл, запись и повторное чтение после перезапуска. Сравни [точку возврата](Restart.md), статистику и отображение в ui/savesLoaderUI.
