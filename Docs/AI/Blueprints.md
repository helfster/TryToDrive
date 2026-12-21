# Индекс Blueprint TTD

Срез штатного MCP UE 5.9 от 21.12.2026. Поиск по имени пакета или родителю. Путь состоит из заголовка раздела и имени ассета. Число графов включает вложенные графы из ListGraphs. Ноль допустим для класса данных. При переименовании сверяйся с реестром редактора.

[Карта архитектуры](Architecture.md) · [Охват и ограничения](../Audit.md)

## /Game/content0/data

| Ассет | Родитель | Графы |
|---|---|---:|
| data_Controller | PrimaryDataAsset | 1 |
| data_ControllerAction | PrimaryDataAsset | 2 |
| data_GameplayKey | PrimaryDataAsset | 2 |
| data_GuideText | PrimaryDataAsset | 1 |
| data_HelperSlot | PrimaryDataAsset | 3 |
| data_OfflineProfile | SaveGame | 1 |
| data_PlaySave | SaveGame | 1 |
| data_PlayerProfile | SaveGame | 2 |
| data_Popup | PrimaryDataAsset | 1 |
| data_Settings | PrimaryDataAsset | 3 |
| data_Title | PrimaryDataAsset | 2 |
| data_TitleCondition | PrimaryDataAsset | 2 |
| data_map | PrimaryDataAsset | 1 |

## /Game/content0/data/1_Save

| Ассет | Родитель | Графы |
|---|---|---:|
| Save_Mapper | SaveGame | 1 |

## /Game/content0/data/Customization

| Ассет | Родитель | Графы |
|---|---|---:|
| Save_Customization | SaveGame | 1 |

## /Game/content0/data/data_Helper

| Ассет | Родитель | Графы |
|---|---|---:|
| data_HelperMovement | data_HelperSlot_C | 2 |

## /Game/content0/data/data_Titles/title_developer_conditions

| Ассет | Родитель | Графы |
|---|---|---:|
| tc_developer_class | data_TitleCondition_C | 2 |

## /Game/content0/scripts/Customization

| Ассет | Родитель | Графы |
|---|---|---:|
| ABP_Customization_Character | AnimInstance | 14 |
| BP_Bike_Customization | Actor | 2 |
| BP_Character_Custom | Actor | 2 |

## /Game/content0/scripts/animations

| Ассет | Родитель | Графы |
|---|---|---:|
| bikeScaled_animBP | VehicleAnimationInstance | 5 |
| bike_char | AnimInstance | 13 |
| menu_char | AnimInstance | 5 |

## /Game/content0/scripts/base

| Ассет | Родитель | Графы |
|---|---|---:|
| ConfDataLib | BlueprintFunctionLibrary | 8 |
| SavDataLib | BlueprintFunctionLibrary | 18 |
| achievementsLib | BlueprintFunctionLibrary | 1 |
| controller_base | PlayerController | 47 |
| gamemode_base | GameModeBase | 5 |
| gameplay_state | PlayerState | 11 |
| hud_gameplay_base | HUD | 2 |
| myFunctions | BlueprintFunctionLibrary | 34 |
| myGameInstance | AdvancedFriendsGameInstance | 39 |

## /Game/content0/scripts/base/SavData

| Ассет | Родитель | Графы |
|---|---|---:|
| SavData | SaveGame | 1 |

## /Game/content0/scripts/base/player

| Ассет | Родитель | Графы |
|---|---|---:|
| myChar | Character | 2 |
| player_avatar | Pawn | 2 |
| player_bike | WheeledVehiclePawn | 61 |

## /Game/content0/scripts/base/wheels

| Ассет | Родитель | Графы |
|---|---|---:|
| wheel_front | ChaosVehicleWheel | 1 |
| wheel_rear | ChaosVehicleWheel | 1 |

## /Game/content0/scripts/components

| Ассет | Родитель | Графы |
|---|---|---:|
| comp_distantSound | ActorComponent | 1 |
| trampoline_mesh_redirector | ActorComponent | 1 |

## /Game/content0/scripts/interfaces

| Ассет | Родитель | Графы |
|---|---|---:|
| IBike | Interface | 4 |
| IController | Interface | 3 |
| IMovablePlatform | Interface | 1 |

## /Game/content0/scripts/level

| Ассет | Родитель | Графы |
|---|---|---:|
| level_conveyor | Actor | 24 |
| level_mCar | level_movable_C | 8 |
| level_movable | Actor | 8 |
| level_popup | Actor | 12 |
| level_rolling_spawn | Actor | 2 |
| level_rolling_spawn_Child_Winter | level_rolling_spawn_C | 2 |
| level_shake | Actor | 2 |
| level_spinner | Actor | 9 |
| level_trampoline | Actor | 18 |

## /Game/content0/scripts/level/canon

| Ассет | Родитель | Графы |
|---|---|---:|
| canon_guilotina | canon_shell_C | 2 |
| canon_kom | canon_shell_C | 2 |
| canon_podarok | canon_shell_C | 2 |
| canon_pumpkin | canon_shell_C | 2 |
| canon_shell | Actor | 2 |
| canon_shell_pirate | canon_shell_C | 2 |
| level_canon | Actor | 2 |

## /Game/content0/scripts/level/elevator

| Ассет | Родитель | Графы |
|---|---|---:|
| level_elevator | Actor | 9 |

## /Game/content0/scripts/level/gameFinisher

| Ассет | Родитель | Графы |
|---|---|---:|
| gameFinisher | Actor | 2 |

## /Game/content0/scripts/level/rolling

| Ассет | Родитель | Графы |
|---|---|---:|
| area_rollingRespawn | Actor | 2 |
| level_rolling_legacy | Actor | 6 |
| level_rolling_object | Actor | 3 |
| level_rolling_object_Child_Kom | level_rolling_object_C | 2 |
| level_rolling_object_Child_box | level_rolling_object_C | 2 |
| level_rolling_object_Child_cylinder | level_rolling_object_C | 2 |
| level_rolling_object_Child_red_sphere | level_rolling_object_C | 2 |

## /Game/content0/scripts/level/rolling_new

| Ассет | Родитель | Графы |
|---|---|---:|
| l_rollingNew | Actor | 2 |
| l_rollingSpawner_new | Actor | 2 |

## /Game/content0/scripts/systems/configSystem

| Ассет | Родитель | Графы |
|---|---|---:|
| configComp | ActorComponent | 2 |

## /Game/content0/scripts/systems/controlHelper

| Ассет | Родитель | Графы |
|---|---|---:|
| controlHelper | ActorComponent | 6 |

## /Game/content0/scripts/systems/controlHelper/ui

| Ассет | Родитель | Графы |
|---|---|---:|
| uw_ch_slot | UserWidget | 1 |
| uw_control_helper | UserWidget | 2 |

## /Game/content0/scripts/systems/restartSystem

| Ассет | Родитель | Графы |
|---|---|---:|
| Checkpoint | Actor | 7 |
| lib_restart | BlueprintFunctionLibrary | 2 |
| restartSystem | ActorComponent | 10 |

## /Game/content0/scripts/systems/statSystem

| Ассет | Родитель | Графы |
|---|---|---:|
| statRecorder | ActorComponent | 4 |
| systemStatLibrary | BlueprintFunctionLibrary | 15 |

## /Game/content0/scripts/systems/trickSystem

| Ассет | Родитель | Графы |
|---|---|---:|
| trickHandler | ActorComponent | 1 |

## /Game/content0/scripts/tools

| Ассет | Родитель | Графы |
|---|---|---:|
| checkpoint_tools | ActorActionUtility | 1 |
| checkpoint_tools_ui | EditorUtilityWidget | 2 |

## /Game/content0/scripts/ui

| Ассет | Родитель | Графы |
|---|---|---:|
| capsule | UserWidget | 1 |
| uw_cursor | UserWidget | 1 |
| uw_finisher | UserWidget | 3 |
| uw_gameplay_base | UserWidget | 1 |
| uw_gameplay_keyHelper | UserWidget | 7 |
| uw_gameplay_timer | UserWidget | 2 |
| uw_guide | UserWidget | 7 |

## /Game/content0/scripts/ui/LEGACY

| Ассет | Родитель | Графы |
|---|---|---:|
| ui_button | UserWidget | 2 |
| ui_load | UserWidget | 1 |
| uw_controller_guide | UserWidget | 1 |
| uw_controller_prompt | UserWidget | 2 |
| uw_menu_item | UserWidget | 1 |
| uw_player_hud | UserWidget | 3 |

## /Game/content0/scripts/ui/gameplay

| Ассет | Родитель | Графы |
|---|---|---:|
| uw_checkpoint | UserWidget | 2 |
| uw_coopJump_informer | UserWidget | 1 |

## /Game/content0/scripts/ui/rich_text

| Ассет | Родитель | Графы |
|---|---|---:|
| guide_image_decorator | RichTextBlockImageDecorator | 1 |

## /Game/content0/scripts/ui/savesLoaderUI

| Ассет | Родитель | Графы |
|---|---|---:|
| uw_savesLoader | UserWidget | 3 |
| uw_savesLoader_headerSlot | UserWidget | 2 |

## /Game/content0/scripts/ui/subs

| Ассет | Родитель | Графы |
|---|---|---:|
| notif_shareScreen | uw_notification_C | 1 |
| uw_gameplay_keyHelper_slot | UserWidget | 2 |
| uw_sel_onlineMode | UserWidget | 1 |
| uw_shadedBG | UserWidget | 1 |

## /Game/content0/workspots/bike_dev/scripts

| Ассет | Родитель | Графы |
|---|---|---:|
| phys_test | ActorComponent | 1 |

## /Game/content0/worlds/Test

| Ассет | Родитель | Графы |
|---|---|---:|
| BP_Get_Info | Actor | 2 |

## /Game/content0/worlds/lobby_new/scripts

| Ассет | Родитель | Графы |
|---|---|---:|
| controller_lobby_new | PlayerController | 22 |
| gamemode_lobbyNew | GameModeBase | 5 |
| hud_lobbyNew | HUD | 2 |
| pawn_lobbyNew | Pawn | 2 |
| playerState_lobby | PlayerState | 19 |

## /Game/content0/worlds/lobby_new/scripts/level

| Ассет | Родитель | Графы |
|---|---|---:|
| char_pose_pointer | Actor | 2 |

## /Game/content0/worlds/lobby_new/scripts/ui

| Ассет | Родитель | Графы |
|---|---|---:|
| uw_lobby_button | UserWidget | 2 |
| uw_lobby_new | UserWidget | 7 |
| uw_lobby_start_timer | UserWidget | 2 |
| uw_lobby_stats | UserWidget | 1 |
| uw_lobby_stats_ping | uw_lobby_stats_C | 2 |
| uw_playerCard | UserWidget | 2 |

## /Game/content0/worlds/lobby_new/scripts/ui/invite

| Ассет | Родитель | Графы |
|---|---|---:|
| uw_invite_list | UserWidget | 1 |
| uw_invite_slot | UserWidget | 1 |

## /Game/content0/worlds/main_menu/scripts

| Ассет | Родитель | Графы |
|---|---|---:|
| controller_menu | PlayerController | 6 |
| gamemode_menu | GameModeBase | 2 |
| hud_menu | HUD | 2 |
| pawn_menu | Pawn | 2 |

## /Game/content0/worlds/main_menu/scripts/ui

| Ассет | Родитель | Графы |
|---|---|---:|
| uw_buttons_layer | UserWidget | 2 |
| uw_logo | UserWidget | 1 |
| uw_main_menu | UserWidget | 16 |

## /Game/content0/worlds/main_menu/scripts/ui/notification

| Ассет | Родитель | Графы |
|---|---|---:|
| uw_notification | UserWidget | 1 |
| uw_notification_button | UserWidget | 2 |

## /Game/content0/worlds/main_menu/scripts/ui/notification/subs

| Ассет | Родитель | Графы |
|---|---|---:|
| uw_notification_init_error | uw_notification_C | 1 |

## /Game/content0/worlds/main_menu/scripts/ui/settings

| Ассет | Родитель | Графы |
|---|---|---:|
| ui_settings_slot_enum | UserWidget | 4 |

## /Game/content0/worlds/main_menu/scripts/ui/wait

| Ассет | Родитель | Графы |
|---|---|---:|
| uw_wait | UserWidget | 3 |
| uw_wait_findSession | uw_wait_C | 1 |
| uw_wait_init | uw_wait_C | 1 |
| uw_wait_loadingLobby | uw_wait_C | 1 |

## /Game/content0/worlds/main_menu_new/scripts

| Ассет | Родитель | Графы |
|---|---|---:|
| mm_controller | PlayerController | 22 |
| mm_gamemode | GameModeBase | 2 |
| mm_hud | HUD | 2 |
| mm_pawn | Pawn | 2 |

## /Game/content0/worlds/main_menu_new/ui

| Ассет | Родитель | Графы |
|---|---|---:|
| uw_grayInfo | UserWidget | 1 |
| uw_menu | UserWidget | 43 |
| uw_menu_slot | UserWidget | 11 |
| uw_menu_slot_rect | UserWidget | 1 |
| uw_menu_slot_settings_bool | uw_menu_slot_C | 2 |
| uw_menu_slot_settings_float | uw_menu_slot_C | 7 |

## /Game/content0/worlds/main_menu_new/ui/Credits

| Ассет | Родитель | Графы |
|---|---|---:|
| uw_Credits | UserWidget | 2 |

## /Game/content0/worlds/main_menu_new/ui/Cursor

| Ассет | Родитель | Графы |
|---|---|---:|
| uw_Cursor | UserWidget | 3 |

## /Game/content0/worlds/main_menu_new/ui/Customization

| Ассет | Родитель | Графы |
|---|---|---:|
| uw_Button_Customization | UserWidget | 2 |
| uw_Confirm_Bar | UserWidget | 4 |
| uw_Cust_Bike | UserWidget | 5 |
| uw_Cust_Character | UserWidget | 5 |
| uw_Cust_General | UserWidget | 4 |
| uw_Cust_Head | UserWidget | 5 |
| uw_Cust_Head_Color | UserWidget | 5 |
| uw_Cust_Shirt | UserWidget | 5 |
| uw_Cust_Shorts | UserWidget | 5 |
| uw_Cust_Spine | UserWidget | 5 |
| uw_Cust_Spine_Color | UserWidget | 5 |
| uw_menu_slot_slider | uw_menu_slot_C | 2 |

## /Game/content0/worlds/main_menu_new/ui/keyHelper

| Ассет | Родитель | Графы |
|---|---|---:|
| uw_key | UserWidget | 1 |
| uw_keyHelper | UserWidget | 4 |

## /Game/content0/worlds/main_menu_new/ui/mapPicker

| Ассет | Родитель | Графы |
|---|---|---:|
| uw_mapPicker | UserWidget | 3 |
| uw_mapPicker_difficulty | UserWidget | 4 |
| uw_mapPicker_keyHelper | UserWidget | 1 |
| uw_mapPicker_slot | UserWidget | 5 |

## /Game/content0/worlds/main_menu_new/ui/menu_slot

| Ассет | Родитель | Графы |
|---|---|---:|
| uw_enum_slot | UserWidget | 2 |
| uw_settings_bool | UserWidget | 9 |
| uw_settings_float | UserWidget | 7 |

## /Game/content0/worlds/overworld/scripts/level

| Ассет | Родитель | Графы |
|---|---|---:|
| crane | Actor | 7 |
| level_rolling_object_ChildCanBlue | level_rolling_object_C | 2 |
| level_rolling_object_ChildCanRed | level_rolling_object_C | 2 |
| level_statRecorder_raceStarted | Actor | 3 |

## /Game/content0/worlds/overworld/scripts/ui

| Ассет | Родитель | Графы |
|---|---|---:|
| uw_load_level | uw_wait_C | 4 |

## /Game/content0/worlds/overworld/scripts/ui/notification

| Ассет | Родитель | Графы |
|---|---|---:|
| uw_notif_connection_aborted | uw_notification_C | 1 |

## /Game/content3_MP/CartoonWaterShader/Blueprints/Buoyancy

| Ассет | Родитель | Графы |
|---|---|---:|
| BP_BuoyantActor | StaticMeshActor | 5 |
| BP_LakeManager | Actor | 8 |
| BP_OceanManager | Actor | 8 |
| BP_RiverManager | Actor | 8 |

## /Game/content3_MP/CartoonWaterShader/Blueprints/CartoonWaterBlueprints

| Ассет | Родитель | Графы |
|---|---|---:|
| BP_CartoonWater_Lake | Actor | 3 |
| BP_CartoonWater_Ocean | Actor | 4 |
| BP_CartoonWater_RiverTool | Actor | 14 |
| BP_WaterRipple_Lake | Actor | 3 |
| BP_WaterRipple_Ocean | Actor | 3 |
| BP_WaterRipple_River | Actor | 3 |
| BP_Waterfall | Actor | 4 |

## /Game/content3_MP/CartoonWaterShader/Blueprints/LightControl

| Ассет | Родитель | Графы |
|---|---|---:|
| BP_LightControl | Actor | 2 |

## /Game/content3_MP/CartoonWaterShader/Blueprints/Underwater

| Ассет | Родитель | Графы |
|---|---|---:|
| BP_Underwater_ScreenEffect | Actor | 2 |

## /Game/content3_MP/CartoonWaterShader/EpicGamesFog/Blueprints

| Ассет | Родитель | Графы |
|---|---|---:|
| BP_FogSheet | Actor | 2 |
| BP_LightBeam | Actor | 2 |

## /Game/content3_MP/CartoonWaterShader/Meshes/RowBoat

| Ассет | Родитель | Графы |
|---|---|---:|
| BP_Rowboat | StaticMeshActor | 5 |

## /Game/content3_MP/ControllerIconPack/Blueprints

| Ассет | Родитель | Графы |
|---|---|---:|
| BP_ControllerIcon_Functions | BlueprintFunctionLibrary | 34 |

## /Game/content3_MP/ControllerIconPack/DemoContent

| Ассет | Родитель | Графы |
|---|---|---:|
| BlueprintOverview | Actor | 2 |

## /Game/content3_MP/ControllerIconPack/DemoContent/Widgets

| Ассет | Родитель | Графы |
|---|---|---:|
| WB_Base | UserWidget | 1 |

## /Game/content3_MP/ControllerIconPack/DemoContent/Widgets/DS4

| Ассет | Родитель | Графы |
|---|---|---:|
| WB_DS4_Dark | UserWidget | 1 |
| WB_DS4_Light | UserWidget | 1 |
| WB_DS4_Outline | UserWidget | 1 |

## /Game/content3_MP/ControllerIconPack/DemoContent/Widgets/Joycon

| Ассет | Родитель | Графы |
|---|---|---:|
| WB_Joycon_Dark | UserWidget | 1 |
| WB_Joycon_Light | UserWidget | 1 |
| WB_Joycon_Outline | UserWidget | 1 |

## /Game/content3_MP/ControllerIconPack/DemoContent/Widgets/PC

| Ассет | Родитель | Графы |
|---|---|---:|
| WB_PC_Dark | UserWidget | 1 |
| WB_PC_Light | UserWidget | 1 |
| WB_PC_Outline | UserWidget | 1 |

## /Game/content3_MP/ControllerIconPack/DemoContent/Widgets/VR

| Ассет | Родитель | Графы |
|---|---|---:|
| WB_VR_Dark | UserWidget | 1 |
| WB_VR_Light | UserWidget | 1 |
| WB_VR_Outline | UserWidget | 1 |

## /Game/content3_MP/ControllerIconPack/DemoContent/Widgets/Xbox

| Ассет | Родитель | Графы |
|---|---|---:|
| WB_Xbox_Dark | UserWidget | 1 |
| WB_Xbox_Light | UserWidget | 1 |
| WB_Xbox_Outline | UserWidget | 1 |

## /Game/content3_MP/EasyFog/Blueprints

| Ассет | Родитель | Графы |
|---|---|---:|
| BP_EasyFog | Actor | 2 |

## /Game/content3_MP/EasySnow/Blueprints

| Ассет | Родитель | Графы |
|---|---|---:|
| BP_EasySnow | Actor | 3 |
| BP_EasySnowMask | Actor | 2 |
| BP_EasySnow_Games | Actor | 3 |

## /Game/content3_MP/EasySnow/EpicContentDemo/DemoRoom/Blueprints

| Ассет | Родитель | Графы |
|---|---|---:|
| BP_DemoDisplay | Actor | 13 |
| BP_DemoRoom | Actor | 14 |

## /Game/content3_MP/EasySnow/System/Presets

| Ассет | Родитель | Графы |
|---|---|---:|
| BP_EasySnow_Presets | PrimaryDataAsset | 1 |
