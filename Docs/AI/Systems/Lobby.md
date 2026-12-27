# Главное меню, сессия и лобби

[Режимы карт](../Architecture.md) · [Индекс ассетов](../Blueprints.md). Пути ниже относительно /Game/content0/worlds. Проверено по графам 21.12.2026.

## От меню до подключения

В `uw_menu.Construct` ключ `intro_showed` уже равен true по умолчанию и при выходе в меню. Он участвует в расчёте прозрачности. Показ заставок с 26.12.2026 отмечает отдельный `TTD_IntroPlayed` в `myGameInstance.GBooleans` после `Show Logos`. На обычном возврате скрываются заставки и приглашение нажать клавишу, снимается затемнение камеры. Обе ветки идут в `Initialization` → `uw_wait_init`. Только после success выполняются `Finish Intialization`, подключение ввода, `Init PlaySavs`, звук и `OnLaunchFinished`. Последнее событие нужно для приглашения на старте.

1. main_menu_new/scripts/mm_hud → BeginPlay создаёт uw_menu с bIsPause=False, добавляет его на экран и сохраняет menu_ref. События Open Map Picker и Open Saves Loader создают uw_mapPicker и uw_savesLoader, меняют контексты ввода. При проблеме возврата проверь также [паузу](UI.md).
2. В myGameInstance → New Session - Nodes успешный путь ведёт из DestroySession в CreateAdvancedSession и OpenLevelBySoftObjectPtr с картой lobby_new/lobby_new и параметром ?listen. Для LAN есть отдельная цепочка Find LAN Session → DestroySession → FindSessionsAdvanced → JoinSession.
3. В On Invite Accepted обработчик OnSessionInviteAccepted проверяет mm_hud, меняет ввод и видимость, создаёт uw_wait и содержит DestroySession и JoinSession. При ошибке входа проверь восстановление контекста и закрытие ожидания. Для выхода смотри Quit to MM → Quit to Main Menu → DestroySession → Set Global Boolean → открытие main_menu_new/mainMenu.

## Готовность и старт

- lobby_new/scripts/hud_lobbyNew создаёт виджет, записывает _hudRef и добавляет его на экран. В uw_lobby_new → Construct проверяются режим, сохранения и выбранная карта. Переходы между картой, сложностью и основным экраном находятся в controller_lobby_new → imc_lobby.
- gamemode_lobbyNew обрабатывает PostLogin и Logout. В playerState_lobby есть отдельные ожидания создания UI для хоста и клиента. Сверяй Sync Cards, Sync Stats и Sync Lobby Settings. В исходных именах встречается написание Recieve, например Recieve Lobby Settings.
- В `Sync Lobby Settings` на клиенте `Send Begin Setting Up Event` выставляет `TTD_LobbySetupRequested` в `myGameInstance.GBooleans`. После каждого ожидания виджета в 0,2 с проверяется тот же ключ. `Send End Setting Up Event` сбрасывает его до проверки виджета. Общий ключ нужен, поскольку открытие и закрытие могут прийти от разных PlayerState. В `controller_lobby_new.Ready` проверяется прозрачность `SettingsEditingLobby`.
- В Sync Ready Status цепочка Send Client Ready Status → Recieve Client Ready Status обновляет IsReady и вызывает CheckReadyStatus. От условия зависят Send Start Countdown Event и Send End Countdown Event. Граф Cooldown передаёт запуск в gamemode_lobbyNew → Start Cooldown. В Start Match Cooldown есть таймер, уменьшение счётчика, уведомление об анимации и AdvancedSessionsLibrary.ServerTravel.

В Send Start Countdown Event контроллер для местного интерфейса берётся через GetPlayerController(0). У клиента нет контроллера удалённого хоста, поэтому получение через PlayerState отправителя могло прервать показ. 26.12.2026 в паре PIE три запуска и отмены хостом дали у клиента переходы UI.Lobby.Main → UI.Lobby.Countdown → UI.Lobby.Main.

Если оба нажали «Готов», а перехода нет, сравни IsReady у обоих PlayerState, инициирование и отмену отсчёта, затем аргумент ServerTravel. Повтори со снятием готовности, выходом во время отсчёта и повторным входом. [Проверка Steam](Network.md).
