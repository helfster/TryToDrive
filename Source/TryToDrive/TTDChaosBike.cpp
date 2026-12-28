#include "TTDChaosMode.h"
#include "HybridBikeMovementComponent.h"
#include "Engine/SkeletalMeshSocket.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "EngineUtils.h"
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
    TWeakObjectPtr<UPoseableMeshComponent> Characters[2];
    TArray<TWeakObjectPtr<USceneComponent>> Props[2];
    TArray<FTransform> RiderPose[2];
    EVisibilityBasedAnimTickOption RiderTick[2] = {};
    bool RiderHidden[2] = {};
    FTTDBikeShape Shape;
#if WITH_EDITOR && TT_ENABLE_PRACTICE
    bool bTestAim[2] = {};
#endif
    int32 Wheels[2] = {};
    EVisibilityBasedAnimTickOption TickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    bool bHidden = false;
    TArray<FTransform> Desired;
};

namespace
{
FTransform SocketPose(const USkeletalMeshSocket& Socket, const FTransform& Bone)
{
    return FTransform(Socket.RelativeRotation,Socket.RelativeLocation,Socket.RelativeScale) * Bone;
}

// Keep the animated bend-plane, hand/foot orientation and all finger/toe offsets.
void ReachTarget(TArray<FTransform>& Pose,const FReferenceSkeleton& Ref,int32 End,FVector Target,FVector Pole=FVector::ZeroVector)
{
    if (End < 0) return;
    const int32 Mid = Ref.GetParentIndex(End);
    if (Mid < 0) return;
    const int32 Root = Ref.GetParentIndex(Mid);
    if (Root < 0) return;
    const FVector A = Pose[Root].GetLocation(), B = Pose[Mid].GetLocation(), C = Pose[End].GetLocation();
    const double L1 = (B-A).Size(), L2 = (C-B).Size();
    if (L1 < 1. || L2 < 1. || Target.Equals(C,.01)) return;
    const FVector Axis = (Target-A).GetSafeNormal();
    const double D = FMath::Clamp((Target-A).Size(),FMath::Abs(L1-L2)+.01,L1+L2-.01);
    const double Along = (D*D + L1*L1 - L2*L2)/(2.*D);
    FVector Bend = FVector::VectorPlaneProject(Pole.IsNearlyZero() ? B-A : Pole,Axis).GetSafeNormal();
    if (Bend.IsNearlyZero()) Bend = FVector::VectorPlaneProject(-FVector::UpVector,Axis).GetSafeNormal();
    const FVector Elbow = A + Axis*Along + Bend*FMath::Sqrt(FMath::Max(0.,L1*L1-Along*Along));
    const FVector Tip = A + Axis*D;
    Pose[Root].SetRotation(FQuat::FindBetweenVectors(B-A,Elbow-A)*Pose[Root].GetRotation());
    Pose[Mid].SetLocation(Elbow);
    Pose[Mid].SetRotation(FQuat::FindBetweenVectors(C-B,Tip-Elbow)*Pose[Mid].GetRotation());
    for (int32 J=End; J<Pose.Num(); ++J)
        if (J==End || Ref.BoneIsChildOf(J,End)) Pose[J].AddToTranslation(Tip-C);
}

void SyncPaint(USkeletalMeshComponent* Source,UPoseableMeshComponent* Model,int32 Count)
{
    for (int32 I=0; I<Count; ++I)
        if (Source->GetMaterial(I)!=Model->GetMaterial(I)) Model->SetMaterial(I,Source->GetMaterial(I));
    const auto& Data = Source->GetCustomPrimitiveData().Data;
    if (Data.Num() && Model->GetCustomPrimitiveData().Data!=Data)
        Model->SetCustomPrimitiveDataFloatArray(0,MakeArrayView(Data));
}
}

void ATTDChaosManager::ApplyBikeShape()
{
    auto* Source = Cast<USkeletalMeshComponent>(Bike->GetRootComponent());
    if (!Source || !Source->GetSkeletalMeshAsset() || Move->WheelSetups.Num() != 2) return;
    if (!Move->WheelSetups[0].WheelClass || !Move->WheelSetups[1].WheelClass) return;

    // Keep the live vehicle and its animation graph in place. Resolve the
    // authored rest transforms once, then send only numbers to the solver.
    auto* Stock = Source->GetSkeletalMeshAsset();
    FTTDBikeShape Shape = State.Shape;
    auto* Model = Shape.Code ? LoadObject<USkeletalMesh>(nullptr,*Shape.AssetPath()) : Stock;
    if (!Model || (Shape.Code && !LoadObject<UPhysicsAsset>(nullptr,*Shape.AssetPath(true)))) return;
    const auto& Ref = Stock->GetRefSkeleton();
    const auto& Target = Model->GetRefSkeleton();
    if (Ref.GetNum()!=Target.GetNum()) return;
    for (int32 J=0; J<Ref.GetNum(); ++J)
        if (Ref.GetBoneName(J)!=Target.GetBoneName(J) || Ref.GetParentIndex(J)!=Target.GetParentIndex(J)) return;
    for (int32 I=0; I<2; ++I)
    {
        const FName Hub = Move->WheelSetups[I].BoneName;
        const FName Seat = I ? TEXT("rear_seat") : TEXT("front_seat");
        const auto* From = Stock->FindSocket(Seat);
        const auto* To = Model->FindSocket(Seat);
        if (!From || !To || Ref.FindBoneIndex(Hub)<0) return;
        Shape.AxleDelta[I] = Model->GetComposedRefPoseMatrix(Hub).GetOrigin()-Stock->GetComposedRefPoseMatrix(Hub).GetOrigin();
        const FTransform Old = SocketPose(*From,FTransform(Stock->GetComposedRefPoseMatrix(From->BoneName)));
        const FTransform New = SocketPose(*To,FTransform(Model->GetComposedRefPoseMatrix(To->BoneName)));
        Shape.SeatDelta[I] = Old.Inverse()*New;
    }
    Move->SetChaosShape(Shape);
    if (GetNetMode()==NM_DedicatedServer) return;
    BikeDisplay = MakeShared<FTTDBikeDisplay>();
    auto& D = *BikeDisplay;
    D.Shape = Shape;
    D.Source = Source;
    D.bHidden = Source->bHiddenInGame;
    D.TickOption = Source->VisibilityBasedAnimTickOption;
    D.Wheels[0] = Source->GetBoneIndex(TEXT("front_wheel"));
    D.Wheels[1] = Source->GetBoneIndex(TEXT("rear_wheel"));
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
    Frame->SetSkinnedAssetAndUpdate(Model);
    Frame->SetBoundsScale(2.f);
    for (int32 I = 0; I < FMath::Min(7,Source->GetNumMaterials()); ++I)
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
        if (!Rider->GetSkeletalMeshAsset() || Rider->bHiddenInGame) continue;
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
    UpdateBikeShape();
}

void ATTDChaosManager::UpdateBikeShape()
{
    auto& D = *BikeDisplay;
    auto* Source = D.Source.Get();
    auto* Copy = D.Frame.Get();
    if (!Source || !Copy || !Source->GetSkeletalMeshAsset()) return;
    auto* Model=Cast<USkeletalMesh>(Copy->GetSkinnedAsset());
    if (!Model) return;
    SyncPaint(Source,Copy,FMath::Min(Source->GetNumMaterials(),7));
    const auto& Pose = Source->GetComponentSpaceTransforms();
    const auto& Ref = Source->GetSkeletalMeshAsset()->GetRefSkeleton();
    if (Pose.Num() != Copy->BoneSpaceTransforms.Num() || Pose.Num() != Ref.GetNum()) return;

    const auto& Base = Ref.GetRefBonePose();
    const auto& Target = Model->GetRefSkeleton().GetRefBonePose();
    D.Desired.SetNumUninitialized(Pose.Num());
    for (int32 J=0; J<Pose.Num(); ++J)
    {
        const int32 Parent = Ref.GetParentIndex(J);
        const auto Local = Parent<0 ? Pose[J] : Pose[J].GetRelativeTransform(Pose[Parent]);
        FTransform Bone = Target[J];
        Bone.SetRotation((Local.GetRotation()*Base[J].GetRotation().Inverse()*Bone.GetRotation()).GetNormalized());
        Bone.AddToTranslation(Local.GetLocation()-Base[J].GetLocation());
        D.Desired[J] = Parent<0 ? Bone : Bone*D.Desired[Parent];
    }
    if (D.Shape.Code==6 || D.Shape.Code==7)
    {
        const auto& Output = Move->PhysicsVehicleOutput();
        for (int32 I=0; I<2; ++I)
            if (Output && Output->Wheels.IsValidIndex(I) && D.Desired.IsValidIndex(D.Wheels[I]))
            {
                auto& Wheel = D.Desired[D.Wheels[I]];
                const FRotator Rotation(-FMath::RadiansToDegrees(Output->Wheels[I].AngularPosition),Output->Wheels[I].SteeringAngle,0);
                Wheel.SetRotation(Rotation.Quaternion());
            }
    }
    ATTDChaosStick* SticksBySeat[2] = {};
    if (Active==TEXT("T09"))
        for (TActorIterator<ATTDChaosStick> It(GetWorld()); It; ++It)
            if (It->Bike==Bike.Get() && It->bReady && It->Seat<2) SticksBySeat[It->Seat] = *It;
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
        SyncPaint(Rider,Character,Rider->GetNumMaterials());
        for (int32 J=0; J<Joints.Num(); ++J)
            Adjusted[J] = Joints[J] * Local * D.Shape.SeatDelta[I];
        if (auto* Stick = SticksBySeat[I])
        {
            const FTransform& Frame = Source->GetComponentTransform();
            const int32 Wrist = Skeleton.FindBoneIndex(TEXT("RightHand"));
            ReachTarget(Adjusted,Skeleton,Wrist,Frame.InverseTransformPosition(Stick->Grip),FVector(-.35,.8,-1.));
            if (Wrist>=0)
            {
                const FVector Direction = Frame.InverseTransformVectorNoScale(Stick->Shaft);
                // Carry the curled fingers with the wrist instead of leaving them in the bar pose.
                const FQuat Turn = FQuat::FindBetweenNormals(FVector::ForwardVector,Direction);
                const FVector Pivot = Adjusted[Wrist].GetLocation();
                for (int32 J=Wrist; J<Adjusted.Num(); ++J)
                {
                    if (J!=Wrist && !Skeleton.BoneIsChildOf(J,Wrist)) continue;
                    Adjusted[J].SetLocation(Pivot + Turn.RotateVector(Adjusted[J].GetLocation()-Pivot));
                    Adjusted[J].SetRotation((Turn*Adjusted[J].GetRotation()).GetNormalized());
                }
            }
            const int32 Head = Skeleton.FindBoneIndex(TEXT("Head"));
            if (Head >= 0)
            {
                FRotator Aim = (Frame.InverseTransformPosition(Stick->Eye)-Adjusted[Head].GetLocation()).Rotation();
                Aim.Pitch = FMath::Clamp(Aim.Pitch,-25.,40.);
                Aim.Yaw = FMath::Clamp(Aim.Yaw,-73.,73.);
                Adjusted[Head].SetRotation(Aim.Quaternion()*Adjusted[Head].GetRotation());
#if WITH_EDITOR && TT_ENABLE_PRACTICE
                if (!D.bTestAim[I] && FMath::Abs(Aim.Yaw)>40. && FParse::Param(FCommandLine::Get(),TEXT("TTDChaosPair")))
                {
                    D.bTestAim[I]=true;
                    const double Gap=Wrist>=0 ? FVector::Distance(Frame.TransformPosition(Adjusted[Wrist].GetLocation()),Stick->Grip) : -1.;
                    UE_LOG(LogTemp,Display,TEXT("Chaos selfie net=%d seat=%d head=%.1f wristGap=%.2f"),int32(GetNetMode()),I,Aim.Yaw,Gap);
                }
#endif
            }
        }
        else if (D.Shape.Code)
        {
            auto Match = [&](FName Tip,FName Name)
            {
                const auto* A = Source->GetSkeletalMeshAsset()->FindSocket(Name);
                const auto* B = Model->FindSocket(Name);
                const int32 End = Skeleton.FindBoneIndex(Tip);
                if (!A || !B || End<0) return;
                const int32 Old = Ref.FindBoneIndex(A->BoneName), New = Ref.FindBoneIndex(B->BoneName);
                if (Old<0 || New<0) return;
                const FTransform Before = SocketPose(*A,Pose[Old]);
                const FTransform After = SocketPose(*B,D.Desired[New]);
                const FVector Offset = Before.InverseTransformPosition((Joints[End]*Local).GetLocation());
                ReachTarget(Adjusted,Skeleton,End,After.TransformPosition(Offset));
            };
            Match("RightHand",I ? "arm_rear_right" : "arm_front_right");
            Match("LeftHand",I ? "arm_rear_left" : "arm_front_left");
            Match("LeftFoot",I ? "pedal_left_rearSocket" : "pedal_left_frontSocket");
            Match("RightFoot",I ? "pedal_right_rearSocket" : "pedal_right_frontSocket");
        }
        for (int32 J=0; J<Joints.Num(); ++J)
        {
            const int32 Parent = Skeleton.GetParentIndex(J);
            Character->BoneSpaceTransforms[J] = Parent == INDEX_NONE ? Adjusted[J] :
                Adjusted[J].GetRelativeTransform(Adjusted[Parent]);
        }
        Character->MarkRefreshTransformDirty();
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
