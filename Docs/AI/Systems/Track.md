# Препятствия и финиш

Пути от /Game/content0/scripts/level. Проверено по графам 21.12.2026. Сначала установи класс экземпляра на нужной карте через [индекс](../Blueprints.md).

| Симптом | Куда смотреть |
|---|---|
| Платформа не разворачивается | level_movable → Reaching A-Point Handler и Reaching B-Point Handler меняют _movingBackward. Calculating Movement задаёт относительное положение. |
| Лифт не реагирует | level_elevator проверяет player_bike при пересечении. В Tick ветви enum_elevatorState вызывают Lift. Проверь State до и после задержки. |
| Байк получает лишнюю скорость | level_trampoline → OnComponentBeginOverlap содержит два SetPhysicsLinearVelocity с Delay между ними. Есть также Launch Player. Сверь число фактических вызовов. |
| Вращение расходится между игроками | level_spinner → Start и Stop проходят Is Host. В Calculating Spin Speed меняется _curSpeed, в Spin вызывается SetRelativeRotation. Сравни угол и действие силы отдельно. |
| Конвейер движется, а байк стоит | level_conveyor → Conveyor Movement обновляет трансформации экземпляров и выполняет BoxTraceMulti. Сверь результат трассировки, ветку SetLinearDamping и AddForce. Построение сплайна находится в Construction Script. |

## Финиш

В gameFinisher/gameFinisher начало пересечения проходит приведение к player_bike, DoOnce, Finish Game - Host и Finish Game - Client. В ветке хоста есть Send Ach - Server и Sync Stats - Server у controller_base. В продолжении исходной цепочки есть RemoveMappingContext.

**Проверить в сетевой игре.** У класса gameFinisher по умолчанию Replicates=False. У двух событий финиша стоят [сетевые флаги](Network.md). Проверь значения экземпляра на карте, владельца и машины, где реально сработало пересечение. Сравни количество завершений, выдачу достижения, статистику и блокировку ввода на хосте и клиенте. Проверь повторный заезд после [рестарта](Restart.md).

[Маршрут проверки для дизайнера](../../Design/Track.md)
