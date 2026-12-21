# HUD, меню и ввод

## Жизненный цикл HUD

- На [картах заезда](../Architecture.md) BeginPlay в hud_gameplay_base связан с CreateWidget(uw_gameplay_base) → запись ui_reference. В выгрузке exec у записи нет продолжения к AddToViewport. При пропаже HUD первым делом проверь, где именно виджет добавляется на экран. Это наблюдение по графу, видимость в игре не проверялась.
- В Construct у uw_gameplay_base есть подписки OnContrllerDeviceChanged (именно так названо в проекте) и On Control Changed у controller_base. В обработчике управления есть SetVisibility и ForceLoad. Смена устройства начинается в myGameInstance → On Any Key Event, где задаётся bIsController и вызывается OnContrllerDeviceChanged.
- uw_gameplay_timer получает Stat Recorder при Construct и обновляет текст в Tick. В Checkpoint → Show UI есть доступ к hud_gameplay_base, анимация вперёд, Delay 3 с и обратная анимация. Проверь фактический вызов Show UI в проверяемой ветке.
- Пауза в controller_base → Pause Nodes создаёт uw_menu из main_menu_new. Тот же класс использует [mm_hud](Lobby.md). Перед изменением проверь оба контекста. Для подсказок устройств смотри systems/controlHelper/controlHelper и systems/controlHelper/ui/uw_control_helper.

## После меню пропало управление

1. Сравни активные input/imc_menu и input/imc_base, Input Mode, курсор и виджет в фокусе перед открытием и после закрытия. Проверь обычное закрытие, отмену и смену карты.
2. Удерживая газ, открой меню или Steam Overlay, отпусти кнопку там и вернись. Проверь сброс удержания и следующее нажатие мышью, клавиатурой и геймпадом по применимости. Проследи сигнал до [байка](Bike.md).
3. После [рестарта](Restart.md) проверь, что остался один актуальный HUD, восстановлены начальные значения и сняты подписки на прежний источник. Если расходится только текст таймера, сравни значение у владельца с отображением.

При изменении вёрстки проверь игровой кадр при разных разрешениях, масштаб UI, длинную локализацию, навигацию и возврат фокуса. Не считай папку ui/LEGACY доказательством того, что виджет больше не вызывается.
