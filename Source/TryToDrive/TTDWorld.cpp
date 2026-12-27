#include "TTDDiagnostics.h"
#include "Engine/World.h"
#include "Engine/NetDriver.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "UObject/UnrealType.h"
#include "UObject/SoftObjectPtr.h"

#include "GameFramework/GameModeBase.h"
#include "InputMappingContext.h"
void UTTDDiagnostics::ObserveWorld()
{
    UWorld *World = W();
    if (!World)
    {
        return;
    }

    switch (World->GetNetMode())
    {
    case NM_Standalone:
        Role = TEXT("Standalone");
        break;
    case NM_DedicatedServer:
        Role = TEXT("DedicatedServer");
        break;
    case NM_ListenServer:
        Role = TEXT("ListenServer");
        break;
    case NM_Client:
        Role = TEXT("Client");
        break;
    default:
        Role = TEXT("Unknown");
        break;
    }

    UWorld *Prev = PrevWorld.Get();
    const bool bWorldChanged = (Prev != World);

    if (bWorldChanged)
    {
        PrevWorld = World;

        Bike = nullptr;
        BikeMovement.Reset();
        NetConnPrev.Reset();
        bArmThrottle = PrevW = bHasPrev = false;
        PrevTh = PrevBr = -99.f;
        JumpTimes.Reset();
        LastSnapshot = 0;
        Corrections = 0;
        Ping = Jitter = Loss = BikeError = -1.f;

        Map = UGameplayStatics::GetCurrentLevelName(World, true);

        const UNetDriver *NetDriver = World->GetNetDriver();
        const FString NetDriverClass = NetDriver ? NetDriver->GetClass()->GetName() : FString(TEXT("None"));

        Event(TEXT("world"), FString::Printf(TEXT("Map=%s NetDriver=%s"), *Map, *NetDriverClass));

        if (Map == TEXT("mainMenu"))
        {
            if (LastState.IsSet())
                Event(TEXT("return_menu"));
            LastState.Reset();
            return;
        }
    }

    // Player counts
    int32 PlayerCount = 0;
    int32 ReadyCount = 0;

    if (AGameStateBase *GS = World->GetGameState())
        for (APlayerState *PS : GS->PlayerArray)
        {
            if (!PS)
            {
                continue;
            }

            ++PlayerCount;

            if (const FBoolProperty *ReadyProp = FindFProperty<FBoolProperty>(PS->GetClass(), TEXT("IsReady")))
            {
                if (ReadyProp->GetPropertyValue_InContainer(PS))
                {
                    ++ReadyCount;
                }
            }
        }

    // Countdown from GameMode
    int32 CountDown = -1;
    if (const AGameModeBase *GM = World->GetAuthGameMode())
    {
        if (const FIntProperty *CountProp = FindFProperty<FIntProperty>(GM->GetClass(), TEXT("countDownValue")))
        {
            CountDown = CountProp->GetPropertyValue_InContainer(GM);
        }
    }

    // Local controller class
    TTDDiagnostic::FWorldSample State;
    State.Players = PlayerCount;
    State.Ready = ReadyCount;
    State.Countdown = CountDown;

    if (APlayerController *LocalPC = World->GetFirstPlayerController())
    {
        State.Controller = LocalPC->GetClass()->GetFName();

        if (const AHUD *Hud = LocalPC->GetHUD())
        {
            State.Hud = Hud->GetClass()->GetFName();
        }

        if (const APawn *Pawn = LocalPC->GetPawn())
        {
            State.Pawn = Pawn->GetClass()->GetFName();
        }

        if (ULocalPlayer *LP = LocalPC->GetLocalPlayer())
        {
            if (const UEnhancedInputLocalPlayerSubsystem *Sub = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
            {
                static const TSoftObjectPtr<UInputMappingContext> BaseContext(
                    FSoftObjectPath(TEXT("/Game/content0/scripts/input/imc_base.imc_base")));
                if (const UInputMappingContext *IMC = BaseContext.Get())
                {
                    State.bMappingApplied = Sub->HasMappingContext(IMC);
                }
            }
        }
    }

    if (!LastState.IsSet() || !(State == LastState.GetValue()))
    {
        LastState = State;
        Event(TEXT("state"), FString::Printf(
            TEXT("Players=%d Ready=%d CountDown=%d PC=%s HUD=%s Pawn=%s IMC=%s"), PlayerCount, ReadyCount,
            CountDown, *State.Controller.ToString(), *State.Hud.ToString(), *State.Pawn.ToString(),
            State.bMappingApplied ? TEXT("true") : TEXT("false")));
    }
}
