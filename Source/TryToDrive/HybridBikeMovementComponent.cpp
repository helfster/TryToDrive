#include "HybridBikeMovementComponent.h"
#include "TTDChaosRules.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/Queue.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarHybridWheels(TEXT("ttd.HybridWheels"), 1,
                                                    TEXT("Enable hybrid wheel suspension trace handling."),
                                                    ECVF_Default);

namespace HybridBike
{
// The physics thread samples the same lower arc on every edge contact.
struct FTreadArc
{
    struct FSample { float Sin, Cos; };
    FSample Samples[21];

    FTreadArc()
    {
        for (int32 Index = -10; Index <= 10; ++Index)
        {
            const float Angle = FMath::DegreesToRadians(float(Index) * 7.5f);
            Samples[Index + 10] = {FMath::Sin(Angle), FMath::Cos(Angle)};
        }
    }
};
static const FTreadArc TreadArc;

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
    for (const auto& Direction : TreadArc.Samples)
    {
        const FVector Offset = (Radius - TreadRadius) * (Forward * Direction.Sin - Up * Direction.Cos);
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

// Sample the lower arc of the rotating tire. Start/end are the hub sweep, not the ground.
static void OvalTrace(UWorld* World, FHitResult& Hit, FVector Start, FVector End, FVector Right,
                      float Angle, const FCollisionQueryParams& Params,
                      const FCollisionResponseParams& Response)
{
    constexpr float Tread = 2.f;
    const FVector Up = (Start - End).GetSafeNormal();
    const FVector Forward = FVector::CrossProduct(Right, Up).GetSafeNormal();
    const float A = FTTDBikeShape::OvalX - Tread;
    const float B = FTTDBikeShape::OvalZ - Tread;
    float S, C;
    FMath::SinCos(&S, &C, Angle);
    const FVector Major = Forward * C + Up * S;
    const FVector Minor = Up * C - Forward * S;
    const float Bottom = FMath::Atan2(-B * C, -A * S);
    FHitResult Best(1.f);
    for (int32 I = -12; I <= 12; ++I)
    {
        const float Phi = Bottom + I * (PI / 24.f);
        const FVector Offset = Major * (A * FMath::Cos(Phi)) + Minor * (B * FMath::Sin(Phi));
        FHitResult Sample;
        if (!World->SweepSingleByChannel(Sample, Start + Offset, End + Offset, FQuat::Identity,
                ECC_WorldDynamic, FCollisionShape::MakeSphere(Tread), Params, Response)) continue;
        if (FMath::Abs(FVector::DotProduct(Sample.ImpactNormal, Right)) > 0.78f && FMath::Abs(Sample.ImpactNormal.Z) < 0.45f)
            continue;
        if (!Best.bBlockingHit || Sample.Time < Best.Time)
        {
            Best = Sample;
            Best.Location -= Offset;
            Best.TraceStart = Start;
            Best.TraceEnd = End;
        }
    }
    Hit = Best;
}
} // namespace HybridBike

struct FTTDBikeCommands
{
    TQueue<FTTDBikeShape, EQueueMode::Spsc> Pending;
    TAtomic<bool> bDoubleSpeed{false};
};

class FHybridBikeSimulation final : public UChaosWheeledVehicleSimulation
{
    TSharedRef<FTTDBikeCommands, ESPMode::ThreadSafe> Commands;
    FTTDBikeShape Shape;
    FVector StockMount[2] = {};
    FVector Delta[2] = {};
    float StockRadius[2] = {};

  public:
    explicit FHybridBikeSimulation(TSharedRef<FTTDBikeCommands, ESPMode::ThreadSafe> InCommands)
        : Commands(MoveTemp(InCommands)) {}

    virtual void UpdateState(float DeltaTime, const FChaosVehicleAsyncInput& Input,
                             Chaos::FRigidBodyHandle_Internal* Handle) override
    {
        if (PVehicle && PVehicle->Wheels.Num() == 2 && PVehicle->Suspension.Num() == 2)
        {
            FTTDBikeShape Next;
            if (Commands->Pending.Dequeue(Next))
            {
                while (Commands->Pending.Dequeue(Next)) {}
                if (!Shape.Code)
                {
                    for (int32 I = 0; I < 2; ++I)
                    {
                        StockMount[I] = PVehicle->Suspension[I].GetLocalRestingPosition();
                        StockRadius[I] = PVehicle->Wheels[I].GetEffectiveRadius();
                    }
                }
                Shape = Next;
                for (int32 I = 0; I < 2; ++I)
                {
                    Delta[I] = Shape.AxleDelta[I];
                    PVehicle->Suspension[I].SetLocalRestingPosition(StockMount[I] + Delta[I]);
                    PVehicle->Wheels[I].SetWheelRadius(Shape.Radius(I, StockRadius[I]));
                }
            }
            if (Shape.Code == 6)
            {
                for (int32 I = 0; I < 2; ++I)
                {
                    auto& Wheel = PVehicle->Wheels[I];
                    Wheel.SetWheelRadius(Shape.Radius(I, StockRadius[I], Wheel.GetAngularPosition()));
                }
            }
        }
        UChaosWheeledVehicleSimulation::UpdateState(DeltaTime, Input, Handle);
    }

    virtual void ProcessMechanicalSimulation(float DeltaTime) override
    {
        if (!Commands->bDoubleSpeed.Load() || !PVehicle || PVehicle->Engine.IsEmpty())
            return UChaosWheeledVehicleSimulation::ProcessMechanicalSimulation(DeltaTime);
        // Per-vehicle configuration, scoped to this physics step. The normalized
        // torque curve spans twice the wheel RPM without reducing launch torque.
        auto& Limit = PVehicle->GetEngine().AccessSetup().MaxRPM;
        TGuardValue<uint16> GearLimit(Limit, uint16(FMath::Min(65535, int32(Limit) * 2)));
        UChaosWheeledVehicleSimulation::ProcessMechanicalSimulation(DeltaTime);
    }

    virtual void ApplySuspensionForces(float DeltaTime, TArray<FWheelTraceParams>& Params) override
    {
        if (!Shape.Code || WheelState.TraceResult.Num() != 2 || Params.Num() != 2)
            return UChaosWheeledVehicleSimulation::ApplySuspensionForces(DeltaTime, Params);

        // Chaos constraint anchors stay at the original hardpoints. Express each contact
        // target in that frame just for the solver. Slip and friction use the real hit.
        FVector Saved[2];
        for (int32 I = 0; I < 2; ++I)
        {
            FHitResult& Hit = WheelState.TraceResult[I];
            Saved[I] = Hit.Location;
            if (Hit.bBlockingHit && Params[I].SweepShape == ESweepShape::Spherecast)
                Hit.Location -= VehicleState.VehicleWorldTransform.TransformVector(Delta[I]);
        }
        UChaosWheeledVehicleSimulation::ApplySuspensionForces(DeltaTime, Params);
        for (int32 I = 0; I < 2; ++I) WheelState.TraceResult[I].Location = Saved[I];
    }

    virtual void ApplyWheelFrictionForces(float DeltaTime) override
    {
        if (Shape.Code != 7 || !PVehicle || PVehicle->Wheels.Num() != 2)
            return UChaosWheeledVehicleSimulation::ApplyWheelFrictionForces(DeltaTime);

        // Both lateral models are per-wheel. Keep longitudinal drive, braking and F10 grip intact.
        auto& A = PVehicle->Wheels[0];
        auto& B = PVehicle->Wheels[1];
        TGuardValue<float> AC(A.CorneringStiffness, A.CorneringStiffness * Shape.Grip);
        TGuardValue<float> BC(B.CorneringStiffness, B.CorneringStiffness * Shape.Grip);
        TGuardValue<float> AG(A.LateralSlipGraphMultiplier, A.LateralSlipGraphMultiplier * Shape.Grip);
        TGuardValue<float> BG(B.LateralSlipGraphMultiplier, B.LateralSlipGraphMultiplier * Shape.Grip);
        UChaosWheeledVehicleSimulation::ApplyWheelFrictionForces(DeltaTime);
    }

    virtual void PerformSuspensionTraces(const TArray<Chaos::FSuspensionTrace> &InputTraces,
                                         FCollisionQueryParams &TraceParams,
                                         FCollisionResponseContainer &CollisionResponse,
                                         TArray<FWheelTraceParams> &WheelTraceParams) override
    {
        // UE extends the end by a full radius even for a sphere sweep. A
        // 74 cm wheel could still report grounded at the top of a 59 cm jump.
        // Keep the stock contact tolerance and the solver's original start.
        TArray<Chaos::FSuspensionTrace> Adjusted;
        if (PVehicle && Shape.Code && InputTraces.Num()==2 && PVehicle->Wheels.Num()==2)
        {
            for (int32 I=0; I<2; ++I)
            {
                const float Extra=PVehicle->Wheels[I].GetEffectiveRadius()-StockRadius[I];
                if (Extra<=0.f || WheelTraceParams[I].SweepShape!=ESweepShape::Spherecast) continue;
                if (Adjusted.IsEmpty()) Adjusted=InputTraces;
                auto& Sweep=Adjusted[I];
                Sweep.End+=(Sweep.Start-Sweep.End).GetSafeNormal()*Extra;
            }
        }
        const auto& SuspensionTrace=Adjusted.IsEmpty() ? InputTraces : Adjusted;
        UChaosWheeledVehicleSimulation::PerformSuspensionTraces(SuspensionTrace, TraceParams, CollisionResponse,
                                                                WheelTraceParams);
        if (!World || !PVehicle || Shape.Code == 7 || (!CVarHybridWheels.GetValueOnAnyThread() && Shape.Code != 6))
            return;
        for (int32 i = 0; i < SuspensionTrace.Num(); ++i)
        {
            FHitResult &Hit = WheelState.TraceResult[i];
            if ((!Hit.bBlockingHit && Shape.Code != 6) || WheelTraceParams[i].SweepShape != ESweepShape::Spherecast)
                continue;
            const auto &Trace = SuspensionTrace[i];
            const FVector Up = (Trace.Start - Trace.End).GetSafeNormal();
            const float Radius = PVehicle->Wheels[i].GetEffectiveRadius();
            const FVector Right =
                VehicleState.VehicleRightAxis.RotateAngleAxis(PVehicle->Wheels[i].GetSteeringAngle(), Up);
            if (Shape.Code == 6 && i < 2)
            {
                FCollisionQueryParams OvalParams = TraceParams;
                OvalParams.bTraceComplex = WheelTraceParams[i].SweepType == ESweepType::ComplexSweep;
                HybridBike::OvalTrace(World, Hit, Trace.Start + Up * Radius, Trace.End, Right,
                    -PVehicle->Wheels[i].GetAngularPosition(), OvalParams, FCollisionResponseParams(CollisionResponse));
                continue;
            }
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
    RiderCollision.Reset();
    ShapeCommands = MakeShared<FTTDBikeCommands, ESPMode::ThreadSafe>();
    if (Shape.Code) ShapeCommands->Pending.Enqueue(Shape);
    VehicleSimulationPT = MakeUnique<FHybridBikeSimulation>(ShapeCommands.ToSharedRef());
    return UChaosVehicleMovementComponent::CreatePhysicsVehicle();
}

void UHybridBikeMovementComponent::SetChaosShape(const FTTDBikeShape& Next)
{
    if (!Shape.Code && !Next.Code) return;
    RiderCollision.Reset();
    Shape = Next;
    if (ShapeCommands) ShapeCommands->Pending.Enqueue(Shape);
    if (UpdatedPrimitive) UpdatedPrimitive->WakeAllRigidBodies();
}

void UHybridBikeMovementComponent::UpdateState(float DeltaTime)
{
    if (ShapeCommands) ShapeCommands->bDoubleSpeed.Store(ChaosDrive == EChaosDrive::Sensitive);
    if (USkeletalMeshComponent* Body = Cast<USkeletalMeshComponent>(UpdatedPrimitive))
        RiderCollision.Step(*this, *Body, Shape, DeltaTime);

#if WITH_EDITOR && TT_ENABLE_PRACTICE
    TOptional<TGuardValue<float>> TurnSample, GasSample, BrakeSample;
    if (DriveSample.IsSet())
    {
        TurnSample.Emplace(RawSteeringInput, float(DriveSample->X));
        GasSample.Emplace(RawThrottleInput, float(DriveSample->Y));
        BrakeSample.Emplace(RawBrakeInput, float(DriveSample->Z));
    }
#endif
    // Transform only this simulation sample. Never feed an inverted value back
    // into the next sample, or overwrite held keys or practice tuning.
    bWaitingForForwardAfterLoad = TTDWaitForForward(bWaitingForForwardAfterLoad, RawThrottleInput);
    switch (ChaosDrive)
    {
    case EChaosDrive::SwappedAxes:
    {
        const auto Axes = FTTDChaosInput::SwapAxes(RawSteeringInput, RawThrottleInput, RawBrakeInput);
        TGuardValue<float> Turn(RawSteeringInput, Axes.Turn);
        TGuardValue<float> Gas(RawThrottleInput, Axes.Throttle);
        TGuardValue<float> Brake(RawBrakeInput, Axes.Brake);
        Super::UpdateState(DeltaTime);
        return;
    }
    case EChaosDrive::Sensitive:
    {
        TGuardValue<float> Steer(RawSteeringInput, TTDSharpAxis(RawSteeringInput));
        TGuardValue<float> Throttle(RawThrottleInput, TTDSharpAxis(RawThrottleInput));
        TGuardValue<float> Stop(RawBrakeInput, TTDSharpAxis(RawBrakeInput));
        TGuardValue<float> Gas(ThrottleInputRate.RiseRate, ThrottleInputRate.RiseRate * 9.6f);
        TGuardValue<float> Brake(BrakeInputRate.RiseRate, BrakeInputRate.RiseRate * 8.4f);
        TGuardValue<float> Turn(SteeringInputRate.RiseRate, SteeringInputRate.RiseRate * 14.4f);
        TGuardValue<float> Release(SteeringInputRate.FallRate, SteeringInputRate.FallRate * 10.8f);
        Super::UpdateState(DeltaTime);
        return;
    }
    case EChaosDrive::Inverted:
    {
        TGuardValue<float> Turn(RawSteeringInput, -RawSteeringInput);
        Swap(RawBrakeInput, RawThrottleInput);
        Super::UpdateState(DeltaTime);
        Swap(RawBrakeInput, RawThrottleInput);
        return;
    }
    case EChaosDrive::Cruise:
    {
        if (bWaitingForForwardAfterLoad || RawBrakeInput > KINDA_SMALL_NUMBER)
        {
            TGuardValue<float> Idle(RawThrottleInput, 0.f);
            Super::UpdateState(DeltaTime);
            return;
        }
        TGuardValue<float> Gas(RawThrottleInput, TTDCruiseThrottle(GetForwardSpeed(), RawBrakeInput));
        const bool bWasReverse = bReverseAsBrake;
        bReverseAsBrake = false;
        if (GetTargetGear() < 0)
            SetTargetGear(1, true);
        Super::UpdateState(DeltaTime);
        bReverseAsBrake = bWasReverse;
        return;
    }
    default:
        Super::UpdateState(DeltaTime);
    }
}
