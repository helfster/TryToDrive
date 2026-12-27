#include "TTDDiagnostics.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/NetDriver.h"
#include "GameFramework/Actor.h"
#include "Engine/Canvas.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "HAL/PlatformTime.h"
#include "TimerManager.h"

void UTTDDiagnostics::Initialize(FSubsystemCollectionBase &Collection)
{
    Super::Initialize(Collection);
    bEnabled = !FParse::Param(FCommandLine::Get(), TEXT("NoTTDDiagnostics"));
    bool bCfg = true;
    GConfig->GetBool(TEXT("/Script/TryToDrive.TTDDiagnostics"), TEXT("bEnabled"), bCfg, GGameIni);
    if (!bCfg)
        bEnabled = false;
    if (!bEnabled)
        return;
    bPanel = FParse::Param(FCommandLine::Get(), TEXT("TTDPanel"));
    StartTime = Now();
    StartFiles();
    Event(TEXT("start"));

    GEngine->OnNetworkFailure().AddWeakLambda(
        this, [this](UWorld *World, UNetDriver *, ENetworkFailure::Type Failure, const FString &ErrorString) {
            if (World == W())
            {
                Event(TEXT("network_failure"), FString::FromInt((int32)Failure));
            }
        });

    GEngine->OnTravelFailure().AddWeakLambda(
        this, [this](UWorld *World, ETravelFailure::Type Failure, const FString &ErrorString) {
            if (World == W())
            {
                Event(TEXT("travel_failure"), FString::FromInt((int32)Failure));
            }
        });

    FWorldDelegates::OnSeamlessTravelStart.AddWeakLambda(this, [this](UWorld *World, const FString &MapName) {
        if (World == W())
        {
            Event(TEXT("seamless_travel_start"));
        }
    });
    StartPhysics();
}

void UTTDDiagnostics::Deinitialize()
{
    if (!bEnabled)
    {
        Super::Deinitialize();
        return;
    }
    if (GEngine)
    {
        GEngine->OnNetworkFailure().RemoveAll(this);
        GEngine->OnTravelFailure().RemoveAll(this);
    }
    FWorldDelegates::OnSeamlessTravelStart.RemoveAll(this);
    RemovePanel();
    Event(TEXT("stop"));
    StopPhysics();
    Session(false);
    FlushFiles();
    bEnabled = false;
    Super::Deinitialize();
}

void UTTDDiagnostics::Tick(float Dt)
{
    if (!bEnabled || !W() || !W()->IsGameWorld())
        return;
    if (W() != PrevWorld.Get())
        ObserveWorld();
    Frame(Dt);
    TickInput();
    if (CsvUsed < TTDDiagnostic::CsvLimit)
        CaptureInput();
    TrackPose(Dt);
    double T = Now();
    if (T - LastSample >= 0.2)
    {
        ObserveWorld();
        Session(true);
        BindBike();
        HandleProbe();
        SampleNet(Dt);
        if (CsvUsed < TTDDiagnostic::CsvLimit)
        {
            SampleBike(Dt);
            SampleObstacles();
        }
        LastSample = T;
    }
    if (T - LastFlush >= 1.0)
    {

        FlushFiles();
        LastFlush = T;
    }
}

TStatId UTTDDiagnostics::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UTTDDiagnostics, STATGROUP_Tickables);
}

bool UTTDDiagnostics::IsTickable() const
{
    return bEnabled;
}

UWorld *UTTDDiagnostics::GetTickableGameObjectWorld() const
{
    return GetWorld();
}
