#include "TTDChaosMode.h"
#include "TTDSound.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

namespace
{
UStaticMeshComponent* Prop(AActor* Owner, UStaticMesh* Mesh, const FLinearColor& Color, UMaterialInterface* Glow = nullptr)
{
    auto* Part = NewObject<UStaticMeshComponent>(Owner);
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetGenerateOverlapEvents(false);
    Part->SetCanEverAffectNavigation(false);
    Part->SetStaticMesh(Mesh);
    Part->SetCastShadow(!Glow);
    if (!Glow && Color.A > 0)
        Glow = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/content0/worlds/overworld_chaos/M_ChaosGlow.M_ChaosGlow"));
    if (Glow || Color.A > 0)
    {
        if (auto* Mat = Part->CreateDynamicMaterialInstance(0, Glow))
            Mat->SetVectorParameterValue(Glow ? TEXT("Glow") : TEXT("Color"), Color);
    }
    Part->RegisterComponent();
    return Part;
}

}

USkeletalMeshComponent* TTDFindRider(AActor* Bike, int32 Seat)
{
    if (!Bike) return nullptr;
    TInlineComponentArray<USkeletalMeshComponent*> Riders;
    Bike->GetComponents(Riders);
    for (auto* Mesh : Riders)
        if (Mesh->GetFName() == (Seat ? TEXT("stylized_man_rear") : TEXT("stylized_man_front"))) return Mesh;
    return nullptr;
}

void ATTDChaosManager::SetupProps()
{
    if (Active == TEXT("T12") && GetNetMode()!=NM_DedicatedServer)
    {
        UStaticMesh* Pumpkin = LoadObject<UStaticMesh>(nullptr,
            TEXT("/Game/content2/Assets/fbx_level_hel/4_check/bp_assets/SM_Pumpkin_Carved_Lit_A.SM_Pumpkin_Carved_Lit_A"));
        if (!Pumpkin) return;
        const FBoxSphereBounds Bounds = Pumpkin->GetBounds();
        const FVector Scale = FVector(25.,25.,23.) / Bounds.BoxExtent.ComponentMax(FVector(1.));
        for (int32 I=0; I<2; ++I)
        {
            auto* Rider = TTDFindRider(Bike.Get(), I);
            if (!Rider || Rider->bHiddenInGame || !Rider->DoesSocketExist(TEXT("Head"))) continue;
            const FVector Pivot = FMath::Lerp(Rider->GetSocketLocation(TEXT("Head")),
                Rider->GetSocketLocation(TEXT("HeadTop_End")),.46);
            // The carved side of the Halloween mesh faces local -X.
            const FQuat Facing = Bike->GetActorQuat()*FQuat(FVector::UpVector,UE_DOUBLE_PI);
            auto* Hat = Prop(this,Pumpkin,FLinearColor::Transparent);
            Hat->SetWorldTransform(FTransform(Facing,Pivot-Facing.RotateVector(Bounds.Origin*Scale),Scale));
            Hat->AttachToComponent(Rider,FAttachmentTransformRules::KeepWorldTransform,TEXT("Head"));
            Pumpkins[I] = Hat;
        }
        return;
    }
    if (Active != TEXT("T09") || !HasAuthority()) return;
    for (auto It=GetWorld()->GetPlayerControllerIterator(); It && Sticks.Num()<2; ++It)
    {
        APlayerController* PC = It->Get();
        if (!PC || (PC->PlayerState && PC->PlayerState->IsOnlyASpectator())) continue;
        FActorSpawnParameters Params;
        Params.Owner = PC;
        auto* Stick = GetWorld()->SpawnActor<ATTDChaosStick>(ATTDChaosStick::StaticClass(), FTransform::Identity, Params);
        if (!Stick) continue;
        Stick->Bike = Bike.Get();
        const auto* Index = FindFProperty<FIntProperty>(PC->GetClass(), TEXT("_index"));
        Stick->Seat = Index ? FMath::Clamp(Index->GetPropertyValue_InContainer(PC),0,1) : Sticks.Num();
        if (Sticks.Num() && Sticks[0].IsValid() && Sticks[0]->Seat == Stick->Seat) Stick->Seat = 1 - Stick->Seat;
        Sticks.Add(Stick);
    }
}

ATTDChaosStick::ATTDChaosStick()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    bReplicates = bAlwaysRelevant = true;
    SetReplicateMovement(false);
    SetNetUpdateFrequency(15.f);
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Grip")));
}

void ATTDChaosStick::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ATTDChaosStick, Bike);
    DOREPLIFETIME(ATTDChaosStick, Seat);
    DOREPLIFETIME_CONDITION(ATTDChaosStick, Packed, COND_SkipOwner);
}

void ATTDChaosStick::Aim_Implementation(uint16 Angles)
{
    Packed = Angles;
}

void ATTDChaosStick::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (GetNetMode()==NM_DedicatedServer || !IsValid(Bike)) return;
    if (!Rider.IsValid()) Rider = TTDFindRider(Bike, Seat);
    if (!Rider.IsValid()) return;
    auto* PC = Cast<APlayerController>(GetOwner());
    const bool bLocal = PC && PC->IsLocalController();
#if WITH_EDITOR && TT_ENABLE_PRACTICE
    static const bool bPair = FParse::Param(FCommandLine::Get(),TEXT("TTDChaosPair"));
    if (!bAimInitialized && bPair)
        UE_LOG(LogTemp,Display,TEXT("Chaos stick net=%d seat=%d local=%d hand=%d"),
            int32(GetNetMode()),Seat,bLocal,Rider->DoesSocketExist(TEXT("RightHand")));
#endif
    if (!bAimInitialized) { Yaw = 0.f; Pitch = 22.f; bAimInitialized = true; }
    if (bLocal)
    {
        float X = 0, Y = 0;
        PC->GetInputMouseDelta(X,Y);
        FVector2D Stick;
        PC->GetInputAnalogStickState(EControllerAnalogStick::CAS_RightStick,Stick.X,Stick.Y);
#if WITH_EDITOR && TT_ENABLE_PRACTICE
        if (bPair) X = DeltaSeconds * (Seat ? -430.f : 430.f);
        if (FParse::Param(FCommandLine::Get(),TEXT("TTDChaosBadgeTest")))
        {
            X = DeltaSeconds * 62.f;
            Y = -DeltaSeconds * 15.f;
        }
        else if (FParse::Param(FCommandLine::Get(),TEXT("TTDChaosInputs")))
        {
            X = DeltaSeconds * (Yaw<70.f ? 49.f : 0.f);
            Y = -DeltaSeconds * 20.f;
        }
#endif
        Yaw = FMath::Clamp(float(Yaw + X * 0.65f + Stick.X * DeltaSeconds * 230.f), -75.f,75.f);
        Pitch = FMath::Clamp(float(Pitch - Y * 0.42f + Stick.Y * DeltaSeconds * 115.f), 6.f, 57.f);
        if (GetWorld()->GetTimeSeconds() >= NextSend)
        {
            const uint16 Angles = FRotator::CompressAxisToByte(Yaw) | (FMath::RoundToInt(Pitch * 4) << 8);
            if (HasAuthority()) Packed = Angles;
            else Aim(Angles);
            NextSend = GetWorld()->GetTimeSeconds()+0.075;
        }
    }
    else if (Packed)
    {
        const float Target = FMath::UnwindDegrees(float(FRotator::DecompressAxisFromByte(Packed & 255)));
        Yaw = FMath::FInterpTo(Yaw,FMath::Clamp(Target,-75.f,75.f),DeltaSeconds,16.f);
        Pitch = FMath::FInterpTo(Pitch, FMath::Clamp(float(Packed >> 8)*0.25f,6.f,57.f), DeltaSeconds, 14.f);
    }

    Pivot = Bike->GetActorLocation()+FVector(0,0,127);
    const FVector Direction = FRotator(Pitch, Bike->GetActorRotation().Yaw + Yaw, 0).Vector();
    const double Reach = 408.;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ChaosStick),false,Bike);
    auto TryEye = [&](const FVector& Candidate)
    {
        FHitResult Hit;
        const bool bHit = GetWorld()->SweepSingleByChannel(Hit, Pivot, Candidate,
            FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(14.f), Query);
        if (bHit && (Hit.bStartPenetrating || Hit.Distance <= 142.f)) return false;
        Eye = bHit ? Hit.Location : Candidate;
        return true;
    };
    if (!TryEye(Pivot + Direction * Reach) &&
        !TryEye(Pivot + FVector(0,0,180) + Direction * 74.))
    {
        if (bReady) for (auto& Part : Parts) Part->SetVisibility(false);
        bReady = false;
        return;
    }
    if (!bReady) for (auto& Part : Parts) Part->SetVisibility(true);
    const FVector CameraDirection = (Eye-Pivot).GetSafeNormal();
    const FVector Shoulder = Rider->GetSocketLocation(TEXT("RightArm"));
    const FVector Out = Bike->GetActorRightVector();
    // Sweep the arm out from the shoulder. Keep the elbow bent and the
    // grip in front of the chest even at the opposite end of the selfie arc.
    const double Sweep = FMath::Sin(FMath::DegreesToRadians(Yaw));
    const double Raise = (Pitch-22.)/35.;
    const FVector Offset = Bike->GetActorForwardVector()*(38.-13.*FMath::Square(Sweep))
        + Out*(13.+31.*Sweep) + Bike->GetActorUpVector()*(Raise*34.-5.);
    Grip = Shoulder + Offset.GetClampedToMaxSize(46.);
    if (Parts.IsEmpty())
    {
        auto* Tube = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
        auto* Block = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
        auto* Orb = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
        if (!Tube || !Block || !Orb) return;
        Parts.Add(Prop(this,Tube,FLinearColor(0.025f,0.02f,0.018f)));
        Parts.Add(Prop(this,Tube,FLinearColor(0.96f,0.34f,0.025f)));
        Parts.Add(Prop(this,Tube,FLinearColor(0.32f,0.36f,0.42f)));
        Parts.Add(Prop(this,Tube,FLinearColor(0.58f,0.61f,0.65f)));
        Parts.Add(Prop(this,Block,FLinearColor(0.012f,0.018f,0.025f)));
        Parts.Add(Prop(this,Block,FLinearColor(0.12f,0.42f,0.61f)));
        Parts.Add(Prop(this,Orb,FLinearColor(0.02f,0.1f,0.2f)));
        for (int32 I=0;I<11;++I)
            Parts.Add(Prop(this,Tube,(I<2 || I==10) ? FLinearColor(.97f,.38f,.024f) : FLinearColor(.035f,.055f,.084f)));
        auto* Paint=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/content0/worlds/overworld_chaos/M_EventPaint.M_EventPaint"));
        for (int32 I : {0,2,3,4,9,10,11,12,13,14,15,16})
            if (Paint)
                if (auto* M=Parts[I]->CreateDynamicMaterialInstance(0,Paint))
                {
                    M->SetVectorParameterValue(TEXT("Tint"),I==2 || I==3 ? FLinearColor(.145f,.185f,.234f) : FLinearColor(.024f,.041f,.062f));
                    M->SetScalarParameterValue(TEXT("GlossRoughness"),I==2 || I==3 ? .18f : .45f);
                }
    }
    const FVector End = Eye - FVector(0,0, bLocal ? 34 : 7);
    Shaft = (End-Grip).GetSafeNormal();
    const FVector Axis = Shaft;
    const double Length = FVector::Distance(Grip, End);
    auto Tube = [&](int32 I, double A, double B, double R)
    {
        Parts[I]->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(Axis).ToQuat(),
            Grip+Axis*((A+B)*0.5),FVector(R,R,(B-A)*0.01)));
    };
    Tube(0,-9,17,.072);
    Tube(1,16,20,.081);
    Tube(2,20,Length*.49,.046);
    Tube(3,Length*.49,Length,.033);
    Tube(7,-10,-7,.078);
    Tube(8,Length*.49-2,Length*.49+3,.059);
    Tube(9,Length-7,Length,.055);
    for (int32 I=0;I<5;++I) Tube(10+I,-5+4*I,-3+4*I,.078);
    Tube(15,Length*.49+3,Length*.74,.038);
    Tube(16,Length*.74-2,Length*.74+4,.047);
    Tube(17,Length*.74+1,Length*.74+3,.048);
    const FQuat Facing = (-CameraDirection).Rotation().Quaternion();
    const FVector Phone = End+Facing.GetUpVector()*5.;
    Parts[4]->SetWorldTransform(FTransform(Facing,Phone,FVector(0.019,0.23,0.12)));
    Parts[5]->SetWorldTransform(FTransform(Facing,Phone-CameraDirection,FVector(0.002,0.21,0.105)));
    Parts[6]->SetWorldTransform(FTransform(Facing,Phone-CameraDirection*1.6+Facing.GetRightVector()*9.,FVector(0.02)));
    for (int32 I=4; I<=6; ++I) Parts[I]->SetVisibility(!bLocal);
    bReady = true;
}

ATTDChaosMeteor::ATTDChaosMeteor()
{
    Rock = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Meteor"));
    SetRootComponent(Rock);
    Rock->SetMobility(EComponentMobility::Movable);
    Rock->SetCollisionProfileName(TEXT("PhysicsActor"));
    Rock->SetGenerateOverlapEvents(false);
    Rock->SetCanEverAffectNavigation(false);
    Rock->SetRelativeScale3D(FVector(0.82));
    Rock->SetHiddenInGame(true);
    bReplicates = true;
    SetReplicateMovement(true);
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    InitialLifeSpan = 2.8f;
}

void ATTDChaosMeteor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(ATTDChaosMeteor,Radius,COND_InitialOnly);
}

void ATTDChaosMeteor::BeginPlay()
{
    Super::BeginPlay();
    auto* Sphere = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    Rock->SetStaticMesh(Sphere);
    Rock->SetWorldScale3D(FVector(Radius/50.f));
    Rock->SetNotifyRigidBodyCollision(HasAuthority());
    Rock->SetSimulatePhysics(true);
    Rock->SetMassOverrideInKg(NAME_None,9.f);
    if (HasAuthority())
    {
        Rock->SetPhysicsLinearVelocity(FVector(0,0,-170));
        Rock->SetPhysicsAngularVelocityInDegrees(FVector(-147,115,55));
    }
    if (GetNetMode()==NM_DedicatedServer) return;
    auto* Mesh = LoadObject<UStaticMesh>(nullptr,TEXT("/Game/content3_MP/CartoonWaterShader/Meshes/Rock/SM_Rock.SM_Rock"));
    auto* Lava = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/content0/worlds/overworld_chaos/M_ChaosRock.M_ChaosRock"));
    auto* Glow = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/content0/worlds/overworld_chaos/M_ChaosGlow.M_ChaosGlow"));
    if (!Mesh || !Glow || !Lava || !Sphere)
    {
        Rock->SetHiddenInGame(false);
        UE_LOG(LogTemp, Error, TEXT("Chaos meteor assets missing"));
        return;
    }
    Core = Prop(this,Mesh,FLinearColor::Transparent);
    for (int32 I=0; I<Core->GetNumMaterials(); ++I) Core->SetMaterial(I,Lava);
    Fire = NewObject<UPointLightComponent>(this);
    Fire->SetLightColor(FLinearColor(1.f,0.22f,0.03f));
    Fire->SetAttenuationRadius(400);
    Fire->SetCastShadows(false);
    Fire->RegisterComponent();
    for (int32 I=0; I<14; ++I)
    {
        const FLinearColor C = I%3 ? FLinearColor(6.f,0.62f,0.025f) : FLinearColor(10.f,3.8f,0.31f);
        Sparks.Add(Prop(this,Sphere,C,Glow));
    }
    FHitResult Floor;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(ChaosMeteorFloor),false,this);
    for (TActorIterator<APawn> It(GetWorld()); It; ++It) Params.AddIgnoredActor(*It);
    if (GetWorld()->LineTraceSingleByChannel(Floor,GetActorLocation(),GetActorLocation()-FVector(0,0,1800),ECC_Visibility,Params))
    {
        constexpr int32 Count = 12;
        const FQuat Ground = FRotationMatrix::MakeFromZ(Floor.ImpactNormal).ToQuat();
        for (int32 I=0; I<Count; ++I)
        {
            auto* Mark = Prop(this,Sphere,FLinearColor(5.f,0.22f,0.012f),Glow);
            const FQuat Q = Ground * FQuat(FVector::UpVector, 2.*PI*I/Count);
            Mark->SetWorldTransform(FTransform(Q,Floor.ImpactPoint+Q.RotateVector(FVector(Radius+22,0,3)),FVector(0.065,0.28,0.025)));
            Target.Add(Mark);
        }
    }
}

void ATTDChaosMeteor::NotifyHit(UPrimitiveComponent* Self, AActor* Other, UPrimitiveComponent* HitComp, bool bMoved,
    FVector Position, FVector Normal, FVector Impulse, const FHitResult& Hit)
{
    Super::NotifyHit(Self,Other,HitComp,bMoved,Position,Normal,Impulse,Hit);
    if (HasAuthority() && Age < 0.f && !IsActorBeingDestroyed())
    {
#if WITH_EDITOR && TT_ENABLE_PRACTICE
        if (FParse::Param(FCommandLine::Get(),TEXT("TTDChaosSmoke")) || FParse::Param(FCommandLine::Get(),TEXT("TTDChaosPair")))
            UE_LOG(LogTemp, Display, TEXT("Chaos impact radius=%d sparks=%d markers=%d"), Radius,Sparks.Num(),Target.Num());
#endif
        Burst(Position);
        Rock->SetAngularDamping(.72f);
        Rock->SetLinearDamping(.62f);
        const FVector Roll = FVector::VectorPlaneProject(FVector(68, Radius%2 ? 110 : -110,0),Normal);
        Rock->SetPhysicsLinearVelocity(Roll + Normal*52.);
        Rock->SetPhysicsAngularVelocityInRadians(FVector::CrossProduct(Normal,Roll)/double(Radius));
        SetLifeSpan(1.65f);
    }
}

void ATTDChaosMeteor::Burst_Implementation(FVector_NetQuantize Position)
{
    if (auto* Sound = UTTDSound::Get(GetWorld())) Sound->Impact();
    Impact = Position;
    Age = 0.f;
    for (auto Mark : Target) if (Mark.IsValid()) Mark->SetVisibility(false);
}

void ATTDChaosMeteor::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!Core.IsValid() || !Fire.IsValid()) return;
    const bool bHit = Age>=0;
    if (bHit) Age += DeltaSeconds;
    const FVector Origin = bHit ? Impact+FVector(0,0,12) : GetActorLocation();
    const float T = GetGameTimeSinceCreation();
    const float Fade = bHit ? FMath::Max(0.f,1.f-Age/0.55f) : 1.f;
    {
        const FBox Bounds = Core->GetStaticMesh()->GetBoundingBox();
        const FVector Size = FVector(2.14*Radius)/Bounds.GetSize();
        Core->SetWorldTransform(FTransform(GetActorQuat(),GetActorLocation()-GetActorQuat().RotateVector(Bounds.GetCenter()*Size),Size));
    }
    Fire->SetWorldLocation(Origin);
    Fire->SetIntensity(bHit ? 50000.f*Fade*Fade : 9000.f);
    for (int32 I=0; I<Sparks.Num(); ++I)
    {
        if (!Sparks[I].IsValid()) continue;
        const float U = FMath::Frac(T*2.9f+I*0.317f);
        const double A = I*2.4;
        const FVector Radial(FMath::Cos(A),FMath::Sin(A),0);
        const FVector Offset = bHit ?
            Radial*Age*(215+I*16) + FVector(0,0,FMath::Max(0.f,Age*(205+(I%4)*69-560*Age))) :
            Radial*(8+23*(1-U)) + FVector(0,0,15+U*173);
        const double Width = bHit ? 0.125*Fade : 0.18*(1-U)+0.018;
        const FQuat Rotation = bHit ? FRotationMatrix::MakeFromZ(Radial).ToQuat() : FQuat::Identity;
        Sparks[I]->SetWorldTransform(FTransform(Rotation,Origin+Offset,FVector(Width,Width,Width*(bHit?1.8:3.7))));
    }
}
