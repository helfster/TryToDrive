#include "HybridBikeMovementComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarHybridWheels(TEXT("ttd.HybridWheels"), 1,
                                                    TEXT("Enable hybrid wheel suspension trace handling."),
                                                    ECVF_Default);

namespace HybridBike
{
static void Refine(UWorld *World, FHitResult &Hit, FVector Start, FVector End, FVector Right, float Radius,
                   const FCollisionQueryParams &Params, const FCollisionResponseParams &Response)
{
    if (!Hit.bBlockingHit || FMath::Abs(FVector::DotProduct(Hit.ImpactNormal, Right)) <= 0.78f ||
        FMath::Abs(Hit.ImpactNormal.Z) >= 0.45f || Radius <= 5.f)
    {
        return;
    }

    const FVector Up = (Start - End).GetSafeNormal();
    const FVector Forward = FVector::CrossProduct(Right, Up).GetSafeNormal();
    if (Forward.IsNearlyZero())
    {
        return;
    }

    FHitResult Best(1.f);
    for (int32 i = -4; i <= 4; ++i)
    {
        const float Angle = FMath::DegreesToRadians(static_cast<float>(i) * 15.f);
        // Sample arc offsets keep support on banked tracks while scanning around the wheel hub.
        const FVector Offset = (Radius - 5.f) * (Forward * FMath::Sin(Angle) - Up * FMath::Cos(Angle));

        FHitResult Sample;
        World->SweepSingleByChannel(Sample, Start + Offset, End + Offset, FQuat::Identity, ECC_WorldDynamic,
                                    FCollisionShape::MakeSphere(5.f), Params, Response);

        if (!Sample.bBlockingHit || (FMath::Abs(FVector::DotProduct(Sample.ImpactNormal, Right)) > 0.78f &&
                                     FMath::Abs(Sample.ImpactNormal.Z) < 0.45f))
        {
            continue;
        }

        if (!Best.bBlockingHit || Sample.Time < Best.Time)
        {
            Best = Sample;
            // Location is the sphere center; subtract offset to reference the wheel hub.
            Best.Location -= Offset;
            Best.TraceStart = Start;
            Best.TraceEnd = End;
        }
    }

    Hit = Best;
}
} // namespace HybridBike

class FHybridBikeSimulation final : public UChaosWheeledVehicleSimulation
{
  public:
    virtual void PerformSuspensionTraces(const TArray<Chaos::FSuspensionTrace> &SuspensionTrace,
                                         FCollisionQueryParams &TraceParams,
                                         FCollisionResponseContainer &CollisionResponse,
                                         TArray<FWheelTraceParams> &WheelTraceParams) override
    {
        UChaosWheeledVehicleSimulation::PerformSuspensionTraces(SuspensionTrace, TraceParams, CollisionResponse,
                                                                WheelTraceParams);
        if (!World || !PVehicle || !CVarHybridWheels.GetValueOnAnyThread())
            return;
        for (int32 i = 0; i < SuspensionTrace.Num(); ++i)
        {
            FHitResult &Hit = WheelState.TraceResult[i];
            if (!Hit.bBlockingHit || FMath::Abs(Hit.ImpactNormal.Z) >= 0.45f ||
                WheelTraceParams[i].SweepShape != ESweepShape::Spherecast)
                continue;
            const auto &Trace = SuspensionTrace[i];
            const FVector Up = (Trace.Start - Trace.End).GetSafeNormal();
            const float Radius = PVehicle->Wheels[i].GetEffectiveRadius();
            const FVector Right =
                VehicleState.VehicleRightAxis.RotateAngleAxis(PVehicle->Wheels[i].GetSteeringAngle(), Up);
            FCollisionQueryParams LocalParams = TraceParams;
            LocalParams.bTraceComplex = WheelTraceParams[i].SweepType == ESweepType::ComplexSweep;
            HybridBike::Refine(World, Hit, Trace.Start + Up * Radius, Trace.End, Right, Radius, LocalParams,
                               FCollisionResponseParams(CollisionResponse));
        }
    }
};

TUniquePtr<Chaos::FSimpleWheeledVehicle> UHybridBikeMovementComponent::CreatePhysicsVehicle()
{
    VehicleSimulationPT = MakeUnique<FHybridBikeSimulation>();
    return UChaosVehicleMovementComponent::CreatePhysicsVehicle();
}
