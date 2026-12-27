#include "TTDChaosEvents.h"
#include "TTDChaosMode.h"
#include "HybridBikeMovementComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#if WITH_EDITOR && TT_ENABLE_PRACTICE
#include "UnrealClient.h"
#include "Misc/Paths.h"
#endif

namespace
{
const FName SaucerId(TEXT("E01"));
const FName AquariumId(TEXT("E02"));
const FName BubbleId(TEXT("E03"));
const FName LavaId(TEXT("E04"));
}

bool ATTDChaosManager::HasEvent() const
{
    return Active == SaucerId || Active == AquariumId || Active == BubbleId || Active == LavaId;
}

void ATTDChaosManager::ClearEvent()
{
    RemoveEventDisplay();
    if (HasAuthority()) Cue = FTTDEventCue{};
}

void ATTDChaosManager::BeginEvent()
{
    if (!HasEvent() || !HasAuthority() || !Bike.IsValid()) return;
    Cue = FTTDEventCue{};
    Cue.Serial = AppliedSerial;
    Cue.Since = float(ServerTime());
    EventCheckpoint = LastKey;
    EventPosition = Bike->GetActorLocation();
    EventVelocity = Bike->GetVelocity();
    Water = 1.f;
    Wave = FallSpeed = LavaExposure = 0.f;
    bEventAir = false;
    EventCooldown = ServerTime() + .5;
    Cue.Mark = EventPosition;
    if (Active == LavaId)
    {
        const auto* Zone = LiveZones.FindByPredicate([this](const auto& Z) { return Z.Id == Run.ZoneId; });
        Cue.Value = Zone ? FMath::Clamp(Zone->LavaSpeed, 5.f, 60.f) : 16.f;
        Cue.Mark.Z -= 430.;
    }
    else if (Active == SaucerId)
    {
        Cue.Mark += EventVelocity.GetClampedToMaxSize2D(820.) * .62;
        Cue.Mark.Z = EventPosition.Z;
    }
    ForceNetUpdate();
}

void ATTDChaosManager::EventFailure()
{
    // Match the normal checkpoint restart. The server is the sole writer.
    if (!HasAuthority() || !Restart.IsValid() || State.bRestarting || Cue.Stage == 4) return;
    Cue.Stage = 4;
    Cue.Since = float(ServerTime());
    ForceNetUpdate();
    if (auto* Fn = Restart->FindFunction(TEXT("RespawnEvent")); Fn && Fn->NumParms == 0)
        Restart->ProcessEvent(Fn, nullptr);
}

float ATTDChaosManager::EventFraction() const
{
    if (!Bike.IsValid() || Cue.Serial != AppliedSerial || State.bRestarting) return 0.f;
    const float Age = FMath::Max(0.f,float(ServerTime())-Cue.Since);
    if (Active == AquariumId) return Cue.Level / 100.f;
    if (Active == LavaId)
        return FMath::Clamp(float(Bike->GetActorLocation().Z - 29. - TTDChaosEvents::LavaZ(float(Cue.Mark.Z),Age,Cue.Value))/430.f,0.f,1.f);
    if (Active == BubbleId) return Cue.Stage == 2 ? FMath::Clamp(Age/3.5f,0.f,1.f) : 1.f;
    const float Duration = Cue.Stage == 0 ? 2.f : (Cue.Stage == 1 ? 1.15f : 4.3f);
    return FMath::Clamp(1.f-Age/Duration,0.f,1.f);
}

void ATTDChaosManager::UpdateEvent(float DeltaSeconds)
{
    if (!HasEvent() || !Bike.IsValid()) return;
    if (State.bRestarting)
    {
        if (Cue.Serial || EventDisplay) ClearEvent();
        return;
    }
    if (HasAuthority() && Cue.Serial != AppliedSerial) BeginEvent();
    if (Cue.Serial != AppliedSerial) return;
    if (HasAuthority())
    {
        using namespace TTDChaosEvents;
        auto* Body = Cast<UPrimitiveComponent>(Bike->GetRootComponent());
        if (!Body || !Body->IsSimulatingPhysics() || !Move.IsValid() ||
            !Move->IsPhysicsStateCreated() || Move->GetNumWheels() < 2) return;
        const double Now = ServerTime();
        const FVector P = Bike->GetActorLocation();
        const FVector V = Body->GetPhysicsLinearVelocity();
        const float Dt = FMath::Clamp(DeltaSeconds, .001f, .1f);
        const bool bGround = Move->GetWheelState(0).bInContact || Move->GetWheelState(1).bInContact;
        if (FVector::DistSquared(P,EventPosition) > FMath::Square(1800.) ||
            (Active == LavaId && LastKey != EventCheckpoint && !LastKey.IsNone()))
            BeginEvent();

        const float Age = FMath::Max(0.f,float(Now)-Cue.Since);
        auto Advance = [&](uint8 Stage)
        {
            Cue.Stage = Stage;
            Cue.Since = float(Now);
            ForceNetUpdate();
        };
        if (Cue.Stage == 4)
        {
            if (Age > 2.f) BeginEvent();
        }
        else if (Active == SaucerId)
        {
            if (Cue.Stage == 0 && Age >= 2.f)
            {
                const bool bGrab = Captured(P,Cue.Mark);
                Cue.Value = float(P.Z);
                Advance(bGrab ? 1 : 2);
            }
            else if (Cue.Stage == 1)
            {
                const float Height = float(P.Z)-Cue.Value;
                FHitResult Roof;
                const bool bRoof = GetWorld()->SweepSingleByChannel(Roof,P+FVector(0,0,110),P+FVector(0,0,206),
                    FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(45),FCollisionQueryParams(SCENE_QUERY_STAT(BeamRoof),false,Bike.Get()));
                if (Age >= 1.15f || Height >= 360.f || bRoof) Advance(2);
                else Body->AddForce(FVector(0,0,Pull(Height,float(V.Z))), NAME_None,true);
            }
            else if (Cue.Stage == 2 && Age >= 4.3f)
            {
                Cue.Mark = P + V.GetClampedToMaxSize2D(920.) * 1.28;
                Cue.Mark.Z = P.Z;
                Advance(0);
            }
        }
        else if (Active == AquariumId)
        {
            const FVector Accel = (V-EventVelocity)/Dt;
            const float Brake = float(-FVector::DotProduct(Accel,Bike->GetActorForwardVector()));
            const float Side = FMath::Abs(float(FVector::DotProduct(Accel,Bike->GetActorRightVector())));
            const float Stress = FMath::Clamp(FMath::Max(Brake/1230.f,Side/940.f),0.f,2.f);
            Wave = FMath::FInterpTo(Wave,Stress,Dt,Stress>Wave?10.f:3.f);
            const float Old = Water;
            if (bGround && bEventAir)
                Water = FMath::Max(0.f,Water-FMath::Clamp((FallSpeed-310.f)/2200.f,0.f,.38f));
            Water = Tank(Water,Dt,Wave,float(V.Size2D()));
            Cue.Level = uint8(FMath::RoundToInt(Water*100));
            if (Water<=0.f) EventFailure();
            else if (Water<Old && (Cue.Stage!=1 || Age>.32f)) Advance(1);
            else if (Cue.Stage==1 && Age>.42f && Water>=Old) Advance(0);
        }
        else if (Active == BubbleId)
        {
            if (Cue.Stage == 2)
            {
                if (Age >= 3.5f) Advance(0);
            }
            else
            {
                if (!bGround && V.Z < 360.) Body->AddForce(FVector(0,0,315),NAME_None,true);
                if (Cue.Stage==1 && Age>.38f) Advance(0);
                if (Now >= EventCooldown)
                {
                    float Impact = bGround && bEventAir ? FallSpeed : 0.f;
                    FVector Normal = FVector::UpVector;
                    // Look ahead at axle height. Floors and the bike itself are not walls.
                    if (EventVelocity.SizeSquared2D()>FMath::Square(95.))
                    {
                        const FVector Start=P+FVector(0,0,32);
                        FHitResult Wall;
                        if (GetWorld()->SweepSingleByChannel(Wall,Start,Start+EventVelocity.GetSafeNormal2D()*125.,
                            FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(45),
                            FCollisionQueryParams(SCENE_QUERY_STAT(BubbleWall),false,Bike.Get())) &&
                            !Wall.bStartPenetrating && FMath::Abs(Wall.ImpactNormal.Z)<.5)
                        {
                            const float Hit = float(-FVector::DotProduct(EventVelocity,Wall.ImpactNormal));
                            if (Hit>Impact) { Impact = Hit; Normal = Wall.ImpactNormal; }
                        }
                    }
                    // A rider can settle on a small ledge without suppressing a wall hit or a burst.
                    const float Bounce = Rebound(Impact);
                    const float Speed = Normal.Z > .8 ? Land(Bounce,Impact,float(V.Size2D()),Move->GetBrakeInput()) : Bounce;
                    if (Speed != 0.f)
                    {
                        Cue.Mark = P + FVector(0,0,86);
                        EventCooldown = Now+.62;
                        if (Speed<0.f) Advance(2);
                        else
                        {
                            Body->SetPhysicsLinearVelocity(V + Kick(Normal,V,Speed));
                            Advance(1);
                        }
                    }
                }
            }
        }
        else if (Active == LavaId)
        {
            // Track ascents without dragging lava down with a falling bike.
            if (bGround && P.Z-650. > LavaZ(float(Cue.Mark.Z),Age,Cue.Value)+50.)
                Cue.Mark.Z = P.Z-650.-FMath::Max(Age-3.f,0.f)*Cue.Value;
            const float Gap = float(P.Z)-29.f-LavaZ(float(Cue.Mark.Z),Age,Cue.Value);
            if (Burned(Gap,Dt,LavaExposure)) EventFailure();
        }
        bEventAir = !bGround;
        FallSpeed = bGround ? 0.f : FMath::Max(FallSpeed,float(-V.Z));
        EventPosition = P;
        EventVelocity = V;
    }
    if (GetNetMode()!=NM_DedicatedServer) DrawEvent(DeltaSeconds);
}

#if WITH_EDITOR && TT_ENABLE_PRACTICE
// Exercise the real world, vehicle, rendered props and checkpoint restart. The
// controlled drops and raised lava surface only exist in the editor test run.
void ATTDChaosManager::CheckEvents(double Now)
{
    if (!bStarted || TestAt==MAX_dbl || !Bike.IsValid() || !Move.IsValid() ||
        !Move->IsPhysicsStateCreated() || Move->GetNumWheels()!=2) return;
    auto* Body = Cast<UPrimitiveComponent>(Bike->GetRootComponent());
    if (!Body) return;
    auto Check = [&](bool bOk,const TCHAR* What)
    {
        if (bOk) { UE_LOG(LogTemp,Display,TEXT("EventRun PASS %s"),What); }
        else UE_LOG(LogTemp,Error,TEXT("EventRun FAIL %s stage=%d level=%d"),What,Cue.Stage,Cue.Level);
    };
    auto Shot = [&](const TCHAR* Name)
    {
        const FString Path = FPaths::Combine(FPaths::ProjectSavedDir(),FString::Printf(
            TEXT("Chaos26/Show-%u-%s.png"),FPlatformProcess::GetCurrentProcessId(),Name));
        FScreenshotRequest::RequestScreenshot(Path,true,false,false,FIntRect(),true);
    };
    if (TestStep==3 && Cue.Stage==1) bLifted=true;
    if (TestStep==6 && Cue.Stage==1 && CapturedStep!=6)
    {
        CapturedStep=6;
        Shot(TEXT("Spill"));
    }
    if (TestStep==7 && Cue.Stage==1 && !bLifted)
    {
        bLifted=Body->GetPhysicsLinearVelocity().Z>0.;
        if (bLifted) Shot(TEXT("Bounce"));
    }
    if ((TestStep==15 || TestStep==17) && State.bRestarting) bLifted=true;
    if (TestStep==15 && CapturedStep!=15 && LavaExposure>.21f && !State.bRestarting)
    {
        CapturedStep=15;
        Check(Cue.Stage==0,TEXT("Jump window"));
        Shot(TEXT("Flood"));
    }
    if (Now<TestAt || FScreenshotRequest::IsScreenshotRequested()) return;
    const FVector P=Bike->GetActorLocation();
    const float Height = float(P.Z-LaunchZ);
    const auto Start = [&](FName Id)
    {
        DebugEffect(Id);
        Check(Active==Id && Cue.Serial==AppliedSerial,*Id.ToString());
    };
    switch (TestStep++)
    {
    case 0:
        DebugEffect(TEXT("Stop"));
        Move->DriveSample=FVector::ZeroVector;
        TestAt=Now+1.5;
        break;
    case 1:
        Start(TEXT("E01"));
        LaunchZ=P.Z;
        bLifted=false;
        TestAt=Now+1.1;
        break;
    case 2:
        Check(Cue.Stage==0 && EventDisplay.IsValid(),TEXT("Warning"));
        Shot(TEXT("Ufo"));
        TestAt=Now+1.6;
        break;
    case 3:
        Check(bLifted && Height>30.f && Height<450.f,TEXT("Beam lift"));
        Shot(TEXT("Lift"));
        TestAt=Now+2.;
        break;
    case 4:
        Start(TEXT("E02"));
        TestAt=Now+1.;
        break;
    case 5:
        Check(Cue.Level==100 && EventDisplay.IsValid(),TEXT("Tank at rest"));
        Shot(TEXT("Fish"));
        Body->SetPhysicsLinearVelocity(FVector(0,0,510));
        TestAt=Now+1.24;
        break;
    case 6:
        Check(Cue.Level<100 && Cue.Level>0,TEXT("Landing spills water"));
        Start(TEXT("E03"));
        Body->SetPhysicsLinearVelocity(FVector(0,0,405));
        bLifted=false;
        TestAt=Now+1.42;
        break;
    case 7:
        Check(bLifted && EventDisplay.IsValid(),TEXT("Bubble rebound"));
        TestAt=Now+2.;
        break;
    case 8:
        Check(Move->GetWheelState(0).bInContact && Move->GetWheelState(1).bInContact &&
            FMath::Abs(Body->GetPhysicsLinearVelocity().Z)<25.,TEXT("Bubble settles"));
        Shot(TEXT("Bubble"));
        TestAt=Now+.25;
        break;
    case 9:
        Bike->SetActorLocation(P+FVector(0,0,365),false,nullptr,ETeleportType::TeleportPhysics);
        Body->SetPhysicsLinearVelocity(FVector(0,0,-1150));
        TestAt=Now+.46;
        break;
    case 10:
        Check(Cue.Stage==2,TEXT("Bubble pop"));
        Shot(TEXT("Pop"));
        TestAt=Now+3.65;
        break;
    case 11:
        Check(Cue.Stage==0,TEXT("Bubble restored"));
        DebugEffect(TEXT("Stop"));
        TestJump(TEXT("checkpoint_4"));
        TestAt=Now+2.;
        break;
    case 12:
        Check(LastKey==TEXT("checkpoint_4") && !State.bRestarting,TEXT("Upper road"));
        Start(TEXT("E04"));
        Cue.Mark.Z=P.Z-102.;
        Cue.Since=float(Now)-3.f;
        TestAt=Now+1.4;
        break;
    case 13:
        Check(EventDisplay.IsValid() && EventFraction()<.2f && EventFraction()>0,TEXT("Lava rise"));
        Shot(TEXT("Lava"));
        TestAt=Now+.24;
        break;
    case 14:
        Cue.Mark.Z=P.Z-21.;
        Cue.Since=float(Now)-3.f;
        bLifted=false;
        TestAt=Now+2.2;
        break;
    case 15:
        Check(bLifted && !State.bRestarting && Cue.Stage==0 && EventFraction()>.65f,TEXT("Lava checkpoint"));
        Start(TEXT("E02"));
        TestAt=Now+.6;
        break;
    case 16:
        Water=.025f;
        Bike->SetActorLocation(P+FVector(0,0,180),false,nullptr,ETeleportType::TeleportPhysics);
        Body->SetPhysicsLinearVelocity(FVector(0,0,-580));
        bLifted=false;
        TestAt=Now+2.2;
        break;
    case 17:
        Check(bLifted && !State.bRestarting && Cue.Level==100 && Active==AquariumId,TEXT("Tank refill after checkpoint"));
        DebugEffect(TEXT("Stop"));
        Check(!EventDisplay && !Cue.Serial && Active.IsNone(),TEXT("Cleanup"));
        Move->DriveSample.Reset();
        TestAt=MAX_dbl;
        UE_LOG(LogTemp,Display,TEXT("EventRun complete"));
        FPlatformMisc::RequestExit(false);
        break;
    }
}
#endif
