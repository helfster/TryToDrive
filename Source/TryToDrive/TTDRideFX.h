#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Subsystems/WorldSubsystem.h"
#include "TTDRideFX.generated.h"

class UHybridBikeMovementComponent;
class UAudioComponent;
class USoundBase;
class USoundClass;

// The single tandem owns the network events. The local world owns visuals and the mix,
// including in two-controller play. Never attach cosmetics to the replicated hierarchy.
UCLASS()
class UTTDRideFX : public UTickableWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual TStatId GetStatId() const override;
    virtual void Tick(float Dt) override;
    virtual void Deinitialize() override;
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override;
    void Burst(FName Cue, FVector P, float Power);
    void Signal(AActor* Source, FName Cue);
    void YieldAudio();
    bool JumpPrompt() const { return Clock < JumpUntil; }

private:
    friend struct FTTDRiderCollision;
    struct FBit
    {
        TWeakObjectPtr<UStaticMeshComponent> Mesh;
        FVector V, Size;
        float Age = 0, Life = 0, Gravity = 0, Spin = 0;
    };
    struct FAccent
    {
        FName Name;
        FVector P = FVector::ZeroVector;
        float Power = 0;
        int32 Rank = 0;
    };
    TWeakObjectPtr<AActor> Bike;
    TWeakObjectPtr<UHybridBikeMovementComponent> Move;
    TWeakObjectPtr<UActorComponent> Restart;
    TWeakObjectPtr<UAudioComponent> Voice;
    TArray<FBit> Bits;
    TMap<FName,float> Last;
    TSet<FName> Visited;
    TArray<TWeakObjectPtr<AActor>> Shots;
    TSet<TWeakObjectPtr<AActor>> Heard;
    FDelegateHandle SpawnHandle;
    UPROPERTY(Transient) TMap<FName,TObjectPtr<USoundBase>> Samples;
    UPROPERTY(Transient) TObjectPtr<USoundClass> Bus;
    UPROPERTY(Transient) TObjectPtr<UStaticMesh> Ball;
    UPROPERTY(Transient) TObjectPtr<UStaticMesh> Box;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> Glow;
    UPROPERTY(Transient) TObjectPtr<UClass> ShellClass;
    FVector Prev = FVector::ZeroVector;
    FVector Incoming = FVector::ZeroVector;
    FAccent Pending;
    FAccent Outgoing;
    float JumpUntil = 0;
    float Clock = 0, Seek = 0, Silence = 0, Air = 0, Ground = 0, SlipAt = 0, RushAt = 0;
    float QuietUntil = 0, VoiceUntil = 0, NextPass = 0, NextCheck = 0;
    int32 Rank = 0, VisualRank = 0, Epoch = -1, Ticket = -1;
    bool bArmed = false, bFinished = false, bInitial = true, bFast = false;
    FName Crossing;
    float CrossUntil = 0, FrameUntil = 0;
    void HookJump(bool bAdd);
    UFUNCTION() void JumpReady();
    UFUNCTION() void JumpFired();
    UFUNCTION() void FrameHit(AActor* Self, AActor* Other, FVector Impulse, const FHitResult& Hit);
    void ResetRide();
    void Bind(AActor* Pawn, UHybridBikeMovementComponent* Movement);
    void Unbind();
    void Prepare();
    void Sample(float Dt);
    void Watch();
    void Track(AActor* Actor);
    void Emit(FName Cue, FVector P, float Power = 1.f);
    void Hear(const FAccent& Event);
    void Animate(float Dt);
    void ProtectHazards();
    UStaticMeshComponent* DrawBit(FVector P, FVector V, FVector Size, FLinearColor Color,
        float Life, float Gravity, float Spin, bool Cube);
    void Paint(FName Cue, FVector P, float Power);
    UFUNCTION() void Cross(AActor* Self, AActor* Other);
#if WITH_EDITOR
    void Demo(float Dt);
    float DemoTime = 0;
    int32 DemoStep = 0;
    bool bSnap = false;
#endif
};

UCLASS()
class URideFXLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, Category="Bike|Feedback", meta=(DefaultToSelf="Source"))
    static void RideSignal(AActor* Source, FName Cue);
};
