# Байк и управление

[Пути и достоверность](../Architecture.md). В base/player/player_bike обнаружены ссылки на ChaosVehicles, SmoothSyncPlugin, base/wheels/wheel_front, wheel_rear и bike_torque_curve. Также встречаются interfaces/IBike, IController, systems/trickSystem/trickHandler, systems/statSystem/statRecorder и systemStatLibrary.

## Если байк не реагирует на газ

1. В base/controller_base проверь активный input/imc_base и события ia_throttle_Gamepad и ia_steering_Gamepad для нужного устройства. После меню начни с [фокуса](UI.md).
2. Проверь, каким Pawn реально управляет контроллер, кто получает вызов интерфейса и какое значение доходит до движения. Сравни до и после [рестарта](Restart.md).
3. При корректном вводе проверь назначенные классы колёс, кривую момента, контакт с поверхностью и состояние физики. При расхождении между игроками перейди к [синхронизации](Network.md).

Для изменения физики используй один участок, одинаковый старт, разгон, торможение и приземление. Фиксируй скорость и время в одинаковых точках. Для трюка сравни успешное и сорванное приземление, число начислений в statRecorder и сброс при повторе.
