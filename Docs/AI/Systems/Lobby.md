# Главное меню, сессия и лобби

[Режимы карт](../Architecture.md) · [Индекс ассетов](../Blueprints.md). Пути ниже относительно /Game/content0/worlds. Проверено по графам 21.12.2026.

## От меню до подключения

1. main_menu_new/scripts/mm_hud → BeginPlay создаёт uw_menu с bIsPause=False, добавляет его на экран и сохраняет menu_ref. События Open Map Picker и Open Saves Loader создают uw_mapPicker и uw_savesLoader, меняют контексты ввода. При проблеме возврата проверь также [паузу](UI.md).
2. В myGameInstance → New Session - Nodes успешный путь ведёт из DestroySession в CreateAdvancedSession и OpenLevelBySoftObjectPtr с картой lobby_new/lobby_new и параметром ?listen. Для LAN есть отдельная цепочка Find LAN Session → DestroySession → FindSessionsAdvanced → JoinSession.
3. В On Invite Accepted обработчик OnSessionInviteAccepted проверяет mm_hud, меняет ввод и видимость, создаёт uw_wait и содержит DestroySession и JoinSession. При ошибке входа проверь восстановление контекста и закрытие ожидания. Для выхода смотри Quit to MM → Quit to Main Menu → DestroySession → Set Global Boolean → открытие main_menu_new/mainMenu.

## Готовность и старт

- lobby_new/scripts/hud_lobbyNew создаёт виджет, записывает _hudRef и добавляет его на экран. В uw_lobby_new → Construct проверяются режим, сохранения и выбранная карта. Переходы между картой, сложностью и основным экраном находятся в controller_lobby_new → imc_lobby.
- gamemode_lobbyNew обрабатывает PostLogin и Logout. В playerState_lobby есть отдельные ожидания создания UI для хоста и клиента. Сверяй Sync Cards, Sync Stats и Sync Lobby Settings. В исходных именах встречается написание Recieve, например Recieve Lobby Settings.
- В Sync Ready Status цепочка Send Client Ready Status → Recieve Client Ready Status обновляет IsReady и вызывает CheckReadyStatus. От условия зависят Send Start Countdown Event и Send End Countdown Event. Граф Cooldown передаёт запуск в gamemode_lobbyNew → Start Cooldown. В Start Match Cooldown есть таймер, уменьшение счётчика, уведомление об анимации и AdvancedSessionsLibrary.ServerTravel.

Если оба нажали «Готов», а перехода нет, сравни IsReady у обоих PlayerState, инициирование и отмену отсчёта, затем аргумент ServerTravel. Повтори со снятием готовности, выходом во время отсчёта и повторным входом. [Проверка Steam](Network.md).
