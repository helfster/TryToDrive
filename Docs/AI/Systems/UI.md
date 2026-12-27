# HUD, меню и ввод

## Мышь и звуки меню

- [TTDMenuPointer](../../../Source/TryToDrive/TTDMenuPointer.cpp) подключается на время работы GameInstance. Для основной панели и паузы использует экземпляры строк из `uw_menu.currentButtons`. Выбор идёт через `SelectButton`, нажатие через `Press`. При замене панели не пропускай клик со старой строки на новую. Проверяй курсор после закрытия паузы.
- В настройках обе стрелки и колесо передают в `ChangeValue` один шаг типа double. Существующий Blueprint ограничивает индекс диапазоном. Вызов старой ветки Click Left/Right вдобавок к этому повторно сдвинет значение. В UE 5.9 `USlider::SetValue` уже вызывает `OnValueChanged`.
- ПКМ отправляет действие «Назад» активного контекста Enhanced Input. Карточки карт обрабатывают нажатие в [TTDChaosUI](../../../Source/TryToDrive/TTDChaosUI.cpp). Существующий MetaSound выделения в `uw_menu` имеет приоритет. Запасной звук нужен только если компонент не играет.
- Для проверки меню в локальном режиме редактора есть [сценарий мыши](../../../Source/TryToDrive/Tests/TTDMenuPointerTest.inl). Используй `-TTDMouseTest -RenderOffscreen -NoSteam` с Null OSS на mainMenu и добавь `-TTDMouseTitle` для входа левой кнопкой или команду `ttd.TestLocalMenu` для входа клавишей Enter. Для проверки паузы на карте добавь `-TTDMousePause` без команды меню. Тест использует координаты виджетов и не перемещает системную мышь.

## Жизненный цикл HUD

- На [картах заезда](../Architecture.md) BeginPlay в hud_gameplay_base связан с CreateWidget(uw_gameplay_base) → запись ui_reference. В выгрузке exec у записи нет продолжения к AddToViewport. При пропаже HUD первым делом проверь, где именно виджет добавляется на экран. Это наблюдение по графу, видимость в игре не проверялась.
- В Construct у uw_gameplay_base есть подписки OnContrllerDeviceChanged (именно так названо в проекте) и On Control Changed у controller_base. В обработчике управления есть SetVisibility и ForceLoad. Смена устройства начинается в myGameInstance → On Any Key Event, где задаётся bIsController и вызывается OnContrllerDeviceChanged.
- uw_gameplay_timer получает Stat Recorder при Construct и обновляет текст в Tick. В Checkpoint → Show UI есть доступ к hud_gameplay_base, анимация вперёд, Delay 3 с и обратная анимация. Проверь фактический вызов Show UI в проверяемой ветке.
- Пауза в controller_base → Pause Nodes создаёт uw_menu из main_menu_new. Тот же класс использует [mm_hud](Lobby.md). Перед изменением проверь оба контекста. Для подсказок устройств смотри systems/controlHelper/controlHelper и systems/controlHelper/ui/uw_control_helper.

## Подсказка обмена и шрифты

- В uw_gameplay_base функция DSRefresh каждые 0,1 с вызывает DSCheck. Положительный SwapTicket означает приглашение, отрицательный — ожидание ответа. В uw_roleSwap событие DSShow запускает SwapIn, DSHide проигрывает её назад и закрывает виджет через DSClose. DSConfirm добавляет поворот стрелок SwapTurn. При выходе клиента DSPartnerLeft останавливает опрос у хоста.
- [TTDMenuFonts](../../../Source/TryToDrive/TTDMenuFonts.cpp) при добавлении виджета во viewport обходит уже созданные UTextBlock с /Engine/EngineFonts/Roboto. Для каждого игрового экземпляра используется своя временная копия шрифта с арабскими диапазонами из FCoreStyle. При пропаже букв проверь также RichText, другой шрифт и дочерние поля, добавленные позднее. Они остаются вне этого обхода.

## После меню пропало управление

1. Сравни активные input/imc_menu и input/imc_base, Input Mode, курсор и виджет в фокусе перед открытием и после закрытия. Проверь обычное закрытие, отмену и смену карты.
2. Удерживая газ, открой меню или Steam Overlay, отпусти кнопку там и вернись. Проверь сброс удержания и следующее нажатие мышью, клавиатурой и геймпадом по применимости. Проследи сигнал до [байка](Bike.md).
3. После [рестарта](Restart.md) проверь, что остался один актуальный HUD, восстановлены начальные значения и сняты подписки на прежний источник. Если расходится только текст таймера, сравни значение у владельца с отображением.

При изменении вёрстки проверь игровой кадр при разных разрешениях, масштаб UI, длинную локализацию, навигацию и возврат фокуса. Не считай папку ui/LEGACY доказательством того, что виджет больше не вызывается.
