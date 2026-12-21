# Байк и управление

## От контроллера до физики

[Создание и владение](../Architecture.md). В player_bike (ChaosVehicles.WheeledVehiclePawn) видны поля restart_system, stat_recorder, trick_handler, control_helper и smooth_sync. Для механики колёс смотри base/wheels/wheel_front, wheel_rear и bike_torque_curve. В IBike объявлены Jump, Air Steering, Air Flip и Get Base Velocity.

- У controller_base в imc_base → Throttle Control есть три входа ia_throttle, ia_throttle_FRA и ia_throttle_Gamepad. Сверяй Control Check, Index Check, три варианта Do Throttle Logic и соответствующие Zeroing Throttle. В player_bike → Movement события RPC_Throttle и RPC_Brake через условие вызывают SetThrottleInput и SetBrakeInput. [Флаги сетевых событий](Network.md).
- В Jump Control обычный ia_jump и подготовка ia_prep_coop_jump идут разными путями. Для одиночного прыжка начни с Do Jump Logic → SoloJump_Client → SoloJump_Server → SoloJump. В player_bike смотри Proc Jump и варианты Proceed Rear Jump_2, Proceed Front Jump_2, Proceed Coop Jump_2. У переднего и заднего импульс прикладывается в точке, у совместного используется AddImpulse. Отдельно существует JUMP - LEGACY.
- В Tick байка есть Fix Falling Speed, Air Auto Correct, Alt Wind Speed и Wheel Surface Sound. Для вращения в воздухе проверь AirSteering и AirFlip с AddTorqueInDegrees. При сетевом расхождении сопоставь NetworkLagFix и фактическую роль.
- В statRecorder на BeginPlay запрашивается статистика. В Tick разнесены Distance Record, Total Time Record и Checkpoint Time Record. У trickHandler в EventGraph виден BeginPlay с приведением к player_bike. Наличие компонента само по себе не подтверждает начисление за трюк.

## Если байк не реагирует на газ

1. В base/controller_base проверь активный input/imc_base и события ia_throttle_Gamepad и ia_steering_Gamepad для нужного устройства. После меню начни с [фокуса](UI.md).
2. Проверь, каким Pawn реально управляет контроллер, кто получает вызов интерфейса и какое значение доходит до движения. Сравни до и после [рестарта](Restart.md).
3. При корректном вводе проверь назначенные классы колёс, кривую момента, контакт с поверхностью и состояние физики. При расхождении между игроками перейди к [синхронизации](Network.md).

Для изменения физики используй один участок, одинаковый старт, разгон, торможение и приземление. Фиксируй скорость и время в одинаковых точках. Для трюка сравни успешное и сорванное приземление, число начислений в statRecorder и сброс при повторе.
