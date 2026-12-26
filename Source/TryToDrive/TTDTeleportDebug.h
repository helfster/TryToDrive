#pragma once

#include "CoreMinimal.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Subsystems/WorldSubsystem.h"
#include "TTDTeleportDebug.generated.h"

#ifndef TT_ENABLE_PRACTICE
#if defined(UE_BUILD_SHIPPING) && UE_BUILD_SHIPPING
#define TT_ENABLE_PRACTICE 0
#else
#define TT_ENABLE_PRACTICE 1
#endif
#endif

class AActor;
class APlayerController;
class APracticeLink;
class FSubsystemCollectionBase;
class IInputProcessor;
class SWidget;
class UObject;
class UWorld;

UCLASS()
class UPracticeWorld : public UWorldSubsystem
{
    GENERATED_BODY()

  public:
    virtual void Initialize(FSubsystemCollectionBase &) override;
    virtual void Deinitialize() override;
    virtual void OnWorldBeginPlay(UWorld &) override;
    void Capture(AActor *);
    void Toggle();
    void Close();
    void Jump(TWeakObjectPtr<AActor> Point, bool bStart);
    void Commit();
    void Attempt();
    void Apply(const FTransform &Dest);

    FName PendingKey = NAME_None;
    TWeakObjectPtr<AActor> Bike;
    FTransform Start;
    TSharedPtr<SWidget> Menu;
    TSharedPtr<IInputProcessor> Keys;
    FDelegateHandle SpawnHandle;
    TMap<TWeakObjectPtr<APlayerController>, TWeakObjectPtr<APracticeLink>> Links;
    FTransform Pending;
    int32 Serial = 0;
    double Deadline = 0;
    FTimerHandle AckTimer;
};

UCLASS(Transient, NotBlueprintable)
class APracticeLink : public AActor
{
    GENERATED_BODY()

  public:
    APracticeLink();
    int32 Ack = 0;

    UFUNCTION(Client, Reliable)
    void Arm(int32 Id);

    UFUNCTION(Server, Reliable)
    void Ready(int32 Id);

    UFUNCTION(Client, Reliable)
    void MovePractice(FTransform Dest, FName Key);
};
