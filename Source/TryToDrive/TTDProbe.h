// TTDProbe.h
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TTDProbe.generated.h"
UCLASS(NotBlueprintable, Transient)
class ATTDProbe : public AActor
{
    GENERATED_BODY()
  public:
    ATTDProbe();
    UPROPERTY(ReplicatedUsing = OnRep_Match) FString Match;

    UFUNCTION() void OnRep_Match();
    UFUNCTION(NetMulticast, Unreliable)
    void Snapshot(FVector_NetQuantize10 Location, FRotator Rotation, float InServerTime);
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &Out) const override;
};
