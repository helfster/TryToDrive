#include "TTDChaosMode.h"
#include "TTDSound.h"
#include "HybridBikeMovementComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/PlayerController.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"

namespace
{
void SetNumber(UObject* Object, FName Name, double Number)
{
    if (auto* P = FindFProperty<FNumericProperty>(Object->GetClass(), Name))
    {
        if (P->IsFloatingPoint()) P->SetFloatingPointPropertyValue(P->ContainerPtrToValuePtr<void>(Object), Number);
    }
}

void PositionLamp(USpotLightComponent& Light, const AActor& Bike, UHybridBikeMovementComponent& Movement)
{
    float Steer = 0;
    const auto& Output = Movement.PhysicsVehicleOutput();
    if (Output && !Output->Wheels.IsEmpty()) Steer = Output->Wheels[0].SteeringAngle;
    Light.SetWorldLocationAndRotation(Bike.GetActorTransform().TransformPosition(FVector(118,0,95)),
        Bike.GetActorQuat() * FRotator(-14, Steer, 0).Quaternion());
}
}

void ATTDChaosManager::UpdateRoles(bool bActive)
{
    auto* GS = GetWorld()->GetGameState();
    if (!GS) return;
    bool bChanged = false;
    for (APlayerState* P : GS->PlayerArray)
    {
        if (!IsValid(P) || P->IsOnlyASpectator() || Swapped.Contains(P) == bActive) continue;
        auto* Epoch = FindFProperty<FIntProperty>(P->GetClass(), TEXT("SwapEpoch"));
        auto* Ticket = FindFProperty<FIntProperty>(P->GetClass(), TEXT("SwapTicket"));
        if (!Epoch || !Ticket) continue;

        // Advance the existing parity twice across the effect to restore manual swaps.
        const int32 Prev = Epoch->GetPropertyValue_InContainer(P);
        Epoch->SetPropertyValue_InContainer(P, Prev == MAX_int32 ? 0 : Prev + 1);
        Ticket->SetPropertyValue_InContainer(P, 0);
        SetNumber(P, TEXT("SwapDeadline"), 0);
        const double LockUntil = State.Phase == uint8(ETTDPhase::Manual) ? MAX_flt : State.EndTime + 1;
        SetNumber(P, TEXT("SwapLockedUntil"), bActive ? LockUntil : ServerTime());
        if (bActive) Swapped.Add(P);
        P->ForceNetUpdate();
        bChanged = true;
    }
    if (!bActive) Swapped.Reset();
    if (bChanged && !GetWorld()->bIsTearingDown)
    {
        if (auto* Mode = GetWorld()->GetAuthGameMode())
            if (auto* Neutral = Mode->FindFunction(TEXT("DSNeutral")); Neutral && Neutral->NumParms == 0)
                Mode->ProcessEvent(Neutral, nullptr);
        if (Move.IsValid()) Move->SetSteeringInput(0);
    }
}

void ATTDChaosManager::ClearMeteors()
{
    for (auto& Rock : Meteors) if (Rock.IsValid()) Rock->Destroy();
    Meteors.Reset();
}

void ATTDChaosManager::ClearEffect()
{
    if (!Active.IsNone())
        if (auto* Sound = UTTDSound::Get(GetWorld()))
            Sound->EndEffect(State.Effect.IsNone() && !State.bRestarting && !IsActorBeingDestroyed());
    ClearEvent();
    ClearBikeShape();
    for (auto Stick : Sticks) if (Stick.IsValid()) Stick->Destroy();
    Sticks.Reset();
    for (auto& Hat : Pumpkins)
    {
        if (Hat.IsValid()) Hat->DestroyComponent();
        Hat.Reset();
    }
    if (Moon.IsValid()) Moon->DestroyComponent();
    Moon.Reset();
    if (NightMist.IsValid()) NightMist->DestroyComponent();
    NightMist.Reset();
    for (auto Component : DayLights)
        if (Component.IsValid()) Component->SetVisibility(true);
    DayLights.Reset();
    if (HasAuthority())
    {
        if (Move.IsValid()) Move->ChaosDrive = UHybridBikeMovementComponent::EChaosDrive::Normal;
        if (!Swapped.IsEmpty()) UpdateRoles(false);
        ClearMeteors();
    }
    if (View.IsValid())
        if (auto* PCM = View->GetCameraOwner()) PCM->RemoveCameraModifier(View.Get());
    View.Reset();
    if (Lamp.IsValid()) Lamp->DestroyComponent();
    if (Umbrella.IsValid()) Umbrella->DestroyComponent();
    Lamp.Reset();
    Umbrella.Reset();
    if (Fog.IsValid())
    {
        Fog->SetFogDensity(OldDensity);
        Fog->SetFogHeightFalloff(OldFalloff);
        Fog->SetStartDistance(OldStart);
    }
    Fog.Reset();
    bWasGrounded = bGliding = false;
    Active = NAME_None;
    AppliedSerial = 0;
}

void ATTDChaosManager::UpdateEffect(float DeltaSeconds)
{
    if (Active.IsNone()) return;
    if (HasEvent())
    {
        UpdateEvent(DeltaSeconds);
        if (!State.bRestarting && Cue.Serial == AppliedSerial)
            if (auto* Sound = UTTDSound::Get(GetWorld())) Sound->React(Cue.Stage,Cue.Since,EventFraction());
    }
    if (BikeDisplay) UpdateBikeShape();
    if (Lamp.IsValid()) PositionLamp(*Lamp.Get(), *Bike.Get(), *Move.Get());
    if (!HasAuthority()) return;
    if (Active == TEXT("T01") && GetNetMode() != NM_Standalone) UpdateRoles(true);
    if (State.bRestarting)
    {
        bWasGrounded = bGliding = false;
        NextMeteor = ServerTime() + 1.5;
        return;
    }
    if (Active == TEXT("Z08") && Move->IsPhysicsStateCreated() && Move->GetNumWheels() >= 2)
    {
        auto* Body = Cast<UPrimitiveComponent>(Bike->GetRootComponent());
        if (!Body || !Body->IsSimulatingPhysics()) return;
        const bool bGround = Move->GetWheelState(0).bInContact || Move->GetWheelState(1).bInContact;
        const FVector Velocity = Body->GetPhysicsLinearVelocity();
        if (bGround) bGliding = false;
        if (bWasGrounded && !bGround && Velocity.Z > 110)
        {
            bGliding = true;
            Body->AddImpulse(FVector(0,0,165), NAME_None, true);
        }
        bWasGrounded = bGround;
        if (bGliding)
        {
            const float Gravity = FMath::Abs(GetWorld()->GetGravityZ());
            const float Lift = Velocity.Z < 0 ? .74f : .31f;
            Body->AddForce(FVector(0,0,Gravity * Lift), NAME_None, true);
        }
    }
    if (Active == TEXT("Z09") && ServerTime() >= NextMeteor)
    {
        NextMeteor = ServerTime() + 1.2;
        Meteors.RemoveAll([](const auto& Item){ return !Item.IsValid(); });
        if (Meteors.Num() >= 3) return;
        const auto* Settings = GetDefault<UTTDChaosSettings>();
        const float MinScale = FMath::Clamp(Settings->MeteorMinScale, .5f, 2.f);
        const float MaxScale = FMath::Clamp(Settings->MeteorMaxScale, MinScale, 2.f);
        const uint8 Radius = uint8(FMath::RoundToInt(41.f * Random.FRandRange(MinScale, MaxScale)));
        const FVector Ahead = Bike->GetVelocity().GetClampedToMaxSize(750) * 0.85;
        const FVector Forward = Bike->GetActorForwardVector().GetSafeNormal2D();
        const FVector Right = Bike->GetActorRightVector().GetSafeNormal2D();
        const double Side = Random.FRandRange(-170,170);
        // A stopped bike can be under the start gantry or beside a wall. Try
        // separate columns ahead before skipping the drop, at most one rock.
        const FVector Offsets[] = { Forward * 265. - Right * Side, Forward * 510. + Right * Side,
            Forward * 420. + Right * 115., Forward * 420. - Right * 115. };
        FCollisionQueryParams Query(SCENE_QUERY_STAT(ChaosMeteor), false, Bike.Get());
        for (const FVector& Offset : Offsets)
        {
            FVector Target = Bike->GetActorLocation() + Ahead + Offset;
            Target.Z = Bike->GetActorLocation().Z + 140;
            FHitResult Hit;
            // The warning ring needs a surface below the chosen column.
            FHitResult Floor;
            if (!GetWorld()->LineTraceSingleByChannel(Floor, Target, Target - FVector(0,0,510), ECC_Visibility, Query)
                || Floor.bStartPenetrating || Floor.ImpactNormal.Z < 0.55f) continue;
            const FVector Sky = Target + FVector(0,0,880);
            const bool bCeiling = GetWorld()->SweepSingleByChannel(Hit, Target, Sky, FQuat::Identity,
                ECC_Visibility, FCollisionShape::MakeSphere(Radius+5), Query);
            const FVector Spawn = bCeiling ? Hit.Location - FVector(0,0,55) : Sky;
            if (Hit.bStartPenetrating || Spawn.Z < Target.Z + 180) continue;
            const FTransform Transform(Spawn);
            if (auto* Rock = GetWorld()->SpawnActorDeferred<ATTDChaosMeteor>(ATTDChaosMeteor::StaticClass(),Transform))
            {
                Rock->Radius = Radius;
                Rock->FinishSpawning(Transform);
                Meteors.Add(Rock);
                break;
            }
        }
    }
}

bool UTTDChaosView::ModifyCamera(float DeltaTime, FMinimalViewInfo& POV)
{
    if (!Bike.IsValid()) return false;
#if WITH_EDITOR && TT_ENABLE_PRACTICE
    if (Effect == TEXT("Profile"))
    {
        const FVector Center = Bike->GetActorLocation() + FVector(0,0,85) + Bike->GetActorForwardVector() * 60.;
        POV.Location = Center + Bike->GetActorRightVector() * 585. + FVector(0,0,12);
        POV.Rotation = (Center - POV.Location).Rotation();
        POV.FOV = 56;
        return false;
    }
#endif
    if (Effect == TEXT("T09"))
    {
        if (!LocalStick.IsValid())
        {
            for (TActorIterator<ATTDChaosStick> It(GetWorld()); It; ++It)
            {
                if (It->GetOwner() == CameraOwner->GetOwningPlayerController() && It->Bike == Bike.Get())
                {
                    LocalStick = *It;
                    break;
                }
            }
        }
        if (LocalStick.IsValid() && LocalStick->bReady)
        {
            POV.Location = LocalStick->Eye;
            POV.Rotation = (LocalStick->Pivot - POV.Location).Rotation();
            POV.FOV = 86;
            POV.PostProcessSettings.bOverride_VignetteIntensity = true;
            POV.PostProcessSettings.VignetteIntensity = .42f;
            POV.PostProcessBlendWeight = 1.f;
        }
        return false;
    }
    if (Effect == TEXT("T10") || Effect == TEXT("T12"))
    {
        if (auto* Mist = Cast<UMaterialInstanceDynamic>(Lens))
        {
            const FVector P = Bike->GetActorLocation();
            Mist->SetVectorParameterValue(TEXT("BikePosition"),FLinearColor(P.X,P.Y,P.Z,1));
        }
        if (Lens) POV.PostProcessSettings.AddBlendable(Lens,1.f);
        POV.PostProcessBlendWeight = 1.f;
        return false;
    }
    if (Effect == TEXT("T08"))
    {
        POV.FOV = 118.f;
        if (Lens) POV.PostProcessSettings.AddBlendable(Lens,1.f);
        POV.PostProcessSettings.bOverride_VignetteIntensity = true;
        POV.PostProcessSettings.VignetteIntensity = 0.6f;
        POV.PostProcessBlendWeight = 1.f;
        return false;
    }
    if (Effect == TEXT("T11"))
    {
        auto& PP = POV.PostProcessSettings;
        PP.bOverride_AutoExposureMethod = true;
        PP.AutoExposureMethod = AEM_Manual;
        PP.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
        PP.AutoExposureApplyPhysicalCameraExposure = false;
        PP.bOverride_AutoExposureBiasCurve = true;
        PP.AutoExposureBiasCurve = nullptr;
        PP.bOverride_AutoExposureBias = true;
        PP.AutoExposureBias = -2.f;
        POV.PostProcessBlendWeight = 1.f;
        return false;
    }
    const bool bFirst = Effect == TEXT("T06");
    const FVector Nose = Bike->GetActorForwardVector();
    if (!bHeadingSet)
    {
        TopYaw = float(Bike->GetActorRotation().Yaw);
        bHeadingSet = true;
    }
    // A somersault reverses the projected nose. Hold heading while inverted
    // and blend back to the real direction after the bike rights itself.
    TopYaw = TTDTopHeading(TopYaw,Nose,Bike->GetActorUpVector().Z,DeltaTime);
    const FRotator Heading(0, bFirst ? Bike->GetActorRotation().Yaw : TopYaw, 0);
    const FVector Forward = Heading.Vector();
    const FVector Center = Bike->GetActorLocation() + FVector(0,0,98);
    if (bFirst && CameraOwner)
    {
        if (auto* PC = CameraOwner->GetOwningPlayerController(); PC && !PC->bShowMouseCursor && !UGameplayStatics::IsGamePaused(this))
        {
            float X = 0, Y = 0;
            FVector2D Stick = FVector2D::ZeroVector;
            PC->GetInputMouseDelta(X,Y);
            PC->GetInputAnalogStickState(EControllerAnalogStick::CAS_RightStick, Stick.X, Stick.Y);
            LookYaw = FMath::UnwindDegrees(float(LookYaw + X * .69f + Stick.X * DeltaTime * 160.f));
            LookPitch = FMath::Clamp(float(LookPitch + Y * .59f + Stick.Y * DeltaTime * 105.f), -78.f, 78.f);
        }
    }
    FVector Origin = Center;
    FVector Wanted = Center - Forward * 160 + FVector(0,0,1060);
    FQuat Eyes = Bike->GetActorQuat();
    if (bFirst)
    {
        if (!EyeRider.IsValid())
        {
            const auto* PC = CameraOwner ? CameraOwner->GetOwningPlayerController() : nullptr;
            const auto* Index = PC && GetWorld()->GetNetMode()!=NM_Standalone
                ? FindFProperty<FIntProperty>(PC->GetClass(),TEXT("_index")) : nullptr;
            const int32 Seat = Index ? FMath::Clamp(Index->GetPropertyValue_InContainer(PC),0,1) : 0;
            auto* Rider = TTDFindRider(Bike.Get(),Seat);
            if (!Rider || !Rider->DoesSocketExist(TEXT("Head"))) return false;
            EyeRider = Rider;
            // Keep the seat's forward axis, stripping only the authored head-bone basis.
            RestHead = Eyes.Inverse() * Rider->GetSocketQuaternion(TEXT("Head"));
        }
        const FTransform Head = EyeRider->GetSocketTransform(TEXT("Head"));
        Eyes = (Head.GetRotation()*RestHead.Inverse()).GetNormalized();
        Origin = FMath::Lerp(Head.GetLocation(),EyeRider->GetSocketLocation(TEXT("HeadTop_End")),.34);
        // Orbit the head on free-look so the rider's own face stays behind the lens.
        Wanted = Origin + Eyes.RotateVector(FRotator(0,LookYaw,0).Vector())*6.;
    }
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ChaosCamera), false, Bike.Get());
    FVector Eye = Wanted;
    if (GetWorld()->SweepSingleByChannel(Hit, Origin, Wanted, FQuat::Identity, ECC_Camera,
        FCollisionShape::MakeSphere(bFirst ? 4.f : 14.f), Query))
    {
        if (bFirst && (Hit.bStartPenetrating || Hit.Distance < 3)) Eye = Origin;
        else if (!Hit.bStartPenetrating && Hit.Distance > 1)
            Eye = bFirst ? Hit.Location : Center+(Wanted-Center)*FMath::Max(.16f,Hit.Time);
    }
    POV.Location = Eye;
    POV.Rotation = bFirst ? (Eyes * FRotator(LookPitch,LookYaw,0).Quaternion()).Rotator() : (Center - Eye).Rotation();
    POV.FOV = bFirst ? 110.f : 90.f;
    return false;
}

void ATTDChaosManager::SetupView()
{
    bool bProfile = false;
#if WITH_EDITOR && TT_ENABLE_PRACTICE
    bProfile = FParse::Param(FCommandLine::Get(), TEXT("TTDProfile"));
#endif
    if (bProfile || Active == TEXT("T06") || Active == TEXT("T07") || Active == TEXT("T08")
        || Active == TEXT("T09") || Active == TEXT("T10") || Active == TEXT("T11") || Active == TEXT("T12"))
    {
        if (auto* PCM = UGameplayStatics::GetPlayerCameraManager(this, 0))
        {
            View = Cast<UTTDChaosView>(PCM->AddNewCameraModifier(UTTDChaosView::StaticClass()));
            if (View.IsValid())
            {
                View->Bike = Bike.Get();
                View->Effect = bProfile ? FName(TEXT("Profile")) : Active;
                if (Active==TEXT("T06")) View->LookPitch = -26.f;
                if (Active == TEXT("T08"))
                    View->Lens = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/content0/worlds/overworld_chaos/M_ChaosLens.M_ChaosLens"));
                if (Active == TEXT("T10"))
                    if (auto* Base = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/content0/worlds/overworld_chaos/M_ChaosMist.M_ChaosMist")))
                        View->Lens = UMaterialInstanceDynamic::Create(Base,View.Get());
                if (Active == TEXT("T12"))
                    View->Lens = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/content0/worlds/overworld_chaos/M_ChaosGourd.M_ChaosGourd"));
            }
        }
    }
    if (Active == TEXT("T10"))
    {
        for (TActorIterator<AExponentialHeightFog> It(GetWorld()); It; ++It)
        {
            auto* C = It->GetComponent();
            if (!C || !C->IsVisible()) continue;
            Fog = C;
            OldDensity = C->FogDensity;
            OldFalloff = C->FogHeightFalloff;
            OldStart = C->StartDistance;
            C->SetFogHeightFalloff(0.001f);
            C->SetStartDistance(410);
            C->SetFogDensity(0.74f);
            break;
        }
    }
    if (Active == TEXT("T11"))
    {
        // Keep the map's atmosphere, but replace its daytime lighting locally.
        // Only restore components that were visible when night started.
        for (TActorIterator<AActor> It(GetWorld()); It; ++It)
        {
            for (auto* Component : It->GetComponents())
            {
                auto* C = Cast<USceneComponent>(Component);
                if (!C || !C->IsVisible()) continue;
                if (C->IsA<UDirectionalLightComponent>()
                    || C->IsA<UVolumetricCloudComponent>() || C->IsA<UExponentialHeightFogComponent>())
                {
                    DayLights.Add(C);
                    C->SetVisibility(false);
                }
            }
        }
        NightMist = NewObject<UExponentialHeightFogComponent>(this);
        NightMist->SetMobility(EComponentMobility::Movable);
        NightMist->SetFogHeightFalloff(.001f);
        NightMist->SetFogDensity(.034f);
        NightMist->SetFogInscatteringColor(FLinearColor(.012f,.026f,.075f));
        NightMist->SetStartDistance(950.f);
        NightMist->RegisterComponent();
        Moon = NewObject<UDirectionalLightComponent>(this);
        Moon->SetMobility(EComponentMobility::Movable);
        Moon->SetWorldRotation(FRotator(-26,155,0));
        Moon->SetAtmosphereSunLight(true);
        Moon->SetLightSourceAngle(3.2f);
        Moon->SetAtmosphereSunDiskColorScale(FLinearColor(3.f,3.8f,5.f));
        Moon->SetCastShadows(true);
        Moon->SetLightColor(FLinearColor(0.44f,0.64f,1.f));
        Moon->SetIntensity(1.25f);
        Moon->RegisterComponent();
        Lamp = NewObject<USpotLightComponent>(this);
        Lamp->SetMobility(EComponentMobility::Movable);
        PositionLamp(*Lamp.Get(), *Bike.Get(), *Move.Get());
        Lamp->SetIntensityUnits(ELightUnits::Candelas);
        Lamp->SetIntensity(158.f);
        Lamp->SetLightColor(FLinearColor(1.f,.67f,.12f));
        Lamp->SetAttenuationRadius(2600);
        Lamp->SetOuterConeAngle(37.4f);
        Lamp->SetInnerConeAngle(15.4f);
        Lamp->SetCastShadows(false);
        Lamp->RegisterComponent();
    }
    if (Active == TEXT("Z08"))
    {
        auto* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/content0/workspots/bike_dev/Variants/Z08/SM_Tandem_Umbrella.SM_Tandem_Umbrella"));
        if (!Mesh) return;
        Umbrella = NewObject<UStaticMeshComponent>(this);
        Umbrella->SetMobility(EComponentMobility::Movable);
        Umbrella->SetStaticMesh(Mesh);
        Umbrella->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Umbrella->SetGenerateOverlapEvents(false);
        Umbrella->SetCanEverAffectNavigation(false);
        Umbrella->SetupAttachment(Bike->GetRootComponent());
        Umbrella->SetRelativeTransform(FTransform(FVector(-8,0,30)));
        Umbrella->RegisterComponent();
    }
}
