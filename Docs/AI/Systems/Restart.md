# Рестарт и контрольные точки

## Что происходит в графах

- **Точка.** В systems/restartSystem/Checkpoint событие OnComponentBeginOverlap сначала вызывает Set Is Load? False. После условий, приведения к player_bike и Is Checkpoint Valid успешная ветка проходит Checkpoint UI → Set Checkpoint Key → обновление data_StatRecord и записи time.time_checkpoint → Push Sav. В компоненте restartSystem функция Set Checkpoint Key записывает ключ, вызывает Set Gameplay Boolean и OnCheckpointAchieved. На этот сигнал подписывается gamemode_base в Checkpoint Achievement Handler.
- **Кнопка.** В controller_base → imc_base → Restart событие ia_restart проходит Control Check → Restart - Server. После проверок вызывается Restart - Client → Respawn. См. [режимы RPC](Network.md).
- **Падение.** В Tick компонента restartSystem условие и DoOnce ведут в Inc Fall Stat → Respawn. В Inc Fall Stat есть отдельная запись stat_jk_restart. При расхождении счётчиков отличай автоматическое падение от ручного возврата.
- **Общий путь.** Respawn вызывает RespawnEvent. Через DoOnce и bIsRestarting запускается затемнение, затем Delay 0,3 с, работа с камерой player_avatar, сброс линейной скорости в ноль и SetActorTransform. В графе есть Checkpoint → Get Respawn Point. Таймер enableCameraLag ставится на 0,2 с, затем по основной цепочке вызывается OnRespawn и меняется bIsRestarting. Для статистики ищи restarts.restarts и restarts_total.

В прочитанной цепочке RespawnEvent используется перенос существующего объекта. Создание байка при старте вынесено в [controller_base](../Architecture.md). Respawn Debug имеет отдельный короткий путь.

## Если возврат происходит не туда

- Сначала зафиксируй карту, последнюю пройденную точку и ожидаемое правило возврата. Сравни выбранную точку до запроса, целевую трансформацию и фактическую позицию после первого физического кадра.
- В графе выясни, переносится старый Pawn или создаётся новый. Проверь скорость, поворот, коллизию, камеру, ввод и подписки. Для рывка у второго игрока проверь [сетевую коррекцию](Network.md).
- Если ошибка возникает только после загрузки, сравни значение до записи и после чтения в [SavDataLib](Saves.md). Если положение верно, а индикатор старый, проверь [uw_checkpoint](UI.md).

Проверка проходит до первой точки, после двух разных точек и при двух быстрых рестартах. Сравни положение, готовность управления, таймер и статистику с правилами режима. Отдельно проверь повторный вход на карту.
