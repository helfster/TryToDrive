#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "Engine/DeveloperSettings.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "TTDChaosRules.h"
#include "TTDBikeShape.h"
#include "TTDChaosMode.generated.h"

class UHybridBikeMovementComponent;
class UUserWidget;
class USpotLightComponent;
class UExponentialHeightFogComponent;
class APlayerState;
class SWidget;
class FReply;

USTRUCT()
struct FTTDChaosZone
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category="Zone")
    FName Id;

    // Presence in the list means inside. All other checkpoint keys are outside.
    UPROPERTY(EditAnywhere, Category="Zone")
    TArray<FName> Checkpoints;

    UPROPERTY(EditAnywhere, Category="Allowed", meta=(DisplayName="Z01 - Big front wheel"))
    bool bBigFront = false;

    UPROPERTY(EditAnywhere, Category="Allowed", meta=(DisplayName="Z01 - Allow in singleplayer", EditCondition="bBigFront"))
    bool bBigFrontSingleplayer = true;

    UPROPERTY(EditAnywhere, Category="Allowed", meta=(DisplayName="Z02 - Big rear wheel"))
    bool bBigRear = false;

    UPROPERTY(EditAnywhere, Category="Allowed", meta=(DisplayName="Z02 - Allow in singleplayer", EditCondition="bBigRear"))
    bool bBigRearSingleplayer = true;

    UPROPERTY(EditAnywhere, Category="Allowed", meta=(DisplayName="Z03 - Long bike"))
    bool bLongFrame = false;

    UPROPERTY(EditAnywhere, Category="Allowed", meta=(DisplayName="Z03 - Allow in singleplayer", EditCondition="bLongFrame"))
    bool bLongFrameSingleplayer = true;

    UPROPERTY(EditAnywhere, Category="Allowed", meta=(DisplayName="Z04 - Short bike"))
    bool bShortFrame = false;

    UPROPERTY(EditAnywhere, Category="Allowed", meta=(DisplayName="Z04 - Allow in singleplayer", EditCondition="bShortFrame"))
    bool bShortFrameSingleplayer = true;

    UPROPERTY(EditAnywhere, Category="Allowed", meta=(DisplayName="Z06 - Oval wheels"))
    bool bOval = false;

    UPROPERTY(EditAnywhere, Category="Allowed", meta=(DisplayName="Z06 - Allow in singleplayer", EditCondition="bOval"))
    bool bOvalSingleplayer = true;

    UPROPERTY(EditAnywhere, Category="Allowed", meta=(DisplayName="Z07 - Ball wheels"))
    bool bBalls = false;

    UPROPERTY(EditAnywhere, Category="Allowed", meta=(DisplayName="Z07 - Allow in singleplayer", EditCondition="bBalls"))
    bool bBallsSingleplayer = true;

    UPROPERTY(EditAnywhere, Category="Allowed", meta=(DisplayName="Z08 - Umbrella"))
    bool bUmbrella = true;

    UPROPERTY(EditAnywhere, Category="Allowed", meta=(DisplayName="Z08 - Allow in singleplayer", EditCondition="bUmbrella"))
    bool bUmbrellaSingleplayer = true;

    UPROPERTY(EditAnywhere, Category="Allowed", meta=(DisplayName="Z09 - Meteor shower"))
    bool bMeteors = true;

    UPROPERTY(EditAnywhere, Category="Allowed", meta=(DisplayName="Z09 - Allow in singleplayer", EditCondition="bMeteors"))
    bool bMeteorsSingleplayer = true;

    UPROPERTY(EditAnywhere, Category="Events", meta=(DisplayName="E01 - UFO"))
    bool bSaucer = true;

    UPROPERTY(EditAnywhere, Category="Events", meta=(DisplayName="E01 - Allow in singleplayer", EditCondition="bSaucer"))
    bool bSaucerSingleplayer = true;

    UPROPERTY(EditAnywhere, Category="Events", meta=(DisplayName="E02 - Fish delivery"))
    bool bAquarium = true;

    UPROPERTY(EditAnywhere, Category="Events", meta=(DisplayName="E02 - Allow in singleplayer", EditCondition="bAquarium"))
    bool bAquariumSingleplayer = true;

    UPROPERTY(EditAnywhere, Category="Events", meta=(DisplayName="E03 - Soap bubble"))
    bool bBubble = true;

    UPROPERTY(EditAnywhere, Category="Events", meta=(DisplayName="E03 - Allow in singleplayer", EditCondition="bBubble"))
    bool bBubbleSingleplayer = true;

    UPROPERTY(EditAnywhere, Category="Events", meta=(DisplayName="E04 - Rising lava"))
    bool bLava = true;

    UPROPERTY(EditAnywhere, Category="Events", meta=(DisplayName="E04 - Allow in singleplayer", EditCondition="bLava"))
    bool bLavaSingleplayer = true;

    UPROPERTY(EditAnywhere, Category="Events", meta=(DisplayName="E04 - Rise speed (cm/s)", EditCondition="bLava", ClampMin="5", ClampMax="60"))
    float LavaSpeed = 16.f;

    TArray<FName> Allowed(bool bSolo) const;
};

// A pair of independently adjustable planes in a single Outliner item.
// Geometry is queried on the server and never blocks the bike or adds gameplay overlap events.
UCLASS(meta=(DisplayName="Chaos Mode Zone"))
class ATTDChaosTrigger : public AActor
{
    GENERATED_BODY()
public:
    ATTDChaosTrigger();

    UPROPERTY(VisibleAnywhere, Category="Chaos")
    TObjectPtr<class UBoxComponent> Entry;

    UPROPERTY(VisibleAnywhere, Category="Chaos")
    TObjectPtr<class UBoxComponent> Exit;

    UPROPERTY(EditAnywhere, Category="Chaos", meta=(ShowOnlyInnerProperties))
    FTTDChaosZone Zone;

    static bool Crosses(const UBoxComponent& Box, const FVector& From, const FVector& To);
};

UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Chaos Mode"))
class UTTDChaosSettings : public UDeveloperSettings
{
    GENERATED_BODY()
public:
    UPROPERTY(Config, EditAnywhere, Category="Zones", meta=(TitleProperty="Id"))
    TArray<FTTDChaosZone> Zones;

    UPROPERTY(Config, EditAnywhere, Category="Zones", meta=(ClampMin="600",ClampMax="900"))
    int32 MinimumSeconds = 600;

    UPROPERTY(Config, EditAnywhere, Category="Bike", meta=(DisplayName="Z01 - Front radius scale", ClampMin="1.1", ClampMax="1.85"))
    float FrontSize = 1.55f;

    UPROPERTY(Config, EditAnywhere, Category="Bike", meta=(DisplayName="Z02 - Rear radius scale", ClampMin="1.1", ClampMax="1.75"))
    float RearSize = 1.45f;

    UPROPERTY(Config, EditAnywhere, Category="Bike", meta=(DisplayName="Z03 - Wheelbase scale", ClampMin="1.1", ClampMax="1.65"))
    float LongSize = 1.36f;

    UPROPERTY(Config, EditAnywhere, Category="Bike", meta=(DisplayName="Z04 - Wheelbase scale", ClampMin="0.78", ClampMax="0.95"))
    float ShortSize = 0.82f;

    UPROPERTY(Config, EditAnywhere, Category="Bike", meta=(DisplayName="Z06 - Eccentricity factor", ClampMin="0.04", ClampMax="0.18"))
    float OvalSize = 0.11f;

    UPROPERTY(Config, EditAnywhere, Category="Bike", meta=(DisplayName="Z07 - Sphere radius scale", ClampMin="1", ClampMax="1.35"))
    float BallSize = 1.18f;

    UPROPERTY(Config, EditAnywhere, Category="Bike", meta=(DisplayName="Z07 - Lateral grip scale", ClampMin="0.1", ClampMax="0.85"))
    float BallGrip = 0.32f;

    UPROPERTY(Config, EditAnywhere, Category="Singleplayer | Temporary", meta=(DisplayName="T01 - Swap controls"))
    bool bSoloT01 = true;
    UPROPERTY(Config, EditAnywhere, Category="Singleplayer | Temporary", meta=(DisplayName="T02 - Quick response"))
    bool bSoloT02 = true;
    UPROPERTY(Config, EditAnywhere, Category="Singleplayer | Temporary", meta=(DisplayName="T04 - Reversed controls"))
    bool bSoloT04 = true;
    UPROPERTY(Config, EditAnywhere, Category="Singleplayer | Temporary", meta=(DisplayName="T05 - Cruise control"))
    bool bSoloT05 = true;
    UPROPERTY(Config, EditAnywhere, Category="Singleplayer | Temporary", meta=(DisplayName="T06 - First person"))
    bool bSoloT06 = true;
    UPROPERTY(Config, EditAnywhere, Category="Singleplayer | Temporary", meta=(DisplayName="T07 - Bird's-eye view"))
    bool bSoloT07 = true;
    UPROPERTY(Config, EditAnywhere, Category="Singleplayer | Temporary", meta=(DisplayName="T08 - Wide angle"))
    bool bSoloT08 = true;
    UPROPERTY(Config, EditAnywhere, Category="Singleplayer | Temporary", meta=(DisplayName="T09 - Selfie"))
    bool bSoloT09 = true;
    UPROPERTY(Config, EditAnywhere, Category="Singleplayer | Temporary", meta=(DisplayName="T10 - Fog"))
    bool bSoloT10 = true;
    UPROPERTY(Config, EditAnywhere, Category="Singleplayer | Temporary", meta=(DisplayName="T11 - Night ride"))
    bool bSoloT11 = true;
    UPROPERTY(Config, EditAnywhere, Category="Singleplayer | Temporary", meta=(DisplayName="T12 - Cardboard box"))
    bool bSoloT12 = true;

    TArray<FName> TemporaryPool(bool bSolo) const;
    FTTDBikeShape ShapeFor(FName Id) const;
    virtual FName GetCategoryName() const override { return TEXT("Game"); }
    const FTTDChaosZone* FindZone(FName Key) const;
    bool Validate(FString& Error) const;
    static bool ValidateZones(const TArray<FTTDChaosZone>& Items, FString& Error);
};

USTRUCT()
struct FTTDChaosSnapshot
{
    GENERATED_BODY()

    UPROPERTY()
    FName Effect;
    UPROPERTY()
    FTTDBikeShape Shape;
    UPROPERTY()
    FName Zone;
    UPROPERTY()
    double EndTime = 0;
    UPROPERTY()
    int32 Serial = 0;
    UPROPERTY()
    uint8 Phase = static_cast<uint8>(ETTDPhase::Free);
    UPROPERTY()
    bool bRestarting = false;
};

// Replicated separately so water loss and phase changes never rebuild the bike.
USTRUCT()
struct FTTDEventCue
{
    GENERATED_BODY()

    UPROPERTY()
    int32 Serial = 0;
    UPROPERTY()
    FVector_NetQuantize10 Mark = FVector::ZeroVector;
    UPROPERTY()
    float Since = 0;
    UPROPERTY()
    float Value = 0;
    UPROPERTY()
    uint8 Stage = 0;
    UPROPERTY()
    uint8 Level = 100;
};

// Each player owns one pose. Only compact, bounded angles travel upstream.
UCLASS(NotPlaceable, Transient)
class ATTDChaosStick : public AActor
{
    GENERATED_BODY()
public:
    ATTDChaosStick();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    virtual void Tick(float DeltaSeconds) override;
    UPROPERTY(Replicated)
    TObjectPtr<APawn> Bike;
    UPROPERTY(Replicated)
    uint8 Seat = 0;
    FVector Eye = FVector::ZeroVector;
    FVector Pivot = FVector::ZeroVector;
    bool bReady = false;
private:
    UPROPERTY(Replicated)
    uint16 Packed = 0;
    UFUNCTION(Server,Unreliable)
    void Aim(uint16 Angles);
    double NextSend = 0;
    bool bAimInitialized = false;
    float Yaw = 0, Pitch = 0;
    TWeakObjectPtr<class USkeletalMeshComponent> Rider;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UStaticMeshComponent>> Parts;
};

UCLASS()
class UTTDChaosView : public UCameraModifier
{
    GENERATED_BODY()
public:
    TWeakObjectPtr<AActor> Bike;
    FName Effect;
    UPROPERTY(Transient)
    TObjectPtr<class UMaterialInterface> Lens;
    TWeakObjectPtr<ATTDChaosStick> LocalStick;
    float LookYaw = 0.f;
    float LookPitch = -6.f;
    APlayerCameraManager* GetCameraOwner() const { return CameraOwner.Get(); }
    virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& POV) override;
};

UCLASS(NotPlaceable, Transient)
class ATTDChaosManager : public AActor
{
    GENERATED_BODY()
public:
    ATTDChaosManager();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
#if TT_ENABLE_PRACTICE
    bool CanDebugEffect(FName Id) const;
    void DebugEffect(FName Id);
    TSharedRef<SWidget> MakePracticePanel();
#endif

private:
    UPROPERTY(ReplicatedUsing=OnRep_State)
    FTTDChaosSnapshot State;

    UFUNCTION()
    void OnRep_State();
    UFUNCTION()
    void CheckpointOverlap(AActor* SelfActor, AActor* Other);

    bool BindBike();
    void StepServer(double Now);
    bool IsSolo() const;
    bool CanSwapRoles() const;
    void Publish();
    void SetEffect(FName Id, ETTDPhase Phase, double EndTime);
    void SyncEffect();
    void ClearEffect();
    void ApplyBikeShape();
    void UpdateBikeShape();
    void ClearBikeShape();
    void UpdateEffect(float DeltaSeconds);
    UPROPERTY(Replicated)
    FTTDEventCue Cue;

    TSharedPtr<struct FTTDEventDisplay> EventDisplay;
    void BeginEvent();
    void ClearEvent();
    void UpdateEvent(float DeltaSeconds);
    void DrawEvent(float DeltaSeconds);
    void RemoveEventDisplay();
    void EventFailure();
    FText EventStatus() const;
    float EventFraction() const;
    bool HasEvent() const;
    FVector EventVelocity = FVector::ZeroVector;
    FVector EventPosition = FVector::ZeroVector;
    FName EventCheckpoint;
    double EventCooldown = 0;
    float Water = 1.f;
    float LavaExposure = 0.f;
    float Wave = 0.f;
    float FallSpeed = 0.f;
    bool bEventAir = false;

    void UpdateRoles(bool bActive);
    void ClearMeteors();
    void SetupView();
    void CreateHUD();
    FText HudTitle() const;
    FText HudHelp() const;
    double ServerTime() const;

    FTTDChaosRun Run;
    void FindTriggers();
    void CheckGates(double Now);
    FName ZoneAt(FName Key) const;
    TArray<FTTDChaosZone> LiveZones;
    TArray<TWeakObjectPtr<ATTDChaosTrigger>> Triggers;
    TOptional<FVector> LastPos;
    FTTDRecentEffects TemporaryHistory;
    FTTDRecentEffects ZoneHistory;
    FRandomStream Random;
    FName LastKey;
    FName Crossing;
    bool bStarted = false;
    bool bUseZones = false;
    bool bWasGrounded = false;
    bool bGliding = false;
    bool bRestoredRun = false;
    double NextMeteor = 0;
    int32 AppliedSerial = 0;
    double RevealUntil = 0;
    FName Active;
    TWeakObjectPtr<APawn> Bike;
    TWeakObjectPtr<UActorComponent> Restart;
    TWeakObjectPtr<UHybridBikeMovementComponent> Move;
    TSharedPtr<struct FTTDBikeDisplay> BikeDisplay;
    TWeakObjectPtr<UTTDChaosView> View;
    TWeakObjectPtr<UStaticMeshComponent> Umbrella;
    TWeakObjectPtr<USpotLightComponent> Lamp;
    TWeakObjectPtr<class UDirectionalLightComponent> Moon;
    TArray<TWeakObjectPtr<USceneComponent>> DayLights;
    TWeakObjectPtr<class UExponentialHeightFogComponent> NightMist;
    TArray<TWeakObjectPtr<ATTDChaosStick>> Sticks;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Boxes;
    void SetupProps();
    void FollowProps();
    TWeakObjectPtr<UExponentialHeightFogComponent> Fog;
    float OldDensity = 0, OldFalloff = 0, OldStart = 0;
    TArray<TWeakObjectPtr<AActor>> Meteors;
    TArray<TWeakObjectPtr<APlayerState>> Swapped;
    TSharedPtr<SWidget> HUD;
#if TT_ENABLE_PRACTICE
    int32 TestStep = 0;
    int32 CapturedStep = -1;
    double TestAt = 0;
    void Smoke(double Now);
    void TestJump(FName Key);
#if WITH_EDITOR
    void CheckEvents(double Now);
    int32 LoggedCueSerial = 0;
    uint8 LoggedCueStage = 0;
    void DriveCheck(double Now);
    TOptional<FTransform> DriveStart;
    int32 DrivePhase = 0;
    double LaunchAt = 0, LaunchZ = 0, JumpHeight = 0;
    float StopSpeed = 0;
    bool bLifted = false;
    float DrivePeak = 0, DriveSteer = 0, DriveTilt = 0, DriveTime = 0, DriveGround = 0;
#endif
#endif
};

// A short-lived replicated obstacle. Server alone owns simulation and lifetime.
UCLASS(NotPlaceable, Transient)
class ATTDChaosMeteor : public AActor
{
    GENERATED_BODY()
public:
    ATTDChaosMeteor();
    UPROPERTY(Replicated)
    uint8 Radius = 41;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void NotifyHit(UPrimitiveComponent* Self, AActor* Other, UPrimitiveComponent* HitComp, bool bMoved,
        FVector Position, FVector Normal, FVector Impulse, const FHitResult& Hit) override;
    UFUNCTION(NetMulticast, Reliable)
    void Burst(FVector_NetQuantize Position);
    FVector Impact = FVector::ZeroVector;
    float Age = -1.f;
    TWeakObjectPtr<class UPointLightComponent> Fire;
    TWeakObjectPtr<UStaticMeshComponent> Core;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Sparks;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Target;
private:
    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> Rock;
};

UCLASS()
class UTTDChaosWorld : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void OnWorldBeginPlay(UWorld& World) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual bool IsTickable() const override { return bMenu && !IsTemplate(); }
private:
    bool bMenu = false;
    bool bPicked = false;
    TWeakObjectPtr<UUserWidget> Picker;
    UPROPERTY(Transient)
    TObjectPtr<UObject> NormalData;
    // The original picker owns the difficulty flow, map data and save selection.
    UPROPERTY(Transient)
    TArray<TObjectPtr<UUserWidget>> Cards;
    TSharedPtr<class FTTDMapKeys> MapKeys;
    TWeakObjectPtr<class UWidget> OriginalRow;
    int32 CardIndex = 0;
    bool ShowCards(UUserWidget* Current);
    FReply SelectCard(int32 Index);
    FReply ConfirmCard();
    friend class FTTDMapKeys;
    bool IsLocalCoop() const;
    void FilterLocalContinue(UObject* Menu);
    TWeakObjectPtr<UObject> FilteredMenu;
    float NextContinueCheck = 0;
    TSharedPtr<SWidget> Banner;
#if TT_ENABLE_PRACTICE
    int32 MenuTestStage = 0;
#if WITH_EDITOR
    float PickerShotAt = 0.f;
#endif
#endif
    FReply SelectOverworld(bool bChaos);
    FReply ConfirmOverworld();
    void RestoreSlot(bool bRefreshSave = true);
    void HideBanner();
};
