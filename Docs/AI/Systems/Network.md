# Steam, сессии и движение

[DefaultEngine.ini](../../../Config/DefaultEngine.ini) задаёт Steam, SteamSocketsNetDriver и резервный IpNetDriver. В [проекте](../../../TryToDrive.uproject) включены OnlineSubsystemSteam, SteamSockets, SteamIntegrationKit, AdvancedSessions, AdvancedSteamSessions и SmoothSyncPlugin. Для проблем сборки проверь путь реально загруженного плагина в логе. В Plugins есть одноимённые дескрипторы AdvancedSessions и AdvancedSteamSessions на разных уровнях. До выяснения активной копии не меняй их.

## Реальные флаги событий

Проверено через GetEventReplication 21.12.2026. Смотри на владельца узла и флаг. Например, RPC_Throttle_Client у контроллера исполняется на сервере. Multicast на контроллере ограничен экземплярами этого контроллера, которые существуют у получателей.

| Владелец | Событие | Режим | Reliable |
|---|---|---|---|
| controller_base | RPC_Throttle_Client, RPC_Brake_Client, SoloJump_Client | RunOnServer | Да |
| controller_base | RPC_Throttle_Server, RPC_Brake_Server, SoloJump_Server | Multicast | Да |
| controller_base | CoopJumpPrepare_Client, CoopJumpCancel_Client | RunOnServer | Нет |
| controller_base | CoopJumpPrepare_Server, CoopJumpCancel_Server | Multicast | Нет |
| controller_base | Restart - Server / Restart - Client | RunOnServer / Multicast | Да |
| player_bike | RPC_Throttle, RPC_Brake | Multicast | Да |
| player_bike | SoloJump | NotReplicated | — |
| player_bike | CoopJump_Prepare, CoopJump_Cancel | RunOnOwningClient | Нет |
| player_bike | OnCoopJumpPrepare - Sync, OnCoopJumpCancel - Sync | Multicast | Нет |
| gameplay_state | Show Guide - Server, Hide Guide - Server, DoJumpCount | Multicast | Нет |
| gameplay_state | Send Checkpoints Ach | Multicast | Да |
| gameFinisher | Finish Game - Host / Finish Game - Client | RunOnServer / Multicast | Нет |

У player_bike по умолчанию Replicates включён, Replicate Movement выключен. Есть поле smooth_sync. Для controller_base._bikeReference GetVariableReplication вернул None, в OnRep__bikeReference найден только вход функции без exec-продолжения. При пропаже ссылки смотри локальную [инициализацию](../Architecture.md). У gameFinisher по умолчанию Replicates выключен. [Проверка финиша](Track.md) требует двух игроков.

## Клиентские запросы

- Для Server RPC найди реплицируемого актора с соединением владельца или его реплицируемый компонент. На сервере проверяй право действия, цель и условия. HasAuthority показывает роль экземпляра. Для [рестарта](Restart.md) проверь также отказ при недопустимой точке.
- Определи получателей. Личные данные ограничивай владельцем. Долгое состояние реплицируй так, чтобы поздний клиент восстановил его сам. Multicast с сервера подходит для разовой реакции у текущих релевантных клиентов. При dormancy разбуди владельца или вызови FlushNetDormancy до записи.
- BP Set с RepNotify может вызвать обработчик на записывающем экземпляре. Проверь двойное выполнение у хоста. В C++ присваивание на сервере само не вызывает OnRep.
- Reliable оставляй для редких обязательных команд. Для частых значений оцени потери, частоту и число получателей. По возможности передавай начало и конец, а промежуточный прогресс вычисляй локально. Ограничивай Tick нужными экземплярами и временем действия.

## Если байк дёргается

В [player_bike](Bike.md) есть ссылка на SmoothSyncPlugin. На каждой машине установи владельца, кто прикладывает силу и кто пишет трансформацию. Проверь SmoothSync, Replicate Movement, репликацию корня, дочерние настройки, Tick, сон и пробуждение. При телепорте сравни целевую позицию и следующую сетевую коррекцию. Меняй один параметр за раз после подтверждения конфликта.

## Проверка

Начни с PIE, Play As Client, два игрока. Для хоста повтори в Listen Server. При необходимости добавь задержку и потерю пакетов. Проверь поздний вход, повторное появление в зоне видимости, смену Pawn и выход игрока. Если результат зависит от отсутствия локального игрока на сервере, проверь Dedicated Server при наличии подходящей сборки.

Для Steam отдельно проверь в двух игровых экземплярах с разными тестовыми аккаунтами создание, поиск, подключение, смену карты, выход и повторный вход. По логам установи активный драйвер. Успех локального PIE не подтверждает работу через Steam.
