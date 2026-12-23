#include "TTDDiagnostics.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "HAL/PlatformTime.h"

void UTTDDiagnostics::Frame(float Dt)
{
    if (!bEnabled)
        return;

    const double realNow = FPlatformTime::Seconds();
    if (sLastReal <= 0.0)
    {
        sLastReal = realNow;
        sLastRow = realNow;

        return;
    }

    const double realGap = realNow - sLastReal;
    sLastReal = realNow;

    const float frameMs = static_cast<float>(realGap * 1000.0);
    if (frameMs > sMaxFrameMs)
        sMaxFrameMs = frameMs;
    sAccumReal += realGap;
    sAccumFrames += 1.0;

    if (realGap > 0.100)
    {
        if (realNow - sHitchWindow >= 1.0)
        {
            ++sHitchCount;
            sHitchWindow = realNow;
            Event(TEXT("hitch"), FString::Printf(TEXT("%.1f"), frameMs));
        }
    }

    if (realNow - sLastRow >= 1.0)
    {
        const double span = realNow - sLastRow;
        Fps = static_cast<float>(sAccumFrames / (span > 0.0 ? span : 1.0));
        const float avgMs = static_cast<float>((sAccumReal / (sAccumFrames > 0.0 ? sAccumFrames : 1.0)) * 1000.0);
        Row(TEXT("frame"), TEXT("timing"),
            FString::Printf(TEXT("%.2f,%.2f,%.2f,%d,0,0,0,0,0,0,0,0"), Fps, avgMs, sMaxFrameMs, sHitchCount));

        sMaxFrameMs = 0.0f;
        sHitchCount = 0;
        sAccumReal = 0.0;
        sAccumFrames = 0.0;
        sLastRow = realNow;
    }
}
#include "Physics/Experimental/PhysScene_Chaos.h"
void UTTDDiagnostics::StartPhysics()
{
    FWorldDelegates::OnWorldPreActorTick.AddWeakLambda(this, [this](UWorld *World, ELevelTick, float) {
        if (!World || World != GetWorld() || PhysWorld.Get() == World)
            return;

        if (FPhysScene_Chaos *S = static_cast<FPhysScene_Chaos *>(World->GetPhysicsScene()))
        {
            PhysWorld = World;
            S->OnPhysScenePreTick.AddWeakLambda(
                this, [this](FPhysScene_Chaos *, float) { PhysicsStart = FPlatformTime::Seconds(); });
        }
    });

    FWorldDelegates::OnWorldPostActorTick.AddWeakLambda(this, [this](UWorld *World, ELevelTick, float) {
        if (!World || World != GetWorld() || PhysWorld.Get() != World || PhysicsStart <= 0.0)
            return;

        const double DeltaMs = (FPlatformTime::Seconds() - PhysicsStart) * 1000.0;
        PhysicsStart = 0.0;

        PhysSum += DeltaMs;
        PhysMax = FMath::Max(PhysMax, DeltaMs);
        ++PhysCount;

        const double Now = FPlatformTime::Seconds();
        if (PhysWindow <= 0.0)
            PhysWindow = Now;

        if (Now - PhysWindow >= 1.0)
        {
            const double Avg = PhysCount > 0 ? PhysSum / PhysCount : 0.0;
            Row(TEXT("physics"), TEXT("window"), FString::Printf(TEXT("%.3f,%.3f,%d"), Avg, PhysMax, PhysCount));
            PhysSum = 0.0;
            PhysMax = 0.0;
            PhysCount = 0;
            PhysWindow = Now;
        }
    });
}

void UTTDDiagnostics::StopPhysics()
{
    FWorldDelegates::OnWorldPreActorTick.RemoveAll(this);
    FWorldDelegates::OnWorldPostActorTick.RemoveAll(this);

    if (FPhysScene_Chaos *S = static_cast<FPhysScene_Chaos *>(PhysWorld.Get() ? PhysWorld->GetPhysicsScene() : nullptr))
    {
        S->OnPhysScenePreTick.RemoveAll(this);
    }

    PhysWorld.Reset();
    PhysicsStart = 0.0;
    PhysSum = 0.0;
    PhysMax = 0.0;
    PhysCount = 0;
    PhysWindow = 0.0;
}
