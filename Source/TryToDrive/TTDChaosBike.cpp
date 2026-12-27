#include "TTDChaosMode.h"
#include "HybridBikeMovementComponent.h"
#include "ChaosVehicleWheel.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"

struct FTTDBikeDisplay
{
    TWeakObjectPtr<USkeletalMeshComponent> Source;
    TWeakObjectPtr<UPoseableMeshComponent> Frame;
    FDelegateHandle FollowFrame;
    TWeakObjectPtr<USkeletalMeshComponent> Riders[2];
    TWeakObjectPtr<UStaticMeshComponent> Balls[2];
    TWeakObjectPtr<UStaticMeshComponent> Bands[2];
    TWeakObjectPtr<UPoseableMeshComponent> Characters[2];
    TArray<TWeakObjectPtr<USceneComponent>> Props[2];
    TArray<FTransform> RiderPose[2];
    EVisibilityBasedAnimTickOption RiderTick[2] = {};
    bool RiderHidden[2] = {};
    float Radii[2] = {};
    int32 Wheels[2] = {};
    int32 Main = INDEX_NONE;
    int32 Fork = INDEX_NONE;
    EVisibilityBasedAnimTickOption TickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    bool bHidden = false;
    TArray<FTransform> Desired;
    TOptional<FTTDBikeGeometry> Geometry;
};

void ATTDChaosManager::ApplyBikeShape()
{
    auto* Source = Cast<USkeletalMeshComponent>(Bike->GetRootComponent());
    if (!Source || !Source->GetSkeletalMeshAsset() || Move->WheelSetups.Num() != 2) return;
    if (!Move->WheelSetups[0].WheelClass || !Move->WheelSetups[1].WheelClass) return;

    // The vehicle asset has distinct animated wheel bones and physical hub bones.
    // Keep the simulating root untouched. Pose a visual copy from its live animation.
    Move->SetChaosShape(State.Shape);
    if (GetNetMode() == NM_DedicatedServer) return;
    BikeDisplay = MakeShared<FTTDBikeDisplay>();
    auto& D = *BikeDisplay;
    D.Source = Source;
    D.bHidden = Source->bHiddenInGame;
    D.TickOption = Source->VisibilityBasedAnimTickOption;
    D.Main = Source->GetBoneIndex(TEXT("main"));
    D.Fork = Source->GetBoneIndex(TEXT("steering_wheel"));
    D.Wheels[0] = Source->GetBoneIndex(TEXT("front_wheel"));
    D.Wheels[1] = Source->GetBoneIndex(TEXT("rear_wheel"));
    if (D.Main < 0 || D.Fork < 0 || D.Wheels[0] < 0 || D.Wheels[1] < 0)
    {
        UE_LOG(LogTemp, Error, TEXT("TTDChaos missing bike rig bones"));
        ClearBikeShape();
        return;
    }
    FVector Hubs[2];
    for (int32 I = 0; I < 2; ++I)
    {
        const auto& Setup = Move->WheelSetups[I];
        const UChaosVehicleWheel* Wheel = Setup.WheelClass.GetDefaultObject();
        D.Radii[I] = Wheel->WheelRadius;
        Hubs[I] = Source->GetSkeletalMeshAsset()->GetComposedRefPoseMatrix(Setup.BoneName).GetOrigin()
            + Wheel->Offset + Setup.AdditionalOffset;
    }
    D.Geometry.Emplace(State.Shape, Hubs[0], Hubs[1], D.Radii[0], D.Radii[1]);

    auto* Frame = NewObject<UPoseableMeshComponent>(this);
    D.Frame = Frame;
    // The vehicle replicates AttachChildren. Keep these peer-local visuals out
    // of that list while following physics interpolation and teleports.
    Frame->SetWorldTransform(Source->GetComponentTransform());
    D.FollowFrame = Source->TransformUpdated.AddWeakLambda(Frame,
        [Frame](USceneComponent* Parent, EUpdateTransformFlags, ETeleportType Teleport)
        {
            Frame->SetWorldTransform(Parent->GetComponentTransform(),false,nullptr,Teleport);
        });
    Frame->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Frame->SetGenerateOverlapEvents(false);
    Frame->SetSkinnedAssetAndUpdate(Source->GetSkeletalMeshAsset());
    Frame->SetBoundsScale(2.f);
    for (int32 I = 0; I < Source->GetNumMaterials(); ++I)
        Frame->SetMaterial(I, Source->GetMaterial(I));
    Frame->RegisterComponent();
    Frame->SetCustomPrimitiveDataFloatArray(0, MakeArrayView(Source->GetCustomPrimitiveData().Data));
    Source->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Source->SetHiddenInGame(true, false);

    TInlineComponentArray<USkeletalMeshComponent*> Meshes;
    Bike->GetComponents(Meshes);
    for (auto* Rider : Meshes)
    {
        if (Rider->GetAttachParent() != Source) continue;
        const int32 I = Rider->GetFName() == TEXT("stylized_man_front") ? 0 :
            (Rider->GetFName() == TEXT("stylized_man_rear") ? 1 : INDEX_NONE);
        if (I == INDEX_NONE) continue;
        if (State.Shape.Code == 6 || !Rider->GetSkeletalMeshAsset() || Rider->bHiddenInGame) continue;
        D.Riders[I] = Rider;
        D.RiderTick[I] = Rider->VisibilityBasedAnimTickOption;
        D.RiderHidden[I] = Rider->bHiddenInGame;
        // The animation graph solves IK against the stock bike. Keep that solve
        // intact and map the finished joints into the same space as the new frame.
        auto* Character = NewObject<UPoseableMeshComponent>(this);
        D.Characters[I] = Character;
        Character->SetupAttachment(Frame);
        Character->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Character->SetGenerateOverlapEvents(false);
        Character->SetSkinnedAssetAndUpdate(Rider->GetSkeletalMeshAsset());
        Character->SetBoundsScale(2.f);
        for (int32 J=0; J<Rider->GetNumMaterials(); ++J) Character->SetMaterial(J,Rider->GetMaterial(J));
        Character->RegisterComponent();
        Character->SetCustomPrimitiveDataFloatArray(0, MakeArrayView(Rider->GetCustomPrimitiveData().Data));
        Rider->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        Rider->SetHiddenInGame(true,false);
        TArray<USceneComponent*> Accessories;
        Rider->GetChildrenComponents(false,Accessories);
        for (auto* C : Accessories)
        {
            if (!C || C->GetIsReplicated() || C->GetAttachSocketName().IsNone() || !C->IsA<UStaticMeshComponent>()) continue;
            if (C->AttachToComponent(Character,FAttachmentTransformRules::KeepRelativeTransform,C->GetAttachSocketName()))
                D.Props[I].Add(C);
        }
    }
    if (State.Shape.Code == 7)
    {
        UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
        if (!Mesh)
        {
            ClearBikeShape();
            return;
        }
        auto* Surface = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/content0/worlds/overworld_chaos/M_ChaosGlow.M_ChaosGlow"));
        auto Sphere = [&](FLinearColor Color)
        {
            auto* Ball = NewObject<UStaticMeshComponent>(this);
            Ball->SetupAttachment(Frame);
            Ball->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Ball->SetGenerateOverlapEvents(false);
            Ball->SetStaticMesh(Mesh);
            if (auto* Material = Ball->CreateDynamicMaterialInstance(0,Surface))
                Material->SetVectorParameterValue(TEXT("Glow"), Color);
            Ball->RegisterComponent();
            return Ball;
        };
        for (int32 I = 0; I < 2; ++I)
        {
            D.Balls[I] = Sphere(FLinearColor(0.026f, 0.057f, 0.10f));
            D.Bands[I] = Sphere(FLinearColor(1.f, 0.48f, 0.045f));
        }
    }
    UpdateBikeShape();
}

void ATTDChaosManager::UpdateBikeShape()
{
    auto& D = *BikeDisplay;
    auto* Source = D.Source.Get();
    auto* Copy = D.Frame.Get();
    if (!Source || !Copy || !D.Geometry.IsSet()) return;
    const auto& Pose = Source->GetComponentSpaceTransforms();
    const auto& Ref = Source->GetSkeletalMeshAsset()->GetRefSkeleton();
    if (Pose.Num() != Copy->BoneSpaceTransforms.Num() || Pose.Num() != Ref.GetNum()) return;

    const auto& Layout = D.Geometry.GetValue();
    for (int32 I=0; I<2; ++I)
    {
        auto* Rider = D.Riders[I].Get();
        auto* Character = D.Characters[I].Get();
        if (!Rider || !Character) continue;
        const auto& Joints = Rider->GetComponentSpaceTransforms();
        const auto& Skeleton = Rider->GetSkeletalMeshAsset()->GetRefSkeleton();
        if (Joints.Num() != Character->BoneSpaceTransforms.Num() || Joints.Num() != Skeleton.GetNum()) continue;
        const FTransform Local = Rider->GetComponentTransform().GetRelativeTransform(Source->GetComponentTransform());
        auto& Adjusted = D.RiderPose[I];
        Adjusted.SetNumUninitialized(Joints.Num());
        for (int32 J=0; J<Joints.Num(); ++J)
        {
            const FTransform Joint = Joints[J] * Local;
            Adjusted[J] = FTransform(Layout.Pitch * Joint.GetRotation(), Layout.Place(Joint.GetLocation()), Joint.GetScale3D());
            const int32 Parent = Skeleton.GetParentIndex(J);
            Character->BoneSpaceTransforms[J] = Parent == INDEX_NONE ? Adjusted[J] :
                Adjusted[J].GetRelativeTransform(Adjusted[Parent]);
        }
        Character->MarkRefreshTransformDirty();
    }
    D.Desired = Pose;
    for (int32 I = 0; I < Pose.Num(); ++I)
    {
        FTransform& Bone = D.Desired[I];
        Bone.SetLocation(Layout.Place(Pose[I].GetLocation()));
        Bone.SetRotation(Layout.Pitch * Pose[I].GetRotation());
        if (I == D.Main || I == D.Fork)
            Bone.SetScale3D(Pose[I].GetScale3D() * FVector(Layout.Stretch,1,1));
    }

    const auto& Output = Move->PhysicsVehicleOutput();
    for (int32 I = 0; I < 2; ++I)
    {
        FTransform& Wheel = D.Desired[D.Wheels[I]];
        const FVector Scale = Wheel.GetScale3D();
        const float Spin = Output && Output->Wheels.IsValidIndex(I) ?
            -FMath::RadiansToDegrees(Output->Wheels[I].AngularPosition) : 0.f;
        if (State.Shape.Code == 6)
        {
            FRotator Rotation = Wheel.Rotator();
            Rotation.Pitch = Spin;
            Wheel.SetRotation(Rotation.Quaternion());
            Wheel.SetScale3D(Scale * FVector(1.f + State.Shape.Scale, 1.f, 1.f - State.Shape.Scale));
        }
        else if (State.Shape.Code == 7 && D.Balls[I].IsValid() && D.Bands[I].IsValid())
        {
            const float Radius = D.Radii[I] * State.Shape.Scale;
            const float Size = Radius / 50.f;
            const FQuat Rotation = FRotator(Spin, Wheel.Rotator().Yaw, 0.f).Quaternion();
            D.Balls[I]->SetRelativeTransform(FTransform(Rotation, Wheel.GetLocation(), FVector(Size)));
            D.Bands[I]->SetRelativeTransform(FTransform(Rotation, Wheel.GetLocation(), FVector(1.045,1.045,0.36)*Size));
            Wheel.SetScale3D(FVector(0.001));
        }
        else if (State.Shape.Code == I + 1)
        {
            Wheel.SetScale3D(Scale * FVector(State.Shape.Scale,1.f,State.Shape.Scale));
        }
    }
    // Compute all component-space targets first. No transform accumulates across frames.
    for (int32 I = 0; I < Pose.Num(); ++I)
    {
        const int32 Parent = Ref.GetParentIndex(I);
        Copy->BoneSpaceTransforms[I] = Parent == INDEX_NONE ? D.Desired[I] :
            D.Desired[I].GetRelativeTransform(D.Desired[Parent]);
    }
    Copy->MarkRefreshTransformDirty();
}

void ATTDChaosManager::ClearBikeShape()
{
    if (Move.IsValid()) Move->SetChaosShape(FTTDBikeShape());
    if (!BikeDisplay) return;
    auto& D = *BikeDisplay;
    for (int32 I = 0; I < 2; ++I)
    {
        if (D.Bands[I].IsValid()) D.Bands[I]->DestroyComponent();
        if (D.Balls[I].IsValid()) D.Balls[I]->DestroyComponent();
        if (auto* Rider = D.Riders[I].Get())
        {
            Rider->VisibilityBasedAnimTickOption = D.RiderTick[I];
            Rider->SetHiddenInGame(D.RiderHidden[I],false);
            for (auto Prop : D.Props[I])
                if (Prop.IsValid() && Prop->GetAttachParent() == D.Characters[I].Get())
                    Prop->AttachToComponent(Rider,FAttachmentTransformRules::KeepRelativeTransform,Prop->GetAttachSocketName());
        }
        if (D.Characters[I].IsValid()) D.Characters[I]->DestroyComponent();
    }
    if (D.Source.IsValid()) D.Source->TransformUpdated.Remove(D.FollowFrame);
    if (D.Frame.IsValid()) D.Frame->DestroyComponent();
    if (D.Source.IsValid())
    {
        D.Source->VisibilityBasedAnimTickOption = D.TickOption;
        D.Source->SetHiddenInGame(D.bHidden, false);
    }
    BikeDisplay.Reset();
}
