#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TTDSound.generated.h"

class UAudioComponent;
class USoundBase;
class USoundClass;

// Each local world hears its own UI and the replicated Chaos state. No sound RPCs.
UCLASS()
class UTTDSound : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    static UTTDSound* Get(UWorld* World);
    static void Menu(UWorld* World, FName Cue);
    void Prepare(bool bMenuOnly);
    void BeginEffect(FName Id);
    void EndEffect(bool bNotify);
    void React(int32 Stage, float Since, float Remaining);
    void Impact();
    bool HasGameplayVoice() const;

private:
    void Play(FName Cue, bool bUI = false, double Interval = 0.075);
    UPROPERTY(Transient)
    TMap<FName,TObjectPtr<USoundBase>> Samples;
    UPROPERTY(Transient)
    TObjectPtr<USoundClass> EffectsBus;
    TMap<FName,double> LastPlay;
    TArray<TWeakObjectPtr<UAudioComponent>> Voices;
    FName Current;
    int32 RubberIndex = 0;
    int32 Previous = -1;
    float PreviousSince = -1.f;
    bool bDanger = false;
};
