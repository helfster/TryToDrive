#include "TTDChaosMode.h"
#include "TTDSound.h"
#include "HybridBikeMovementComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "GameplayTagContainer.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "UObject/StructOnScope.h"
#if TT_ENABLE_PRACTICE
#include "UnrealClient.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "TTDRideFX.h"
#include "Misc/Paths.h"
#include "TTDTeleportDebug.h"
#include "Widgets/Input/SButton.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogTTDChaos, Log, All);

namespace
{
FName ReadKey(UObject* Object, FName Name)
{
    auto* P = FindFProperty<FNameProperty>(Object->GetClass(), Name);
    return P ? P->GetPropertyValue_InContainer(Object) : NAME_None;
}

bool Flag(UObject* Object, FName Name)
{
    auto* P = FindFProperty<FBoolProperty>(Object->GetClass(), Name);
    return P && P->GetPropertyValue_InContainer(Object);
}

FName SavedKey(UGameInstance* Instance)
{
    if (!Instance || !Flag(Instance, TEXT("Is Map Saver?"))) return NAME_None;
    auto* Slot = FindFProperty<FStrProperty>(Instance->GetClass(), TEXT("Map Name"));
    if (!Slot || !Slot->GetPropertyValue_InContainer(Instance).StartsWith(TEXT("overworld_chaos")))
        return NAME_None;
    return ReadKey(Instance, TEXT("Checkpoint Key"));
}

bool RestoreKey(UActorComponent* Restart, FName Key)
{
    UFunction* Fn = Restart->FindFunction(TEXT("Set Checkpoint Key"));
    if (!Fn) return false;
    auto* NewKey = FindFProperty<FNameProperty>(Fn, TEXT("New Key"));
    auto* Notify = FindFProperty<FBoolProperty>(Fn, TEXT("Notify"));
    if (!NewKey || !Notify) return false;
    FStructOnScope Args(Fn);
    NewKey->SetPropertyValue_InContainer(Args.GetStructMemory(), Key);
    Notify->SetPropertyValue_InContainer(Args.GetStructMemory(), false);
    Restart->ProcessEvent(Fn, Args.GetStructMemory());
    return ReadKey(Restart, TEXT("Checkpoint Key")) == Key;
}

#if WITH_EDITOR
// Directly playing the map skips mm_controller.StartMatch. Use its idempotent
// game-instance function so gameplay_state does not wait for a network peer.
void PrepareSoloPreview(UWorld& World)
{
    auto* GI = World.GetGameInstance();
    if (World.GetNetMode() != NM_Standalone || !GI || GI->GetNumLocalPlayers() != 1) return;
    auto* Fn = GI->FindFunction(TEXT("Add Modifier"));
    auto* Arg = Fn ? FindFProperty<FStructProperty>(Fn, TEXT("New Mod")) : nullptr;
    if (!Arg || Fn->NumParms != 1 || !Arg->HasAnyPropertyFlags(CPF_Parm) ||
        Arg->Struct != FGameplayTag::StaticStruct()) return;
    const auto Tag = FGameplayTag::RequestGameplayTag(TEXT("Game.Modifier.Singleplayer"), false);
    if (!Tag.IsValid()) return;
    FStructOnScope Args(Fn);
    *Arg->ContainerPtrToValuePtr<FGameplayTag>(Args.GetStructMemory()) = Tag;
    GI->ProcessEvent(Fn, Args.GetStructMemory());
}
#endif
}

TArray<FName> UTTDChaosSettings::TemporaryPool(bool bSolo) const
{
    TArray<FName> Pool;
    Pool.Reserve(11);
    if (!bSolo || bSoloT01) Pool.Add(TEXT("T01"));
    if (!bSolo || bSoloT02) Pool.Add(TEXT("T02"));
    if (!bSolo || bSoloT04) Pool.Add(TEXT("T04"));
    if (!bSolo || bSoloT05) Pool.Add(TEXT("T05"));
    if (!bSolo || bSoloT06) Pool.Add(TEXT("T06"));
    if (!bSolo || bSoloT07) Pool.Add(TEXT("T07"));
    if (!bSolo || bSoloT08) Pool.Add(TEXT("T08"));
    if (!bSolo || bSoloT09) Pool.Add(TEXT("T09"));
    if (!bSolo || bSoloT10) Pool.Add(TEXT("T10"));
    if (!bSolo || bSoloT11) Pool.Add(TEXT("T11"));
    if (!bSolo || bSoloT12) Pool.Add(TEXT("T12"));
    return Pool;
}

FTTDBikeShape UTTDChaosSettings::ShapeFor(FName Id) const
{
    FTTDBikeShape Shape;
    for (uint8 Code : {1,2,3,4,6,7})
        if (Id == FName(*FString::Printf(TEXT("Z%02d"),Code))) Shape.Code = Code;
    Shape.Grip = FMath::Clamp(BallGrip, 0.10f, 0.85f);
    return Shape;
}

TArray<FName> FTTDChaosZone::Allowed(bool bSolo) const
{
    TArray<FName> Pool;
    if (bBigFront && (!bSolo || bBigFrontSingleplayer)) Pool.Add(TEXT("Z01"));
    if (bBigRear && (!bSolo || bBigRearSingleplayer)) Pool.Add(TEXT("Z02"));
    if (bLongFrame && (!bSolo || bLongFrameSingleplayer)) Pool.Add(TEXT("Z03"));
    if (bShortFrame && (!bSolo || bShortFrameSingleplayer)) Pool.Add(TEXT("Z04"));
    if (bOval && (!bSolo || bOvalSingleplayer)) Pool.Add(TEXT("Z06"));
    if (bBalls && (!bSolo || bBallsSingleplayer)) Pool.Add(TEXT("Z07"));
    if (bUmbrella && (!bSolo || bUmbrellaSingleplayer)) Pool.Add(TEXT("Z08"));
    if (bMeteors && (!bSolo || bMeteorsSingleplayer)) Pool.Add(TEXT("Z09"));
    if (bSaucer && (!bSolo || bSaucerSingleplayer)) Pool.Add(TEXT("E01"));
    if (bAquarium && (!bSolo || bAquariumSingleplayer)) Pool.Add(TEXT("E02"));
    if (bBubble && (!bSolo || bBubbleSingleplayer)) Pool.Add(TEXT("E03"));
    if (bLava && (!bSolo || bLavaSingleplayer)) Pool.Add(TEXT("E04"));
    return Pool;
}

const FTTDChaosZone* UTTDChaosSettings::FindZone(FName Key) const
{
    return Zones.FindByPredicate([Key](const FTTDChaosZone& Z){ return Z.Checkpoints.Contains(Key); });
}

bool UTTDChaosSettings::Validate(FString& Error) const
{
    return ValidateZones(Zones, Error);
}

bool UTTDChaosSettings::ValidateZones(const TArray<FTTDChaosZone>& Items, FString& Error)
{
    TSet<FName> Ids, Keys;
    for (const auto& Z : Items)
    {
        if (Z.Id.IsNone() || Ids.Contains(Z.Id) || Z.Checkpoints.IsEmpty() || Z.Allowed(false).IsEmpty())
        {
            Error = FString::Printf(TEXT("Invalid, empty or duplicate zone %s"), *Z.Id.ToString());
            return false;
        }
        Ids.Add(Z.Id);
        for (const FName Key : Z.Checkpoints)
        {
            if (Key.IsNone() || Keys.Contains(Key))
            {
                Error = FString::Printf(TEXT("Invalid or duplicate checkpoint %s"), *Key.ToString());
                return false;
            }
            Keys.Add(Key);
        }
    }
    return true;
}

bool UTTDChaosWorld::IsLocalCoop() const
{
    auto* GI = GetWorld()->GetGameInstance();
    if (!GI) return false;
    if (GI->GetNumLocalPlayers() > 1) return true;
    auto* Fn = GI->FindFunction(TEXT("Get Global Boolean"));
    auto* Key = Fn ? FindFProperty<FNameProperty>(Fn, TEXT("Key")) : nullptr;
    auto* Value = Fn ? FindFProperty<FBoolProperty>(Fn, TEXT("Value")) : nullptr;
    if (!Key || !Value || Fn->NumParms != 2) return false;
    FStructOnScope Args(Fn);
    Key->SetPropertyValue_InContainer(Args.GetStructMemory(), TEXT("TTD_LocalCoopPending"));
    GI->ProcessEvent(Fn, Args.GetStructMemory());
    return Value->GetPropertyValue_InContainer(Args.GetStructMemory());
}

void UTTDChaosWorld::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    if (!World.IsGameWorld()) return;
    const FString Map = UGameplayStatics::GetCurrentLevelName(&World, true);
    bMenu = Map.Equals(TEXT("mainMenu"), ESearchCase::IgnoreCase);
    if (World.GetNetMode() != NM_Client && Map == TEXT("overworld_chaos"))
    {
        if (World.GetNetMode() == NM_Standalone && IsLocalCoop()) return;
#if WITH_EDITOR
        PrepareSoloPreview(World);
#endif
        World.SpawnActor<ATTDChaosManager>();
    }
}

ATTDChaosManager::ATTDChaosManager()
{
    bReplicates = true;
    bAlwaysRelevant = true;
    SetReplicateMovement(false);
    PrimaryActorTick.bCanEverTick = true;
}

void ATTDChaosManager::BeginPlay()
{
    Super::BeginPlay();
    if (auto* Sound = UTTDSound::Get(GetWorld())) Sound->Prepare(false);
    if (HasAuthority())
    {
        Random.GenerateNewSeed();
        // Capture the map slot before the first overlap clears the load flag.
        // The game mode restores the transform before streamed checkpoints exist.
        LastKey = SavedKey(GetGameInstance());
        bRestoredRun = !LastKey.IsNone() || Flag(GetGameInstance(), TEXT("Is Load?"));
        const auto* Settings = GetDefault<UTTDChaosSettings>();
        Run.ZoneSeconds = FMath::Clamp(Settings->MinimumSeconds, 600, 900);
        FString Error;
        FindTriggers();
        bUseZones = UTTDChaosSettings::ValidateZones(LiveZones, Error);
        if (!bUseZones) UE_LOG(LogTTDChaos, Error, TEXT("%s. Invalid configuration, draws disabled."), *Error);
        UE_LOG(LogTTDChaos, Display, TEXT("Manager ready. Zones=%d net=%d saved=%s triggers=%d"), LiveZones.Num(), (int)GetNetMode(), *LastKey.ToString(), Triggers.Num());
    }
}

void ATTDChaosManager::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ATTDChaosManager, State);
    DOREPLIFETIME(ATTDChaosManager, Cue);
}

double ATTDChaosManager::ServerTime() const
{
    AGameStateBase* GS = GetWorld()->GetGameState();
    return GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

bool ATTDChaosManager::BindBike()
{
    if (Bike.IsValid() && Restart.IsValid() && Move.IsValid()) return true;
    if (AppliedSerial) ClearEffect();
    for (TActorIterator<APawn> It(GetWorld()); It; ++It)
    {
        auto* Movement = It->FindComponentByClass<UHybridBikeMovementComponent>();
        if (!Movement) continue;
        for (auto* C : It->GetComponents())
        {
            if (C && C->GetClass()->GetFName() == TEXT("restartSystem_C"))
            {
                Bike = *It;
                Restart = C;
                Move = Movement;
                if (HasAuthority())
                    Bike->OnActorBeginOverlap.AddUniqueDynamic(this, &ATTDChaosManager::CheckpointOverlap);
                UE_LOG(LogTTDChaos, Display, TEXT("Bound bike %s checkpoint=%s loaded=%d"),
                    *It->GetName(), *ReadKey(C, TEXT("Checkpoint Key")).ToString(), Flag(*It, TEXT("bIsLoadingFinished")));
                return true;
            }
        }
    }
    return false;
}

void ATTDChaosManager::CheckpointOverlap(AActor* SelfActor, AActor* Other)
{
    // On harder difficulties crossing the physical trigger need not set a save point.
    if (SelfActor != Bike.Get() || !Other || Other->GetClass()->GetFName() != TEXT("Checkpoint_C")
        || Flag(Other, TEXT("bIsDevelopmentOnly")) || Run.bRespawning) return;
    Crossing = ReadKey(Other, TEXT("Key"));
}

void ATTDChaosManager::StepServer(double Now)
{
    FName Key = ReadKey(Restart.Get(), TEXT("Checkpoint Key"));
    if (!bUseZones || !Flag(Bike.Get(), TEXT("bIsLoadingFinished"))) return;

    const bool bReset = Flag(Restart.Get(), TEXT("bIsRestarting"));
    if (bReset)
    {
        LastPos.Reset();
        Crossing = NAME_None;
        if (bStarted && Run.BeginRespawn(Now))
        {
            State.bRestarting = true;
            ClearMeteors();
            ForceNetUpdate();
        }
        return;
    }
    if (!bStarted)
    {
        if (!LastKey.IsNone() && LastKey != Key)
        {
            if (RestoreKey(Restart.Get(), LastKey)) Key = LastKey;
            else UE_LOG(LogTTDChaos, Warning, TEXT("Cannot restore checkpoint %s"), *LastKey.ToString());
        }
        if (Key.IsNone()) return;
        UE_LOG(LogTTDChaos, Display, TEXT("Ready checkpoint=%s"), *Key.ToString());
        bStarted = true;
        // Watch the actual pedal axis on the authority, including the remote rider.
        Move->bWaitingForForwardAfterLoad = bRestoredRun;
        LastPos = Bike->GetActorLocation();
        LastKey = Key;
        Run.Start(ZoneAt(Key), Now);
        Publish();
    }
    else if (Run.bRespawning)
    {
        State.bRestarting = false;
        LastPos = Bike->GetActorLocation();
        LastKey = Key;
        Crossing = NAME_None;
        if (Run.FinishRespawn(ZoneAt(Key), Now)) Publish();
        ForceNetUpdate();
    }
    else if (!Triggers.IsEmpty())
    {
        // A practice jump lands on the checkpoint's bike projection, which
        // can be several metres beyond the trigger. Treat it as a new start.
        if (LastPos.IsSet() && LastKey != Key &&
            FVector::DistSquared(LastPos.GetValue(), Bike->GetActorLocation()) >= FMath::Square(1800.))
        {
            if (Run.Enter(ZoneAt(Key), Now)) Publish();
            LastPos = Bike->GetActorLocation();
        }
        else CheckGates(Now);
        LastKey = Key;
    }
    else if (LastKey != Key || !Crossing.IsNone())
    {
        const FName Boundary = LastKey != Key ? Key : Crossing;
        LastKey = Key;
        if (Run.Enter(ZoneAt(Boundary), Now)) Publish();
    }
    Crossing = NAME_None;
    if (Run.Advance(Now)) Publish();
    // A disconnected partner must not leave the remaining rider role-locked.
    if (Active == TEXT("T01") && !CanSwapRoles()) Publish();
}

bool ATTDChaosManager::IsSolo() const
{
    // Local co-op shares the singleplayer save slot but creates a second local player.
    return GetNetMode() == NM_Standalone && GetGameInstance() && GetGameInstance()->GetNumLocalPlayers() == 1;
}

bool ATTDChaosManager::CanSwapRoles() const
{
    if (GetNetMode() == NM_Standalone) return IsSolo();
    const auto* GS = GetWorld()->GetGameState();
    if (!GS) return false;
    int32 Players = 0;
    for (const APlayerState* P : GS->PlayerArray)
        if (IsValid(P) && !P->IsOnlyASpectator()) ++Players;
    return Players == 2;
}

void ATTDChaosManager::Publish()
{
    // Keep tracking real crossings and respawns behind an F10 override.
    // Manual selections must never enter either random history.
    if (State.Phase == uint8(ETTDPhase::Manual))
    {
#if TT_ENABLE_PRACTICE
        if (!State.Effect.IsNone() && !CanDebugEffect(State.Effect))
            SetEffect(NAME_None, ETTDPhase::Manual, 0);
#endif
        return;
    }
    const auto* Settings = GetDefault<UTTDChaosSettings>();
    FName Id;
    if (Run.Phase == ETTDPhase::Temporary)
    {
        auto Pool = Settings->TemporaryPool(IsSolo());
        if (!CanSwapRoles()) Pool.Remove(TEXT("T01"));
        Id = TemporaryHistory.Draw(Pool, Random);
        if (Id.IsNone()) Run.Set(ETTDPhase::Free, NAME_None, 0);
    }
    else if (!Run.ZoneId.IsNone())
    {
        const auto* Zone = LiveZones.FindByPredicate([this](const FTTDChaosZone& Z){ return Z.Id == Run.ZoneId; });
        const auto Pool = Zone ? Zone->Allowed(IsSolo()) : TArray<FName>();
        if (Pool.IsEmpty()) Run.Set(ETTDPhase::Free, Run.ZoneId, 0);
        else if (Run.Phase == ETTDPhase::Zone) Id = ZoneHistory.Draw(Pool, Random);
    }
    SetEffect(Id, Run.Phase, Run.EndTime);
}

void ATTDChaosManager::SetEffect(FName Id, ETTDPhase Phase, double EndTime)
{
    State.Effect = Id;
    State.Shape = GetDefault<UTTDChaosSettings>()->ShapeFor(Id);
    State.Zone = Run.ZoneId;
    State.Phase = static_cast<uint8>(Phase);
    State.EndTime = EndTime;
    State.bRestarting = Run.bRespawning;
    ++State.Serial;
    ForceNetUpdate();
    SyncEffect();
}

void ATTDChaosManager::OnRep_State()
{
    if (HasActorBegunPlay() && BindBike()) SyncEffect();
}

void ATTDChaosManager::SyncEffect()
{
    if (State.Serial == AppliedSerial || !Move.IsValid()) return;
    ClearEffect();
    Active = State.Effect;
    if (auto* Sound = UTTDSound::Get(GetWorld())) Sound->BeginEffect(Active);
    AppliedSerial = State.Serial;
    RevealUntil = ServerTime() + 6.0;
    NextMeteor = ServerTime() + 1.5;
    if (HasAuthority())
    {
        using EDrive = UHybridBikeMovementComponent::EChaosDrive;
        if (Active == TEXT("T02")) Move->ChaosDrive = EDrive::Sensitive;
        if (Active == TEXT("T04")) Move->ChaosDrive = EDrive::Inverted;
        if (Active == TEXT("T05")) Move->ChaosDrive = EDrive::Cruise;
        if (Active == TEXT("T01"))
        {
            if (IsSolo()) Move->ChaosDrive = EDrive::SwappedAxes;
            else UpdateRoles(true);
        }
    }
    if (State.Shape.Code || Active == TEXT("T09")) ApplyBikeShape();
    BeginEvent();
    SetupProps();
    if (GetNetMode() != NM_DedicatedServer) SetupView();
    UE_LOG(LogTTDChaos, Display, TEXT("%s serial=%d phase=%d zone=%s effect=%s end=%.2f"),
        HasAuthority() ? TEXT("Authority") : TEXT("Replica"), AppliedSerial, State.Phase,
        *State.Zone.ToString(), *Active.ToString(), State.EndTime);
}

void ATTDChaosManager::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!BindBike()) return;
    if (HasAuthority()) StepServer(ServerTime());
    SyncEffect();
    if (!State.Serial) return;
    if (!HUD && GetNetMode() != NM_DedicatedServer) CreateHUD();
    UpdateEffect(DeltaSeconds);
#if TT_ENABLE_PRACTICE
    // Launch switches are fixed for the process. Keep gameplay state per world.
    static const bool bPairTest = FParse::Param(FCommandLine::Get(), TEXT("TTDChaosPair"));
    static const bool bSmokeTest = FParse::Param(FCommandLine::Get(), TEXT("TTDChaosSmoke"));
#if WITH_EDITOR
    static const bool bEventTest = FParse::Param(FCommandLine::Get(), TEXT("TTDChaosEventTest"));
    static const bool bDriveProfile = FParse::Param(FCommandLine::Get(), TEXT("TTDProfile"));
    if (bPairTest && HasEvent() && Cue.Serial==AppliedSerial && (LoggedCueSerial!=Cue.Serial || LoggedCueStage!=Cue.Stage))
    {
        LoggedCueSerial=Cue.Serial;
        LoggedCueStage=Cue.Stage;
        UE_LOG(LogTTDChaos,Display,TEXT("Pair cue net=%d effect=%s serial=%d stage=%d level=%d since=%.2f value=%.2f"),
            int32(GetNetMode()),*Active.ToString(),Cue.Serial,Cue.Stage,Cue.Level,Cue.Since,Cue.Value);
    }
    static const bool bInputTest = FParse::Param(FCommandLine::Get(),TEXT("TTDChaosInputs"));
    if (bInputTest && HasAuthority() && IsSolo())
    {
        InputCheck(ServerTime());
        return;
    }
    if (bEventTest && HasAuthority() && IsSolo())
    {
        CheckEvents(ServerTime());
        return;
    }
    if (bDriveProfile && HasAuthority() && IsSolo())
    {
        DriveCheck(ServerTime());
        return;
    }
#endif
    if (bSmokeTest && HasAuthority()) Smoke(ServerTime());
    if (bPairTest && HasAuthority()
        && GetWorld()->GetGameState() && GetWorld()->GetGameState()->PlayerArray.Num() == 2 && ServerTime() > TestAt)
    {
        if (!bStarted) return;
        if (!TestAt) { TestAt = ServerTime() + 1.0; return; }
        static const FName TestEffects[] = {TEXT("Z01"), TEXT("Z02"), TEXT("Z03"), TEXT("Z04"), TEXT("Z06"), TEXT("Z07"),
            TEXT("T09"), TEXT("Z09"), TEXT("E01"), TEXT("E02"), TEXT("E03"), TEXT("E04"), TEXT("T01"), TEXT("T11"), TEXT("Z08"), TEXT("T04"), TEXT("T07"), TEXT("T06"), TEXT("T08"), TEXT("T10"), TEXT("T12"), TEXT("T02"), TEXT("T05")};
        DebugEffect(TestEffects[TestStep++ % UE_ARRAY_COUNT(TestEffects)]);
#if WITH_EDITOR
        if (Active==TEXT("E02") || Active==TEXT("E03"))
        {
            if (auto* Body=Cast<UPrimitiveComponent>(Bike->GetRootComponent()))
                Body->SetPhysicsLinearVelocity(FVector(0,0,Active==TEXT("E02") ? 520. : 405.));
        }
#endif
        TestAt = ServerTime() + (Active == TEXT("Z09") ? 3.8 : 2.45);
    }
#endif
}

void ATTDChaosManager::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Bike.IsValid()) Bike->OnActorBeginOverlap.RemoveDynamic(this, &ATTDChaosManager::CheckpointOverlap);
    ClearEffect();
    if (HUD && GetWorld()->GetGameViewport())
        GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(HUD.ToSharedRef());
    Badge.Reset();
    HUD.Reset();
    Super::EndPlay(Reason);
}

#if TT_ENABLE_PRACTICE
bool ATTDChaosManager::CanDebugEffect(FName Id) const
{
    if (!HasAuthority() || !bStarted || Run.bRespawning || !Move.IsValid()) return false;
    if (Id.IsNone() || Id == TEXT("Stop")) return true;
    if (Id == TEXT("T01") && !CanSwapRoles()) return false;
    const auto* Settings = GetDefault<UTTDChaosSettings>();
    const bool bSolo = IsSolo();
    if (Settings->TemporaryPool(bSolo).Contains(Id)) return true;
    for (const auto& Zone : LiveZones)
    {
        if ((Run.ZoneId.IsNone() || Run.ZoneId == Zone.Id) && Zone.Allowed(bSolo).Contains(Id)) return true;
    }
    return false;
}

void ATTDChaosManager::DebugEffect(FName Id)
{
    if (!CanDebugEffect(Id)) return;
    if (Id.IsNone())
    {
        if (State.Phase != uint8(ETTDPhase::Manual)) return;
        Run.Start(Run.ZoneId, ServerTime());
        State.Phase = uint8(Run.Phase);
        Publish();
        return;
    }
    SetEffect(Id == TEXT("Stop") ? NAME_None : Id, ETTDPhase::Manual, 0);
}

static FAutoConsoleCommandWithWorldAndArgs GChaosSelect(
    TEXT("TTD.Chaos"), TEXT("TTD.Chaos T04 | Z08 | Stop (no effects) | None (automatic)"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
    {
        if (W && Args.Num() == 1)
            for (TActorIterator<ATTDChaosManager> It(W); It; ++It) It->DebugEffect(FName(*Args[0]));
    }));

#if !UE_BUILD_SHIPPING
static bool ClickPracticeButton(const TSharedRef<SWidget>& Widget, FName Tag)
{
    if (Widget->GetTag() == Tag && Widget->GetType() == TEXT("SButton") && Widget->IsEnabled())
    {
        StaticCastSharedRef<SButton>(Widget)->SimulateClick();
        return true;
    }
    FChildren* Children = Widget->GetChildren();
    for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
        if (ClickPracticeButton(Children->GetChildAt(Index), Tag)) return true;
    return false;
}
#endif

#if WITH_EDITOR
// Compare the two limits on an isolated straight in the game world. Feed the
// same raw axes as normal riding, including the release between reverse and cruise.
void ATTDChaosManager::InputCheck(double Now)
{
    auto* Body = Cast<UPrimitiveComponent>(Bike->GetRootComponent());
    if (!Body || !bStarted || TestAt==MAX_dbl || !Move->IsPhysicsStateCreated() || Move->GetNumWheels()!=2) return;
    if (!DriveStart.IsSet())
    {
        DebugEffect(TEXT("Stop"));
        auto* Surface = NewObject<UStaticMeshComponent>(this);
        Surface->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
        Surface->SetCollisionProfileName(TEXT("BlockAll"));
        const FVector Origin=Bike->GetActorLocation()+FVector(0,0,3200);
        Surface->SetWorldTransform(FTransform(FQuat::Identity,Origin-FVector(0,0,50),FVector(300,32,1)));
        Surface->RegisterComponent();
        DriveStart=FTransform(FQuat::Identity,Origin+FVector(0,0,36),Bike->GetActorScale3D());
        TestAt=Now+.5;
        Move->DriveSample=FVector::ZeroVector;
        return;
    }
    if (Now<TestAt) return;
    const FName Steps[]={TEXT("Stop"),TEXT("T02"),TEXT("T05"),TEXT("T06"),TEXT("T09"),TEXT("Z09"),TEXT("T12")};
    if (TestStep>=UE_ARRAY_COUNT(Steps))
    {
        Move->DriveSample.Reset();
        DebugEffect(TEXT("Stop"));
        UE_LOG(LogTTDChaos,Display,TEXT("InputCheck complete"));
        TestAt=MAX_dbl;
        FPlatformMisc::RequestExit(false);
        return;
    }
    if (CapturedStep!=TestStep)
    {
        CapturedStep=TestStep;
        DebugEffect(Steps[TestStep]);
        Bike->SetActorTransform(DriveStart.GetValue(),false,nullptr,ETeleportType::TeleportPhysics);
        Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
        Body->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
        Move->SetTargetGear(1,true);
        Move->DriveSample=FVector::ZeroVector;
        Move->bWaitingForForwardAfterLoad=TestStep==2;
        DrivePhase=0;
        DrivePeak=DriveSteer=DriveTilt=0.f;
        TestAt=Now;
        return;
    }
    const double Age=Now-TestAt;
    const float Speed=Move->GetForwardSpeed();
    if (TestStep<2)
    {
        Move->DriveSample=FVector(0,Age>.5 ? 1 : 0,0);
        if (Age<7.) return;
        UE_LOG(LogTTDChaos,Display,TEXT("InputCheck %s speed=%.1f baseline=%.1f"),*Steps[TestStep].ToString(),Speed,StopSpeed);
        if (!TestStep) StopSpeed=Speed;
        else if (StopSpeed<50 || Speed<StopSpeed*1.85f || Speed>StopSpeed*2.15f)
            UE_LOG(LogTTDChaos,Error,TEXT("InputCheck speed ratio"));
    }
    if (TestStep==2)
    {
        Move->DriveSample=FVector(0,Age>1. && Age<1.6 ? 1:0,Age>=1.6 && Age<4.2 ? 1:0);
        if (Age>.6 && Age<1.) DriveTilt=FMath::Max(DriveTilt,FMath::Abs(Speed));
        if (Age>2. && Age<4.2) DriveSteer=FMath::Min(DriveSteer,Speed);
        if (Age<5.9) return;
        UE_LOG(LogTTDChaos,Display,TEXT("InputCheck cruise idle=%.1f reverse=%.1f resume=%.1f"),DriveTilt,DriveSteer,Speed);
        if (DriveTilt>12 || DriveSteer>-15 || Speed<25) UE_LOG(LogTTDChaos,Error,TEXT("InputCheck cruise"));
    }
    if (TestStep>=3)
    {
        if (TestStep==3 && !DrivePhase && Age>.45)
        {
            Move->RideCue(TEXT("Ready"),Bike->GetActorLocation(),1.f);
            DrivePhase=1;
        }
        if (TestStep==6 && View.IsValid()) View->Effect=TEXT("Profile");
        if (Age<(TestStep==5 ? 3.4 : (TestStep==6 ? 2.6 : 1.))) return;
        if (DrivePhase<2)
        {
            const FString File=FString::Printf(TEXT("Chaos26/Input-%u-%s.png"),FPlatformProcess::GetCurrentProcessId(),*Active.ToString());
            FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectSavedDir(),File),true,false,false,FIntRect(),true);
            DrivePhase=2;
            return;
        }
        if (FScreenshotRequest::IsScreenshotRequested()) return;
        if (TestStep==4 && View.IsValid() && DrivePhase<5)
        {
            View->Effect=TEXT("Profile");
            if (Age<1.6+(DrivePhase-2)*.85) return;
            const FString Frame=FString::Printf(TEXT("Chaos26/Input-%u-Selfie-%d.png"),FPlatformProcess::GetCurrentProcessId(),DrivePhase);
            FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectSavedDir(),Frame),true,false,false,FIntRect(),true);
            ++DrivePhase;
            return;
        }
    }
    ++TestStep;
}

// Identical straight, turn, brake and recovery on the same road, including a stock reference.
void ATTDChaosManager::DriveCheck(double Now)
{
    static const FName Cases[] = { TEXT("Stop"), TEXT("Z01"), TEXT("Z02"), TEXT("Z03"),
        TEXT("Z04"), TEXT("Z06"), TEXT("Z07"), TEXT("Stop") };
    auto* Body = Cast<UPrimitiveComponent>(Bike->GetRootComponent());
    if (!Body || !Move->IsPhysicsStateCreated() || Move->GetNumWheels() != 2 || !bStarted || TestAt == MAX_dbl) return;
    if (TestAt == 0)
    {
        // Start from rest even when the automatic opening draw was cruise control.
        DebugEffect(TEXT("Stop"));
        Move->DriveSample = FVector::ZeroVector;
        TestAt = Now + 2.5;
        return;
    }
    if (Now < TestAt) return;
    if (!DriveStart.IsSet())
    {
        FString Where;
        if (!FParse::Value(FCommandLine::Get(), TEXT("TTDProfileAt="), Where))
            DriveStart = Bike->GetActorTransform();
        else
        {
            const FName Key(*Where);
            for (TActorIterator<AActor> It(GetWorld()); It; ++It)
            {
                if (It->GetClass()->GetFName() != TEXT("Checkpoint_C") || ReadKey(*It,TEXT("Key")) != Key) continue;
                TArray<USceneComponent*> Components;
                It->GetComponents(Components);
                for (auto* C : Components)
                {
                    if (C && C->GetFName() == TEXT("bike projection"))
                    {
                        DriveStart = C->GetComponentTransform();
                        DriveStart->SetScale3D(Bike->GetActorScale3D());
                        break;
                    }
                }
                break;
            }
            if (!DriveStart.IsSet())
            {
                UE_LOG(LogTTDChaos, Error, TEXT("DRIVE missing projection %s"), *Where);
                TestAt = MAX_dbl;
                FPlatformMisc::RequestExit(false);
                return;
            }
            UE_LOG(LogTTDChaos, Display, TEXT("DRIVE start %s %s"), *Where, *DriveStart->GetLocation().ToString());
        }
    }
    const bool bStockOnly = FParse::Param(FCommandLine::Get(), TEXT("TTDStockOnly"));
    const int32 CaseIndex = bStockOnly ? 0 : TestStep;
    if (CapturedStep != TestStep)
    {
        if (TestStep >= UE_ARRAY_COUNT(Cases))
        {
            Move->DriveSample.Reset();
            UE_LOG(LogTTDChaos, Display, TEXT("DRIVE finished"));
            TestAt = MAX_dbl;
            FPlatformMisc::RequestExit(false);
            return;
        }
        CapturedStep = TestStep;
        DebugEffect(Cases[CaseIndex]);
        Bike->SetActorTransform(DriveStart.GetValue(), false, nullptr, ETeleportType::TeleportPhysics);
        Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
        Body->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
        Move->SetTargetGear(1,true);
        Move->DriveSample = FVector::ZeroVector;
        TestAt = Now;
        DrivePhase = 0;
        LaunchAt = JumpHeight = 0;
        bLifted = false;
        DrivePeak = DriveSteer = DriveTilt = DriveGround = DriveTime = 0;
    }
    const double Age = Now - TestAt;
    const bool bTurn = Age >= 0.94 && Age < 1.43;
    const float Speed = Move->GetForwardSpeed();
    Move->DriveSample = FVector(bTurn ? 0.34 : 0., Age > 0.50 && Age < 1.48 ? 0.75 : 0.,
        Age >= 1.48 && Speed > 22.f ? 0.95 : 0.);
    const auto& Out = Move->PhysicsVehicleOutput();
    if (Age >= 0.50 && Age < 2.45 && Out && Out->Wheels.Num() == 2)
    {
        DrivePeak = FMath::Max(DrivePeak,Speed);
        DriveSteer = FMath::Max(DriveSteer, FMath::Abs(float(Out->Wheels[0].SteeringAngle)));
        DriveTilt = FMath::Max(DriveTilt, FMath::Abs(float(Bike->GetActorRotation().Roll)));
        DriveTime += GetWorld()->GetDeltaSeconds();
        if (Move->GetWheelState(0).bInContact && Move->GetWheelState(1).bInContact)
            DriveGround += GetWorld()->GetDeltaSeconds();
    }
    if (DrivePhase < 2 && Age >= (DrivePhase ? 1.31 : 0.47) && !FScreenshotRequest::IsScreenshotRequested())
    {
        const FString File = FString::Printf(TEXT("Chaos26/Drive-%u-%d-%d.png"),
            FPlatformProcess::GetCurrentProcessId(), TestStep, DrivePhase++);
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectSavedDir(),File),true,false,false,FIntRect(),true);
    }
    if (Age < 2.65) return;
    if (!LaunchAt)
    {
        StopSpeed = Speed;
        LaunchAt = Now;
        LaunchZ = Bike->GetActorLocation().Z;
        // Standardize the start of the landing test independently of the jump input.
        FVector Velocity = Body->GetPhysicsLinearVelocity();
        Velocity.Z = 350.;
        Body->WakeAllRigidBodies();
        Body->SetPhysicsLinearVelocity(Velocity);
        UE_LOG(LogTTDChaos, Display, TEXT("LiftDiag step=%d vertical=%.2f"),
            TestStep, Body->GetPhysicsLinearVelocity().Z);
        return;
    }
    const bool bFront = Move->GetWheelState(0).bInContact;
    const bool bRear = Move->GetWheelState(1).bInContact;
    bLifted |= !bFront && !bRear;
    JumpHeight = FMath::Max(JumpHeight,Bike->GetActorLocation().Z-LaunchZ);
    if (Now - LaunchAt < 1.65) return;
    const bool bLanded = bLifted && JumpHeight > 15 && bFront && bRear &&
        FMath::Abs(Body->GetPhysicsLinearVelocity().Z) < 50 && FMath::Abs(Bike->GetActorRotation().Roll) < 28;
    const float Ground = DriveGround / FMath::Max(DriveTime, 0.01f);
    const bool bExpected = Cases[CaseIndex] == TEXT("Stop") ? Active.IsNone() : Active == Cases[CaseIndex];
    const bool bOK = bExpected && bLanded && DriveTime > 0.f && DrivePeak > 65 && FMath::Abs(StopSpeed) < DrivePeak * 0.6 && DriveSteer > 0.1 &&
        DriveTilt < 40 && Ground > 0.55 && Out && Out->Wheels.Num() == 2 && (State.Shape.Code != 0) == BikeDisplay.IsValid();
    UE_LOG(LogTTDChaos, Display, TEXT("DRIVE %d %s actual=%s ok=%d peak=%.1f stop=%.1f steer=%.1f roll=%.1f contact=%.2f rise=%.1f landed=%d yaw=%.2f"),
        TestStep, *Cases[CaseIndex].ToString(), *Active.ToString(), bOK, DrivePeak, StopSpeed, DriveSteer, DriveTilt, Ground, JumpHeight, bLanded,
        FRotator::NormalizeAxis(Bike->GetActorRotation().Yaw - DriveStart->Rotator().Yaw));
    if (!bOK) UE_LOG(LogTTDChaos, Error, TEXT("DRIVE check failed for %s"), *Cases[CaseIndex].ToString());
    ++TestStep;
}
#endif

// Exercise the same checkpoint and save path as a practice jump.
void ATTDChaosManager::TestJump(FName Key)
{
    auto* Practice = GetWorld()->GetSubsystem<UPracticeWorld>();
    if (!Practice) return;
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        if (It->GetClass()->GetFName() == TEXT("Checkpoint_C") && ReadKey(*It, TEXT("Key")) == Key)
        {
            Practice->Jump(*It, false);
            return;
        }
    }
    UE_LOG(LogTTDChaos, Error, TEXT("SMOKE missing checkpoint %s"), *Key.ToString());
}

void ATTDChaosManager::Smoke(double Now)
{
    if (Now < TestAt || State.bRestarting) return;
    if (!TestStep && !TestAt && FParse::Param(FCommandLine::Get(), TEXT("TTDChaosLoadTest")))
    {
        if (UFunction* Fn = Restart->FindFunction(TEXT("RespawnEvent")); Fn && Fn->NumParms == 0)
            Restart->ProcessEvent(Fn, nullptr);
        TestAt = Now + 1.1;
        return;
    }
    static const FName Steps[] = {TEXT("T01"),TEXT("T02"),TEXT("T04"),TEXT("T05"),TEXT("T06"),
        TEXT("T07"),TEXT("T08"),TEXT("T09"),TEXT("T10"),TEXT("T11"),TEXT("T12"),
        TEXT("Z01"),TEXT("Z02"),TEXT("Z03"),TEXT("Z04"),TEXT("Z06"),TEXT("Z07"),
        TEXT("Z08"),TEXT("Z09"),TEXT("E01"),TEXT("E02"),TEXT("E03"),TEXT("E04"),TEXT("Stop"),NAME_None};
#if WITH_EDITOR
    if (TestStep > 0 && TestStep <= UE_ARRAY_COUNT(Steps) && CapturedStep != TestStep &&
        FParse::Param(FCommandLine::Get(), TEXT("TTDChaosFrames")))
    {
        if (FScreenshotRequest::IsScreenshotRequested()) return;
        CapturedStep = TestStep;
        const FString File = FString::Printf(TEXT("Chaos26/Rig-%u-%02d-%s.png"),
            FPlatformProcess::GetCurrentProcessId(), TestStep, *Active.ToString());
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectSavedDir(),File),
            true, false, false, FIntRect(), true);
        // Keep the meteor alive through its first impact after the in-flight frame.
        TestAt = Now + (Active == TEXT("Z09") ? 1.15 : 0.25);
        return;
    }
#endif
    if (TestStep && TestStep <= UE_ARRAY_COUNT(Steps))
    {
        const auto& Out = Move->PhysicsVehicleOutput();
        if (Out && Out->Wheels.Num() == 2)
        {
            UE_LOG(LogTTDChaos, Display, TEXT("WHEELS %s shape=%d display=%d radii=%.2f/%.2f contact=%d/%d speed=%.1f"),
                *Active.ToString(), State.Shape.Code, BikeDisplay.IsValid(), Out->Wheels[0].WheelRadius, Out->Wheels[1].WheelRadius,
                Move->GetWheelState(0).bInContact, Move->GetWheelState(1).bInContact, Move->GetForwardSpeed());
        }
    }
    UE_LOG(LogTTDChaos, Display, TEXT("SMOKE step=%d active=%s drive=%d view=%d fog=%d lamp=%d umbrella=%d rocks=%d hud=%d"),
        TestStep, *Active.ToString(), (int)Move->ChaosDrive, View.IsValid(), Fog.IsValid(), Lamp.IsValid(),
        Umbrella.IsValid(), Meteors.Num(), HUD.IsValid());
    if (TestStep < UE_ARRAY_COUNT(Steps))
    {
        if (TestStep > 0 && Steps[TestStep-1] == TEXT("Z09") && Meteors.IsEmpty())
            UE_LOG(LogTTDChaos, Error, TEXT("SMOKE no meteor spawned"));
        const FName Id = Steps[TestStep++];
#if !UE_BUILD_SHIPPING
        if (FParse::Param(FCommandLine::Get(), TEXT("TTDChaosPanel")))
        {
            auto* Practice = GetWorld()->GetSubsystem<UPracticeWorld>();
            if (Practice && !Practice->Menu) Practice->Toggle();
            const FName Tag(*(FString(TEXT("Chaos.")) + Id.ToString()));
            const bool bClicked = Practice && Practice->Menu && ClickPracticeButton(Practice->Menu.ToSharedRef(), Tag);
            const bool bManual = State.Phase == uint8(ETTDPhase::Manual);
            const bool bCorrect = Id.IsNone() ? !bManual :
                bManual && (Id == TEXT("Stop") ? Active.IsNone() : Active == Id);
            if (!bClicked || !bCorrect || (Id == TEXT("T01") &&
                (!Swapped.IsEmpty() || Move->ChaosDrive != UHybridBikeMovementComponent::EChaosDrive::SwappedAxes)))
            {
                UE_LOG(LogTTDChaos, Error, TEXT("F10 failed %s clicked=%d active=%s"), *Id.ToString(), bClicked, *Active.ToString());
            }
            else
            {
                UE_LOG(LogTTDChaos, Display, TEXT("F10 PASS %s"), *Id.ToString());
            }
            if (Id == TEXT("Stop") && (Move->ChaosDrive != UHybridBikeMovementComponent::EChaosDrive::Normal ||
                View.IsValid() || Fog.IsValid() || Lamp.IsValid() || Umbrella.IsValid() || Meteors.Num() || EventDisplay || Cue.Serial))
                UE_LOG(LogTTDChaos, Error, TEXT("F10 cleanup failed"));
            if (Id.IsNone())
            {
                if (Practice) Practice->Close();
                UE_LOG(LogTTDChaos, Display, TEXT("F10 complete solo=%d"), IsSolo());
                TestAt = MAX_dbl;
                FPlatformMisc::RequestExit(false);
                return;
            }
        }
        else
#endif
            DebugEffect(Id);
        TestAt = Now + (Active == TEXT("Z09") ? 2.53 : (HasEvent() ? 1.15 : 0.7));
#if WITH_EDITOR
        if (FParse::Param(FCommandLine::Get(),TEXT("TTDChaosBadgeTest")) &&
            (Id==TEXT("T06") || Id==TEXT("T09") || Id==TEXT("T12") || Id==TEXT("E02")))
            TestAt = Now+3.1;
#endif
        return;
    }
    switch (TestStep++ - UE_ARRAY_COUNT(Steps))
    {
    case 0:
        TestJump(TEXT("checkpoint_4"));
        TestAt = Now + 5.8;
        return;
    case 1:
        if (Run.Phase != ETTDPhase::Zone || LastKey != TEXT("checkpoint_4"))
            UE_LOG(LogTTDChaos, Error, TEXT("SMOKE entry failed. Key=%s"), *LastKey.ToString());
        TestJump(TEXT("checkpoint_7"));
        TestAt = Now + 1;
        return;
    case 2:
        if (Run.Phase != ETTDPhase::Free || LastKey != TEXT("checkpoint_7"))
            UE_LOG(LogTTDChaos, Error, TEXT("SMOKE exit failed. Key=%s"), *LastKey.ToString());
        if (UFunction* Fn = Restart->FindFunction(TEXT("RespawnEvent")); Fn && Fn->NumParms == 0)
            Restart->ProcessEvent(Fn, nullptr);
        TestAt = Now + 1;
        return;
    default:
        if (Run.Phase != ETTDPhase::Temporary)
            UE_LOG(LogTTDChaos, Error, TEXT("SMOKE restart failed"));
    }
    UE_LOG(LogTTDChaos, Display, TEXT("SMOKE complete. Physics=%d wheels=%d"), Move->IsPhysicsStateCreated(), Move->GetNumWheels());
    TestAt = MAX_dbl;
    FPlatformMisc::RequestExit(false);
}
#endif
