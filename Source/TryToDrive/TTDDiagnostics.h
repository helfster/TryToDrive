#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "TTDDiagnosticValues.h"
#include "TTDDiagnostics.generated.h"
UCLASS()
class TRYTODRIVE_API UTTDDiagnostics : public UGameInstanceSubsystem, public FTickableGameObject
{
    GENERATED_BODY()
  public:
    bool bEnabled = false;
    bool bPanel = false;
    FString Match;
    FString Role;
    FString Map;
    double LastFlush = 0;
    float Ping = -1;
    float Jitter = -1;
    float Loss = -1;
    float Fps = 0;
    float BikeError = -1;
    int32 Corrections = 0;
    double LastSample = 0;
    TWeakObjectPtr<AActor> Bike;
    TWeakObjectPtr<class UChaosWheeledVehicleMovementComponent> BikeMovement;
    UChaosWheeledVehicleMovementComponent *GetBikeMovement(AActor *Owner);
    TWeakObjectPtr<class ATTDProbe> Probe;

    UWorld *W() const
    {
        return GetWorld();
    }
    double Now() const
    {
        return FPlatformTime::Seconds();
    }

    virtual void Initialize(FSubsystemCollectionBase &Collection) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual bool IsTickable() const override;
    virtual TStatId GetStatId() const override;
    virtual UWorld *GetTickableGameObjectWorld() const override;

    void Event(const FString &Kind, const FString &Detail = FString());
    void Row(FStringView Kind, FStringView Key, std::initializer_list<double> Values);
    void SampleNet(float Dt);
    void SampleBike(float Dt);
    void SampleObstacles();
    void RefreshObstacles();
    TArray<TWeakObjectPtr<AActor>> Nearby;
    double NextStatic = 0;

    void TickInput();
    void ObserveWorld();

    void Session(bool bBind);
    void StartFiles();
    void FlushFiles();
    void BindBike();
    void CaptureInput();
    void Frame(float Dt);
    void HandleProbe();
    void TrackPose(float Dt);
    void ComparePose(FVector Location, FRotator Rotation, float ServerTime);
    void StartPhysics();
    void StopPhysics();
    void RemovePanel();
    FDelegateHandle CreateHandle;
    FDelegateHandle JoinHandle;
    FDelegateHandle DestroyHandle;
    FString CsvPath;
    FString JsonPath;
    FString CsvBuffer;
    FString JsonBuffer;
    int32 CsvUsed = 0;
    int32 JsonUsed = 0;
    FVector PrevPos = FVector::ZeroVector;
    FVector PrevVel = FVector::ZeroVector;
    double NextCorr = 0;
    bool bHasPrev = false;
    TWeakObjectPtr<UWorld> PrevWorld;
    TOptional<TTDDiagnostic::FWorldSample> LastState;
    UFUNCTION() void OnBikeHitProbe(AActor *Self, AActor *Other, FVector Normal, const FHitResult &Hit);
    UFUNCTION() void OnBikeOverlapProbe(AActor *Self, AActor *Other);
    double LastBikeLookup = 0;
    double LastHitLog = 0;

    TWeakObjectPtr<UGameViewportClient> PanelViewport;
    TSharedPtr<class STextBlock> Panel;
    double PanelTime = 0;
    TWeakObjectPtr<UNetConnection> NetConnPrev;
    TTDDiagnostic::FPacketSample PreviousPackets;
    double sLastReal = 0.0;
    double sLastRow = 0.0;
    double sAccumReal = 0.0;
    double sAccumFrames = 0.0;
    float sMaxFrameMs = 0.0f;
    double sHitchWindow = 0.0;
    int32 sHitchCount = 0;
    bool PrevW = false;
    bool bArmThrottle = false;
    double ArmT = 0;
    float BaseSpeed = 0;
    float PrevTh = -99, PrevBr = -99;
    TWeakObjectPtr<UWorld> PhysWorld;
    double PhysicsStart = 0.0;
    double PhysSum = 0.0;
    double PhysMax = 0.0;
    double PhysWindow = 0.0;
    int32 PhysCount = 0;
    double StartTime = 0, LastSnapshot = 0;
    TArray<double> JumpTimes;
};
