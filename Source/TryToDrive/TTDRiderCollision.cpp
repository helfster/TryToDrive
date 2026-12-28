#include "TTDRiderCollision.h"

#include "HybridBikeMovementComponent.h"
#include "TTDRideFX.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

void FTTDRiderCollision::Reset()
{
    *this = FTTDRiderCollision();
}

void FTTDRiderCollision::Bind(UHybridBikeMovementComponent& Movement, USkeletalMeshComponent& Body,
                               const FTTDBikeShape& Shape)
{
    TInlineComponentArray<USkeletalMeshComponent*> Meshes;
    Body.GetOwner()->GetComponents(Meshes);
    for (USkeletalMeshComponent* Mesh : Meshes)
    {
        if (Mesh->GetAttachParent() != &Body)
            continue;
        const int32 Index = Mesh->GetFName() == TEXT("stylized_man_front") ? 0 :
            Mesh->GetFName() == TEXT("stylized_man_rear") ? 1 : INDEX_NONE;
        if (Index == INDEX_NONE)
            continue;
        FRider& Rider = Riders[Index];
        Rider.Mesh = Mesh;
        Rider.Spine = Mesh->GetBoneIndex(TEXT("Spine1"));
        Rider.Head = Mesh->GetBoneIndex(TEXT("Head"));
        Rider.Crown = Mesh->GetBoneIndex(TEXT("HeadTop_End"));
    }
    bBound = true;

    // The running Chaos vehicle owns its solver constraints. Use the authored
    // chassis boxes for supplemental contacts without recreating that body.
    if (!Shape.Code) return;
    auto* Asset = LoadObject<UPhysicsAsset>(nullptr,*Shape.AssetPath(true));
    auto* Model = LoadObject<USkeletalMesh>(nullptr,*Shape.AssetPath());
    if (!Asset || !Model) return;
    for (const auto& Setup : Asset->SkeletalBodySetups)
    {
        if (!Setup || !Setup->AggGeom.BoxElems.Num()) continue;
        const FTransform Bone(Model->GetComposedRefPoseMatrix(Setup->BoneName));
        for (const auto& Box : Setup->AggGeom.BoxElems)
        {
            FFrameBox FrameBox;
            FrameBox.Local = Box.GetTransform() * Bone;
            FrameBox.Extent = FVector(Box.X,Box.Y,Box.Z)*.5;
            FrameBoxes.Add(FrameBox);
        }
    }
}

void FTTDRiderCollision::Step(UHybridBikeMovementComponent& Movement, USkeletalMeshComponent& Body,
                               const FTTDBikeShape& Shape, float DeltaTime)
{
    UWorld* World = Body.GetWorld();
    AActor* Bike = Body.GetOwner();
    if (!World || !World->IsGameWorld() || World->bIsTearingDown || !Bike || !Bike->HasAuthority() ||
        World->GetNetMode() == NM_Client || DeltaTime <= 0.f)
        return;

    if (!Bike->GetActorEnableCollision() || !Body.IsSimulatingPhysics() || !Body.IsCollisionEnabled())
    {
        if (bBound)
            Reset();
        return;
    }
    if (!bBound)
        Bind(Movement, Body, Shape);

    FCollisionQueryParams Params(SCENE_QUERY_STAT(TTDRiderContact), false, Bike);
    Params.bIgnoreTouches = true;
    static const FCollisionResponseParams Response = []
    {
        FCollisionResponseParams Result(ECR_Ignore);
        for (const ECollisionChannel Channel : { ECC_WorldStatic, ECC_WorldDynamic, ECC_PhysicsBody })
            Result.CollisionResponse.SetResponse(Channel, ECR_Block);
        return Result;
    }();

    const double Now = World->GetTimeSeconds();
    const FTransform& Frame = Body.GetComponentTransform();
    const float LookAhead = FMath::Min(DeltaTime, 0.05f);
    FTTDRiderImpact Impact;
    double StrongestHit = 155.; // cm/s, ignore gentle brushing and resting contacts
    FVector AccentPoint = FVector::ZeroVector;
    bool bHead = false;
    for (const FFrameBox& Box : FrameBoxes)
    {
        const FTransform Pose = Box.Local * Frame;
        const FVector P = Pose.GetLocation();
        const FVector Velocity = Body.GetPhysicsLinearVelocityAtPoint(P);
        FHitResult Hit;
        if (World->SweepSingleByChannel(Hit,P,P+Velocity*LookAhead,Pose.GetRotation(),ECC_WorldDynamic,
            FCollisionShape::MakeBox(Box.Extent),Params,Response) && !Hit.bStartPenetrating && Hit.Normal.Z < .55)
        {
            const FVector Surface = Hit.GetComponent() ? Hit.GetComponent()->GetComponentVelocity() : FVector::ZeroVector;
            Impact.Consider(Hit.Normal,Body.GetPhysicsLinearVelocity()-Surface,false);
        }
    }
    for (int32 Index = 0; Index < 2; ++Index)
    {
        FRider& Rider = Riders[Index];
        const bool bWasTouching = Rider.bTouching;
        Rider.bTouching = false;
        const USkeletalMeshComponent* Mesh = Rider.Mesh.Get();
        if (!Mesh || !Mesh->IsRegistered() || Mesh->GetAttachParent() != &Body)
            continue;

        const auto& Pose = Mesh->GetComponentSpaceTransforms();
        if (!Pose.IsValidIndex(Rider.Spine) || !Pose.IsValidIndex(Rider.Head) || !Pose.IsValidIndex(Rider.Crown))
            continue;

        auto ToWorld = [&](const FVector& Joint)
        {
            const FVector Position = Mesh->GetComponentTransform().TransformPosition(Joint);
            if (!Shape.Code)
                return Position;
            return Frame.TransformPosition(Shape.SeatDelta[Index].TransformPosition(Frame.InverseTransformPosition(Position)));
        };
        // Spine1 is about one radius above the seat, Head is the base of the skull.
        const FVector Low = ToWorld(Pose[Rider.Spine].GetLocation());
        const FVector High = ToWorld((Pose[Rider.Head].GetLocation() + Pose[Rider.Crown].GetLocation()) * 0.5);
        const FVector Center = (Low + High) * 0.5;
        const FVector Axis = High - Low;
        const double Length = Axis.Size();
        if (Length < 1.0)
            continue;

        constexpr float Radius = 17.f;
        const FCollisionShape Capsule = FCollisionShape::MakeCapsule(Radius, Radius + float(Length * 0.5));
        const FQuat Rotation = FQuat::FindBetweenNormals(FVector::UpVector, Axis / Length);
        const FVector Velocity = Body.GetPhysicsLinearVelocityAtPoint(Center);
        const FVector End = Center + Velocity * LookAhead;
        FHitResult Hit;
        Rider.bTouching = World->SweepSingleByChannel(Hit, Center, End, Rotation, ECC_Vehicle,
                                                        Capsule, Params, Response);
        if (!Rider.bTouching)
            continue;

        const UPrimitiveComponent* Surface = Hit.GetComponent();
        FVector SurfaceVelocity = FVector::ZeroVector;
        if (Surface && Surface->Mobility != EComponentMobility::Static)
        {
            SurfaceVelocity = Surface->IsSimulatingPhysics(Hit.BoneName)
                ? Surface->GetPhysicsLinearVelocityAtPoint(Hit.ImpactPoint, Hit.BoneName)
                : Surface->GetComponentVelocity();
        }
        // Sweep with the rider's motion, but never turn wheelies into linear launch speed.
        const FVector Normal = Hit.Normal.GetSafeNormal();
        const double Closing = -FVector::DotProduct(Velocity - SurfaceVelocity, Normal);
        if (!bWasTouching && !Hit.bStartPenetrating && Now >= NextRebound && Closing > StrongestHit)
        {
            StrongestHit = Closing;
            bHead = FVector::DistSquared(Hit.ImpactPoint, High + (End - Center) * Hit.Time) < FMath::Square(23.);
            AccentPoint = bHead ? High : Hit.ImpactPoint;
        }
        if (FVector::DotProduct(Velocity - SurfaceVelocity, Normal) < 0.)
            Impact.Consider(Normal, Body.GetPhysicsLinearVelocity() - SurfaceVelocity,
                            !bWasTouching && Now >= NextRebound);
    }

    if (StrongestHit > 155.)
    {
        if (auto* FX = World->GetSubsystem<UTTDRideFX>())
            FX->Emit(bHead ? TEXT("Head") : TEXT("Body"), AccentPoint,
                     FMath::Clamp(float(StrongestHit / 650.), .25f, 1.f));
    }

    if (Impact.Strength > 0.0)
    {
        Body.AddImpulse(Impact.DeltaVelocity, NAME_None, true);
        if (Impact.bRebounded)
            NextRebound = Now + 0.12;
    }
}
