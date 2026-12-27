#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TTDSaveMatrix.generated.h"

// Disabled unless explicitly requested by an offline editor test.
UCLASS()
class UTTDSaveMatrix : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
#if WITH_EDITOR
    virtual void OnWorldBeginPlay(UWorld& World) override;
#endif
};
