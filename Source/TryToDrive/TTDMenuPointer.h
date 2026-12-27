#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TTDMenuPointer.generated.h"

class FTTDMenuInput;

UCLASS()
class UTTDMenuPointer : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
private:
    TSharedPtr<FTTDMenuInput> Processor;
};
