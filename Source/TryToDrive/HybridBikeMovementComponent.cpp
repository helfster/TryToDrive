#include "HybridBikeMovementComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarHybridWheels(TEXT("ttd.HybridWheels"), 1,
                                                    TEXT("Enable hybrid wheel suspension trace handling."),
                                                    ECVF_Default);

namespace HybridBike
{
static bool NeedsTreadTest(UWorld *World, const FHitResult &Hit, const FVector &Right, float Radius,
                           const FCollisionQueryParams &Params, const FCollisionResponseParams &Response)
{
    // Only care about blocking hits on a meaningful-radius sphere.
    if (!Hit.bBlockingHit || Radius <= 2.f)
        return false;

    const FVector N = Hit.Normal.GetSafeNormal();

    // Upright, flat ground: no edge handling needed.
    if (N.Z > 0.9999f)
        return false;

    // Lateral offset of contact normal relative to bike right axis.
    const float lateral = FVector::DotProduct(N, Right);

    // Near-zero lateral component: contact is effectively inline, keep as tread.
    if (FMath::Abs(lateral) * Radius <= 2.0f)
        return false;

    // Steep normals are certainly edges/curbs, not tread.
    if (N.Z < 0.45f)
        return true;

    // Reconstruct approximate contact point on the sphere surface.
    const float pen = Hit.bStartPenetrating ? Hit.PenetrationDepth : 0.f;
    const FVector C = Hit.Location - N * (Radius - pen);

    // Shift tangent point toward the wheel center along right axis to sample
    // a point expected to lie on the same supporting plane if it's real bank.
    const FVector tangent = (Right - N * lateral).GetSafeNormal();
    if (tangent.IsNearlyZero())
        return true; // Degenerate geometry, treat as edge.

    const FVector P = C + tangent * FMath::Sign(lateral) * 4.f;

    // Short vertical probe to verify a consistent supporting plane exists at P.
    FHitResult Plane;
    const bool bHit =
        World->LineTraceSingleByChannel(Plane, P + N * 1.0f, P - N * 1.0f, ECC_WorldDynamic, Params, Response);

    // Keep banked (return false) only if probe hit matches the original normal
    // and the sampled point sits on that plane.
    if (bHit && !Plane.bStartPenetrating && FVector::DotProduct(Plane.ImpactNormal, N) > 0.999f &&
        FVector::Dist(Plane.ImpactPoint, P) < 0.1f)
        return false;

    return true;
}

static void Refine(UWorld *World, FHitResult &Hit, FVector Start, FVector End, FVector Right, float Radius,
                   const FCollisionQueryParams &Params, const FCollisionResponseParams &Response)
{
    constexpr float TreadRadius = 2.f;
    if (!NeedsTreadTest(World, Hit, Right, Radius, Params, Response))
        return;
    const FVector Up = (Start - End).GetSafeNormal();
    const FVector Forward = FVector::CrossProduct(Right, Up).GetSafeNormal();
    if (Forward.IsNearlyZero())
        return;
    FHitResult Best(1.f);
    for (int32 i = -10; i <= 10; ++i)
    {
        const float Angle = FMath::DegreesToRadians(float(i) * 7.5f);
        const FVector Offset = (Radius - TreadRadius) * (Forward * FMath::Sin(Angle) - Up * FMath::Cos(Angle));
        FHitResult Sample;
        World->SweepSingleByChannel(Sample, Start + Offset, End + Offset, FQuat::Identity, ECC_WorldDynamic,
                                    FCollisionShape::MakeSphere(TreadRadius), Params, Response);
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
            if (!Hit.bBlockingHit || WheelTraceParams[i].SweepShape != ESweepShape::Spherecast)
                continue;
            const auto &Trace = SuspensionTrace[i];
            const FVector Up = (Trace.Start - Trace.End).GetSafeNormal();
            const float Radius = PVehicle->Wheels[i].GetEffectiveRadius();
            const FVector Right =
                VehicleState.VehicleRightAxis.RotateAngleAxis(PVehicle->Wheels[i].GetSteeringAngle(), Up);
            if (Hit.Normal.Z > 0.9999f || FMath::Abs(FVector::DotProduct(Hit.Normal, Right)) * Radius <= 2.f)
                continue;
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
