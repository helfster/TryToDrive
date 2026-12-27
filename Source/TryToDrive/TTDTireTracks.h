#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TTDTireTracks.generated.h"

// Local presentation only. The vehicle and its replicated movement stay authoritative.
UCLASS()
class UTTDTireTracks : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void OnWorldBeginPlay(UWorld& World) override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickable() const override { return Runtime.IsValid() && !IsTemplate(); }
    virtual TStatId GetStatId() const override;
    virtual void Deinitialize() override;
private:
    TSharedPtr<struct FTTDTrackRuntime> Runtime;
};
