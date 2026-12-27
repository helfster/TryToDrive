#include "TTDTireTracks.h"
#include "HybridBikeMovementComponent.h"
#include "ChaosVehicleWheel.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/WorldSettings.h"
#include "Materials/MaterialInterface.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

#if WITH_EDITOR
#include "Camera/CameraActor.h"
#include "TTDChaosMode.h"
#include "Misc/AutomationTest.h"
#include "GameplayTagContainer.h"
#include "Engine/GameInstance.h"
#include "UObject/StructOnScope.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "UnrealClient.h"
#include "Kismet/GameplayStatics.h"
#endif

namespace TTDTread
{
constexpr int32 MaxStatic = 480;
constexpr int32 MaxMovers = 5;
constexpr int32 MaxMoving = 96;
constexpr float Lifetime = 6.f; // M_TTD_Tread fades from three to six seconds.
constexpr float Pitch = 8.4f;

struct FSurface
{
    float Opacity = .28f;
    float Softness = 0.f;
    float Width = 6.4f;
    const TCHAR* Name = TEXT("Solid");
};

FSurface Surface(const FString& Name)
{
    if (Name.Contains(TEXT("snow")) || Name.Contains(TEXT("sneg")) || Name.Contains(TEXT("powder")))
        return {.34f,.95f,7.3f,TEXT("Snow")};
    if (Name.Contains(TEXT(" ice")) || Name.StartsWith(TEXT("ice")) || Name.Contains(TEXT("pm_ice")) || Name.Contains(TEXT("_ice")) || Name.Contains(TEXT("frozen")))
        return {.18f,.54f,5.9f,TEXT("Ice")};
    for (const auto* Food : {TEXT("pastil"),TEXT("candy"),TEXT("konfet"),TEXT("jele"),TEXT("marshmallow"),TEXT("cookie"),TEXT("donut")})
        if (Name.Contains(Food)) return {.30f,.46f,6.8f,TEXT("Candy")};
    if (Name.Contains(TEXT("asphalt")) || Name.Contains(TEXT("concrete"))) return {};
    if (Name.Contains(TEXT("sand")) || Name.Contains(TEXT("dirt")) || Name.Contains(TEXT("mud"))
        || Name.Equals(TEXT("Earth")) || Name.Contains(TEXT("soil")) || Name.Contains(TEXT("grass")))
        return {.32f,.74f,7.2f,TEXT("Earth")};
    if (Name.Contains(TEXT("wood")) || Name.Contains(TEXT("plank")) || Name.Contains(TEXT("log_")))
        return {.26f,.22f,6.6f,TEXT("Wood")};
    if (Name.Contains(TEXT("metal")) || Name.Contains(TEXT("steel")) || Name.Contains(TEXT("barrel"))
        || Name.Contains(TEXT("conveyor")))
        return {.18f,.12f,6.3f,TEXT("Metal")};
    return {};
}

bool Continuous(float Distance, float Alignment, float Gap)
{
    return Distance <= 115.f && Alignment > .94f && Gap < .18f;
}

float Ink(float Base, float Slip, float Side)
{
    const float Weight = FMath::Clamp((FMath::Max(Slip,Side)-36.f)/340.f,0.f,1.f);
    return FMath::Lerp(Base,.63f,Weight);
}

struct FContact
{
    TWeakObjectPtr<UPrimitiveComponent> Component;
    FVector Point = FVector::ZeroVector;
    FVector Up = FVector::UpVector;
    FSurface Profile;
    TWeakObjectPtr<UMaterialInterface> Material;
    float Spin = 0;
    float Phase = 0;
    float Time = 0;
    float Began = 0;
    bool bMoving = false;
};

struct FBatch
{
    TWeakObjectPtr<UInstancedStaticMeshComponent> Mesh;
    TWeakObjectPtr<UPrimitiveComponent> Anchor;
    int32 Cursor = 0;
    float Last = 0;
    bool bMoving = false;

    void Destroy()
    {
        if (Mesh.IsValid()) Mesh->DestroyComponent();
        Mesh.Reset();
    }

    void Stamp(const FTransform& Transform, float Time, float Alpha, float Phase, float Count, float Softness)
    {
        auto* ISM = Mesh.Get();
        if (!ISM) return;
        const int32 Limit = bMoving ? MaxMoving : MaxStatic;
        const int32 Index = Cursor;
        Cursor = (Cursor+1) % Limit;
        if (ISM->GetInstanceCount() < Limit) ISM->AddInstance(Transform,true);
        else ISM->UpdateInstanceTransform(Index,Transform,true,false,true);
        const float Values[] = {Time,Alpha,Phase,Count,Softness};
        ISM->SetCustomData(Index,MakeArrayView(Values),true);
        Last = Time;
    }
};
}

struct FTTDTrackRuntime
{
    using FSample = TTDTread::FContact;
    using FPool = TTDTread::FBatch;
    TWeakObjectPtr<APawn> Bike;
    TWeakObjectPtr<UHybridBikeMovementComponent> Move;
    TWeakObjectPtr<UActorComponent> Restart;
    FBoolProperty* RestartFlag = nullptr;
    TStrongObjectPtr<UStaticMesh> Quad;
    TStrongObjectPtr<UMaterialInterface> Material;
    TArray<FPool> Pools;
    FSample Last[2];
    float Retry = 0;
    float NextCleanup = 0;
    float NextSample = 0;
    bool bRunning = false;
#if WITH_EDITOR
    int32 Samples[2] = {};
    int32 Breaks = 0;
    bool bTest = false;
    bool bShow = false;
    bool bLog = false;
    int32 Stage = 0;
    float TestTime = 0;
    TWeakObjectPtr<ACameraActor> Camera;
    TWeakObjectPtr<UStaticMeshComponent> Ramp;
    int32 OnRamp = 0;
    int32 Frames = 0;
    int32 MaxCount = 0;
    double TotalMs = 0;
    double PeakMs = 0;
    void Inspect(UWorld& World, float Time);
#endif

    void Clear()
    {
        for (auto& P : Pools) P.Destroy();
        Pools.Reset();
        for (auto& S : Last) S = {};
    }

    bool Find(UWorld& World, float Time)
    {
        if (Move.IsValid() && Bike.IsValid()) return true;
        if (Time < Retry) return false;
        Retry = Time + 1.f;
        Clear();
        Restart.Reset();
        RestartFlag = nullptr;
        for (TActorIterator<APawn> It(&World); It; ++It)
            if (auto* Vehicle = It->FindComponentByClass<UHybridBikeMovementComponent>())
            {
                Bike = *It;
                Move = Vehicle;
                for (auto* C : It->GetComponents())
                    if (C && C->GetClass()->GetFName() == TEXT("restartSystem_C"))
                    {
                        Restart = C;
                        RestartFlag = FindFProperty<FBoolProperty>(C->GetClass(),TEXT("bIsRestarting"));
                        break;
                    }
                return true;
            }
        return false;
    }

    FPool* Pool(UWorld& World, UPrimitiveComponent* Anchor)
    {
        for (auto& P : Pools)
            if (P.bMoving == !!Anchor && P.Anchor.Get() == Anchor && P.Mesh.IsValid()) return &P;
        if (!Quad.IsValid() || !Material.IsValid()) return nullptr;
        if (Anchor)
        {
            int32 Oldest = INDEX_NONE, Count = 0;
            for (int32 I=0; I<Pools.Num(); ++I)
                if (Pools[I].bMoving)
                {
                    ++Count;
                    if (Oldest == INDEX_NONE || Pools[I].Last < Pools[Oldest].Last) Oldest = I;
                }
            if (Count >= TTDTread::MaxMovers)
            {
                Pools[Oldest].Destroy();
                Pools.RemoveAtSwap(Oldest);
            }
        }
        auto* ISM = NewObject<UInstancedStaticMeshComponent>(World.GetWorldSettings(),NAME_None,RF_Transient);
        ISM->SetMobility(EComponentMobility::Movable);
        ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        ISM->SetGenerateOverlapEvents(false);
        ISM->SetCanEverAffectNavigation(false);
        ISM->SetCastShadow(false);
        ISM->SetReceivesDecals(false);
        ISM->SetStaticMesh(Quad.Get());
        ISM->SetMaterial(0,Material.Get());
        ISM->SetNumCustomDataFloats(5);
        ISM->SetCullDistances(2600,4200);
        if (Anchor)
        {
            ISM->SetupAttachment(Anchor);
            ISM->SetAbsolute(false,false,true);
        }
        ISM->RegisterComponent();
        FPool& Pool = Pools.AddDefaulted_GetRef();
        Pool.Mesh = ISM;
        Pool.Anchor = Anchor;
        Pool.bMoving = !!Anchor;
        return &Pool;
    }

    void Cleanup(float Time)
    {
        if (Time < NextCleanup) return;
        NextCleanup = Time + .5f;
        for (int32 I=Pools.Num()-1; I>=0; --I)
        {
            FPool& P = Pools[I];
            if (!P.Mesh.IsValid() || (P.bMoving && !P.Anchor.IsValid()) || Time-P.Last > TTDTread::Lifetime)
            {
                P.Destroy();
                Pools.RemoveAtSwap(I);
            }
        }
    }

    static FTransform Frame(const FSample& S)
    {
        if (!S.bMoving || !S.Component.IsValid()) return FTransform::Identity;
        const auto& T = S.Component->GetComponentTransform();
        return FTransform(T.GetRotation(),T.GetTranslation());
    }

    bool Trace(UWorld& World, const FVector& P, const FVector& Up, float Height, float Depth, FHitResult& Hit) const
    {
        FCollisionQueryParams Params(SCENE_QUERY_STAT(TTDTread),true,Bike.Get());
        Params.bReturnPhysicalMaterial = true;
        Params.bReturnFaceIndex = true;
        const FVector A = P+Up*Height, B = P-Up*Depth;
        if (!World.LineTraceSingleByChannel(Hit,A,B,ECC_WorldDynamic,Params))
        {
            Params.bTraceComplex = false;
            if (!World.LineTraceSingleByChannel(Hit,A,B,ECC_WorldDynamic,Params)) return false;
        }
        return Hit.IsValidBlockingHit() && Hit.GetComponent() && Hit.GetActor() && !Hit.GetActor()->IsA<APawn>()
            && (Hit.ImpactNormal | Up) > .48 && Hit.ImpactNormal.Z > .12;
    }

    bool Contact(UWorld& World, int32 I, float Time, FSample& S)
    {
        auto* M = Move.Get();
        auto* Pawn = Bike.Get();
        if (!M || !Pawn || M->GetNumWheels() < 2) return false;
        const auto& State = M->GetWheelState(I);
        const FVector Up = Pawn->GetActorUpVector();
        FHitResult Hit;
        if (State.bInContact && FVector::DistSquared(Pawn->GetActorLocation(),State.ContactPoint) < FMath::Square(350.))
        {
            if (!Trace(World,State.ContactPoint,Up,9,10,Hit)) return false;
        }
        else
        {
            // Simulated proxies can have no local suspension output. Check the visible tyre.
            if (Pawn->HasAuthority()) return false;
            auto* Mesh = Cast<USkeletalMeshComponent>(Pawn->GetRootComponent());
            const FName Bone = I ? TEXT("rear_wheel") : TEXT("front_wheel");
            if (!Mesh || !Mesh->DoesSocketExist(Bone) || !M->Wheels.IsValidIndex(I) || !M->Wheels[I]) return false;
            const float Radius = M->Wheels[I]->WheelRadius;
            if (!Trace(World,Mesh->GetSocketLocation(Bone),Up,0,Radius+3.f,Hit)) return false;
        }
        auto* Receiver = Hit.GetComponent();
        S.Component = Receiver;
        S.bMoving = Receiver->Mobility == EComponentMobility::Movable;
        const FTransform Local = Frame(S);
        S.Point = Local.InverseTransformPosition(Hit.ImpactPoint);
        S.Up = Local.InverseTransformVectorNoScale(Hit.ImpactNormal);
        S.Time = S.Began = Time;
        S.Spin = FMath::Max(State.bIsSlipping ? float(FMath::Abs(State.SlipMagnitude)) : 0.f,
                            State.bIsSkidding ? float(FMath::Abs(State.SkidMagnitude)) : 0.f);
        int32 Section = 0;
        auto* Mat = Hit.FaceIndex == INDEX_NONE || Receiver->GetNumMaterials()<2 ? nullptr :
            Receiver->GetMaterialFromCollisionFaceIndex(Hit.FaceIndex,Section);
        if (!Mat) Mat = Receiver->GetMaterial(0);
        S.Material = Mat;
        if (Last[I].Component == S.Component && Last[I].Material==S.Material) S.Profile = Last[I].Profile;
        else if (State.PhysMaterial.IsValid() && State.PhysMaterial->GetFName()==TEXT("pm_ice"))
            S.Profile = TTDTread::Surface(TEXT("pm_ice"));
        else
        {
            FString Name = GetNameSafe(Hit.PhysMaterial.Get()) + TEXT(" ") + GetNameSafe(Mat) + TEXT(" ") + Receiver->GetName() + TEXT(" ") + Hit.GetActor()->GetName();
            if (auto* Static = Cast<UStaticMeshComponent>(Receiver)) Name += TEXT(" ") + GetNameSafe(Static->GetStaticMesh());
            S.Profile = TTDTread::Surface(Name);
#if WITH_EDITOR
            if (bTest && I==0 && Samples[0]<5)
                UE_LOG(LogTemp,Display,TEXT("Tread support %s section=%d face=%d"),*Name,Section,Hit.FaceIndex);
#endif
        }
        return true;
    }
    void Sample(UWorld& World, int32 I, float Now)
    {
        FSample& A = Last[I];
        FSample B;
        if (!Contact(World,I,Now,B))
        {
#if WITH_EDITOR
            if (A.Component.IsValid()) ++Breaks;
#endif
            A = {};
            return;
        }
        const FTransform Local = Frame(B);
        const FVector Delta = B.Point-A.Point;
        const float Distance = float(Delta.Size());
        if (!A.Component.IsValid() || A.bMoving != B.bMoving ||
            (B.bMoving && A.Component != B.Component) ||
            !TTDTread::Continuous(Distance,float(A.Up|B.Up),Now-A.Time) ||
            FMath::Abs(Delta | B.Up) > 2.4 + Distance*.08)
        {
            A = B;
            return;
        }
        if (Distance < 8.f)
        {
            // Keep the first point, so very slow rolling still accumulates distance.
            A.Time = Now;
            if (Distance < .5f) A.Began = Now;
            return;
        }
        const FVector Up = Local.TransformVectorNoScale((B.Up+A.Up).GetSafeNormal());
        const FVector Travel = Local.TransformVectorNoScale(Delta);
        const FVector Mid = Local.TransformPosition((A.Point+B.Point)*.5);
        // Reject steps and gaps rather than drawing a chord through the air.
        if (Distance > 19.f || A.Component != B.Component || (A.Up|B.Up) < .998)
        {
            FHitResult Hit;
            if (!Trace(World,Mid,Up,4.f,4.f,Hit) || FMath::Abs((Hit.ImpactPoint-Mid)|Up)> .8
                || (Hit.ImpactNormal | Up) < .975 || (B.bMoving && Hit.GetComponent()!=B.Component.Get()))
            {
                A = B;
                return;
            }
        }
        const float Side = FMath::Abs(float(Travel | Bike->GetActorRightVector()))/FMath::Max(.012f,Now-A.Began);
        const auto& Profile = B.Profile;
        const float Strength = TTDTread::Ink(Profile.Opacity,B.Spin,Side);
        const float Repeats = Distance/TTDTread::Pitch;
        if (auto* PoolForSurface = Pool(World,B.bMoving ? B.Component.Get() : nullptr))
        {
            const FTransform Stamp(FRotationMatrix::MakeFromXZ(Travel,Up).ToQuat(),Mid+Up*(.38+.035*I),
                FVector((Distance+.36f)/100.f, Profile.Width/100.f,1.f));
            PoolForSurface->Stamp(Stamp,Now,Strength,A.Phase,Repeats,Profile.Softness);
#if WITH_EDITOR
            if (bTest && Ramp.IsValid() && B.Component.Get()==Ramp.Get()) ++OnRamp;
            if (bLog && Samples[I]++ % 24 == 0)
                UE_LOG(LogTemp,Display,TEXT("Tread contact wheel=%d count=%d surface=%s component=%s distance=%.2f ink=%.2f"),
                    I,Samples[I],Profile.Name,*B.Component->GetName(),Distance,Strength);
#endif
        }
        B.Phase = FMath::Frac(A.Phase+Repeats);
        A = B;
    }

    void Tick(UWorld& World)
    {
        const float Now = World.GetTimeSeconds();
        Cleanup(Now);
        if (!Find(World,Now)) return;
#if WITH_EDITOR
        if (bTest)
        {
            Inspect(World,Now);
            if (bShow) return;
        }
#endif
        if (Now < NextSample) return;
        NextSample = Now + .012f;
        const bool bReset = Restart.IsValid() && RestartFlag && RestartFlag->GetPropertyValue_InContainer(Restart.Get());
        if (bReset || !Move->IsPhysicsStateCreated() || Move->GetNumWheels() < 2)
        {
            if (bRunning) Clear();
            bRunning = false;
            return;
        }
        bRunning = true;
#if WITH_EDITOR
        const double StartedAt = bLog ? FPlatformTime::Seconds() : 0.;
#endif
        Sample(World,0,Now);
        Sample(World,1,Now);
#if WITH_EDITOR
        if (bLog)
        {
            const double Ms = (FPlatformTime::Seconds()-StartedAt)*1000.;
            TotalMs += Ms;
            PeakMs = FMath::Max(PeakMs,Ms);
            int32 Total=0;
            for (const auto& Batch : Pools) if (Batch.Mesh.IsValid()) Total+=Batch.Mesh->GetInstanceCount();
            MaxCount=FMath::Max(MaxCount,Total);
            if (++Frames%500==0)
                UE_LOG(LogTemp,Display,TEXT("Tread stats frames=%d marks=%d peakMarks=%d avgMs=%.4f peakMs=%.3f"),Frames,
                    Samples[0]+Samples[1],MaxCount,TotalMs/Frames,PeakMs);
        }
#endif
    }
};

void UTTDTireTracks::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    if (!World.IsGameWorld() || World.GetNetMode()==NM_DedicatedServer || !World.GetMapName().Contains(TEXT("overworld"))) return;
    if (!FApp::CanEverRender()) return;
    Runtime = MakeShared<FTTDTrackRuntime>();
    Runtime->Quad.Reset(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane")));
    Runtime->Material.Reset(LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/content0/materials/TireTracks/M_TTD_Tread.M_TTD_Tread")));
    if (!Runtime->Material.IsValid() || !Runtime->Quad.IsValid())
    {
        UE_LOG(LogTemp,Warning,TEXT("Tread disabled: missing material or plane"));
        Runtime.Reset();
        return;
    }
#if WITH_EDITOR
    Runtime->bTest = FParse::Param(FCommandLine::Get(),TEXT("TTDTracksTest")) && FParse::Param(FCommandLine::Get(),TEXT("NoSteam"))
        && World.GetNetMode()==NM_Standalone;
    Runtime->bLog = Runtime->bTest || FParse::Param(FCommandLine::Get(),TEXT("TTDTracksLog"));
#endif
}

void UTTDTireTracks::Tick(float DeltaSeconds)
{
    if (Runtime && GetWorld() && DeltaSeconds > 0) Runtime->Tick(*GetWorld());
}

TStatId UTTDTireTracks::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UTTDTireTracks,STATGROUP_Tickables);
}

void UTTDTireTracks::Deinitialize()
{
    if (Runtime) Runtime->Clear();
    Runtime.Reset();
    Super::Deinitialize();
}

#if WITH_EDITOR
#include "Tests/TTDTireTracksTest.inl"
#endif
