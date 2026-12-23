#include "TTDDiagnostics.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Engine/World.h"
#include "Components/PrimitiveComponent.h"

void UTTDDiagnostics::BindBike()
{
    if (!W() || !bEnabled)
        return;
    if (Bike.IsValid())
        return;
    for (TActorIterator<APawn> It(W()); It; ++It)
    {
        if (It->GetName().Contains(TEXT("player_bike")))
        {
            Bike = *It;
            Event(TEXT("bike_bound"), It->GetClass()->GetName());
            break;
        }
    }
    if (!Bike.IsValid())
        return;
    if (APawn *P = Cast<APawn>(Bike.Get()))
    {
        P->OnActorHit.AddUniqueDynamic(this, &UTTDDiagnostics::OnBikeHitProbe);
        P->OnActorBeginOverlap.AddUniqueDynamic(this, &UTTDDiagnostics::OnBikeOverlapProbe);
    }
}

void UTTDDiagnostics::SampleBike(float Dt)
{
    if (!bEnabled || !Bike.IsValid())
        return;
    const double T = Now();
    if (T - LastSample < 0.2)
        return;
    LastSample = T;
    APawn *P = Cast<APawn>(Bike.Get());
    if (!P)
        return;
    const FVector Loc = P->GetActorLocation();
    const FRotator Rot = P->GetActorRotation();
    float Speed = P->GetVelocity().Size();
    float Throttle = 0.f, Susp0 = -1.f, Susp1 = -1.f, Cont0 = -1.f, Cont1 = -1.f;
    if (UChaosWheeledVehicleMovementComponent *M = P->FindComponentByClass<UChaosWheeledVehicleMovementComponent>())
    {
        Throttle = M->GetThrottleInput();
        if (M->GetNumWheels() >= 2)
        {
            const FWheelStatus &S0 = M->GetWheelState(0);
            const FWheelStatus &S1 = M->GetWheelState(1);
            Cont0 = S0.bInContact ? 1.f : 0.f;
            Susp0 = S0.NormalizedSuspensionLength;
            Cont1 = S1.bInContact ? 1.f : 0.f;
            Susp1 = S1.NormalizedSuspensionLength;
        }
    }
    Row(TEXT("bike"), TEXT("pose"),
        FString::Printf(TEXT("%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f"), Loc.X, Loc.Y, Loc.Z,
                        Rot.Pitch, Rot.Yaw, Rot.Roll, Speed, Cont0, Susp0, Cont1, Susp1, Throttle));
}

void UTTDDiagnostics::OnBikeHitProbe(AActor *Self, AActor *Other, FVector Normal, const FHitResult &Hit)
{
    const double T = Now();
    if (T - LastHitLog < 0.25)
        return;
    LastHitLog = T;
    const FString Cls = Other ? Other->GetClass()->GetName() : FString(TEXT("None"));
    Row(TEXT("bike"), TEXT("hit"),
        FString::Printf(TEXT("%.2f,%.2f,%.2f,%.2f"), Hit.ImpactPoint.X, Hit.ImpactPoint.Y, Hit.ImpactPoint.Z,
                        Normal.Size()));
    Event(TEXT("hit"), Cls);
}

void UTTDDiagnostics::OnBikeOverlapProbe(AActor *Self, AActor *Other)
{
    const double T = Now();
    if (T - LastBikeLookup < 0.25)
        return;
    LastBikeLookup = T;
    Event(TEXT("overlap"), Other ? Other->GetClass()->GetName() : FString(TEXT("None")));
}
