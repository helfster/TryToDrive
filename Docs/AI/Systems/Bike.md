# Байк и управление

## От контроллера до физики

[Создание и владение](../Architecture.md). В player_bike (ChaosVehicles.WheeledVehiclePawn) видны поля restart_system, stat_recorder, trick_handler, control_helper и smooth_sync. Для механики колёс смотри base/wheels/wheel_front, wheel_rear и bike_torque_curve. В IBike объявлены Jump, Air Steering, Air Flip и Get Base Velocity.

- У controller_base в imc_base → Throttle Control есть три входа ia_throttle, ia_throttle_FRA и ia_throttle_Gamepad. Сверяй Control Check, Index Check, три варианта Do Throttle Logic и соответствующие Zeroing Throttle. В player_bike → Movement события RPC_Throttle и RPC_Brake через условие вызывают SetThrottleInput и SetBrakeInput. [Флаги сетевых событий](Network.md).
- В Jump Control обычный ia_jump и подготовка ia_prep_coop_jump идут разными путями. Для одиночного прыжка начни с Do Jump Logic → SoloJump_Client → SoloJump_Server → SoloJump. В player_bike смотри Proc Jump и варианты Proceed Rear Jump_2, Proceed Front Jump_2, Proceed Coop Jump_2. У переднего и заднего импульс прикладывается в точке, у совместного используется AddImpulse. Отдельно существует JUMP - LEGACY.
- В Tick байка есть Fix Falling Speed, Air Auto Correct, Alt Wind Speed и Wheel Surface Sound. Для вращения в воздухе проверь AirSteering и AirFlip с AddTorqueInDegrees. При сетевом расхождении сопоставь NetworkLagFix и фактическую роль.
- В statRecorder на BeginPlay запрашивается статистика. В Tick разнесены Distance Record, Total Time Record и Checkpoint Time Record. У trickHandler в EventGraph виден BeginPlay с приведением к player_bike. Наличие компонента само по себе не подтверждает начисление за трюк.

## Сцепление колёс и F10

Проверено 26.12.2026 в Overworld, UE 5.9. У игрового `player_bike` работает [HybridBikeMovementComponent](../../../Source/TryToDrive/HybridBikeMovementComponent.cpp). Он уточняет место контакта на краях и скосах. В Chaos предел силы сцепления равен нагрузке на колесо, умноженной на трение поверхности и `FrictionForceMultiplier`. У `wheel_front` и `wheel_rear` в игре исходно по 4,0. Предел общий для разгона, торможения и боковой силы. При отрыве колеса увеличение коэффициента не помогает.

В режиме `TT_ENABLE_PRACTICE` у одиночного игрока и хоста справа от телепорта F10 есть [настройки байка](../../../Source/TryToDrive/TTDGrip.cpp). Целые проценты можно ввести с клавиатуры или менять кнопками по 5 пунктов с автоповтором. Для сцепления минимум 50%, для газа и руля 5%. Верхняя граница ввода — `MAX_int64`. По умолчанию везде 100%. Выбор хранится в `UPracticeWorld` до смены мира.

`SetWheelFrictionMultiplier` принимает абсолютное значение и меняет только симуляцию. Для каждого колеса берём его собственную исходную величину. При 115% получается 4,6, при 500% — 20, при 10 000% — 400. После `ResetVehicle` Chaos создаёт новые колёса. Пока есть нестандартное значение, раз в 0,25 с проверяем замену и восстанавливаем настройки.

Газ и руль масштабируют только `ThrottleInputRate.RiseRate` и `SteeringInputRate.RiseRate` экземпляра движения. В Overworld исходные скорости нарастания равны 6 и 2,5 в секунду, скорости возврата — 10 и 5. Для проверки короткого нажатия сравнивай `ThrottleInput` и `SteeringInput` после сглаживания, угол колеса и момент. `GetThrottleInput()` и `GetSteeringInput()` показывают исходную команду и при полном нажатии всегда дают единицу независимо от этих настроек.

Для сравнения на конфетном участке загрузи `content2/level/level2` в Overworld. Наклонная `pastila` находится между `checkpoint_16` и `checkpoint_16_1`. При одинаковом старте сравни боковой снос и число кадров, в которых у каждого колеса есть контакт (`GetWheelState` → `bInContact`). Повтори на 100% после сброса.

На первом узком подъёме после `checkpoint_16` проверь `Cube_005` (`StaticMeshActor_323`). 26.12.2026 в `overworld_dev` измерили ширину опоры около 34 см. При старте в (-31616, -9299, 13062), Pitch 9°, Yaw 177° и газе 0,48 переднее колесо сошло с края примерно через 1,2 с на 100%, 130% и 500%. Для сравнения проезжали 1,8 м без руления при Yaw 177°, 178°, 180° и 183°, по разу на 100% и 500%. С непрерывным контактом обоих колёс пройдено 2/8 попыток. С временной плоской опорой шириной 34 см поверх округлого верха — 8/8. Тестовая опора в карту не записана. Этот результат относится к прямому отрезку, поворот дальше требует отдельной проверки.

## Если байк не реагирует на газ

1. В base/controller_base проверь активный input/imc_base и события ia_throttle_Gamepad и ia_steering_Gamepad для нужного устройства. После меню начни с [фокуса](UI.md).
2. Проверь, каким Pawn реально управляет контроллер, кто получает вызов интерфейса и какое значение доходит до движения. Сравни до и после [рестарта](Restart.md).
3. При корректном вводе проверь назначенные классы колёс, кривую момента, контакт с поверхностью и состояние физики. При расхождении между игроками перейди к [синхронизации](Network.md).

Для изменения физики используй один участок, одинаковый старт, разгон, торможение и приземление. Фиксируй скорость и время в одинаковых точках. Для трюка сравни успешное и сорванное приземление, число начислений в statRecorder и сброс при повторе.
