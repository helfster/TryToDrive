#include "TTDRideFX.h"
#include "TTDSound.h"
#include "HybridBikeMovementComponent.h"
#include "TTDChaosMode.h"
#include "EngineUtils.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"

namespace Ride
{
template<class T> auto Field(UObject* Object, FName Key)
{
    auto* Prop = Object ? FindFProperty<T>(Object->GetClass(),Key) : nullptr;
    using TValue = decltype(Prop->GetPropertyValue_InContainer(Object));
    return Prop ? Prop->GetPropertyValue_InContainer(Object) : TValue{};
}

bool IsSlip(FName Id) { return Id=="Slip" || Id=="Powder" || Id=="Crumb" || Id=="Frost"; }
bool IsLand(FName Id) { return Id=="Land" || Id=="Snow" || Id=="Ice" || Id=="Candy"; }

bool Accept(int32 Priority,int32 PendingRank,int32 CurrentRank,float Remaining)
{
    if (Priority<=PendingRank) return false;
    if (Remaining<=0) return true;
    // Let a confirmed jump replace the preparation immediately. Don't let road noise erase it.
    return Priority>=3 && (Priority>=CurrentRank || Remaining<.14f);
}

// Device completion can lag the game clock. Once the protected part is over,
// a fresh cue may replace the old tail, but it never plays on top of it.
bool HoldVoice(int32 Current,int32 Next,float TimeLeft)
{
    return TimeLeft>0 && (Next<Current || (Next==Current && Next<5));
}

int32 Priority(FName Id)
{
    if (Id=="Finish") return 8;
    if (Id=="Check") return 7;
    if (Id=="Swap" || Id=="Jump") return 6;
    if (Id=="Ready" || Id=="Ask" || Id=="Pad") return 5;
    if (Id=="Head" || Id=="Body" || Id=="Near" || Id=="Frame") return 4;
    if (IsLand(Id)) return 3;
    return IsSlip(Id) ? 2 : 1;
}

// A map can contain both snow and wood. Use the actual support mesh, not the map name.
FName Surface(UWorld* World, AActor* Bike, const FWheelStatus& Wheel)
{
    if (Wheel.PhysMaterial.IsValid() && Wheel.PhysMaterial->GetFName()=="pm_ice") return "Ice";
    const FVector P=Wheel.ContactPoint;
    FHitResult Hit;
    if (!World->LineTraceSingleByChannel(Hit,P+FVector(0,0,9),P-FVector(0,0,13),ECC_Visibility,
        FCollisionQueryParams(SCENE_QUERY_STAT(RideSurface),false,Bike))) return "Land";
    auto* Mesh=Cast<UStaticMeshComponent>(Hit.GetComponent());
    FString Id=GetNameSafe(Hit.GetActor())+TEXT(" ")+GetNameSafe(Mesh ? Mesh->GetStaticMesh() : nullptr);
    if (auto* C=Hit.GetComponent()) Id+=TEXT(" ")+GetNameSafe(C->GetMaterial(0));
    if (Id.Contains(TEXT("snow")) || Id.Contains(TEXT("sneg")) || Id.Contains(TEXT("powder"))) return "Snow";
    if (Id.Contains(TEXT("_ice")) || Id.StartsWith(TEXT("ice")) || Id.Contains(TEXT("frozen"))) return "Ice";
    for (auto* S : {TEXT("pastil"),TEXT("candy"),TEXT("konfet"),TEXT("jele"),TEXT("marshmallow"),TEXT("cookie"),TEXT("donut")})
        if (Id.Contains(S)) return "Candy";
    return "Land";
}
}

bool UTTDRideFX::DoesSupportWorldType(EWorldType::Type Type) const
{
    return Type==EWorldType::Game || Type==EWorldType::PIE;
}

TStatId UTTDRideFX::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UTTDRideFX,STATGROUP_Tickables);
}

void UTTDRideFX::ResetRide()
{
    Air=Ground=0;
    bArmed=bFast=false;
    Incoming=FVector::ZeroVector;
    Crossing=NAME_None;
    Silence=.25f;
    QuietUntil=VoiceUntil=FrameUntil=0;
    VisualRank=0;
    Last.Reset();
    JumpUntil=0;
    Pending=FAccent();
    Outgoing=FAccent();
    if (Voice.IsValid()) Voice->Stop();
    Voice.Reset();
    for (auto& B : Bits)
    {
        B.Age=B.Life;
        if (B.Mesh.IsValid()) B.Mesh->SetVisibility(false);
    }
}

void UTTDRideFX::Unbind()
{
    ResetRide();
    if (Bike.IsValid())
    {
        HookJump(false);
        Bike->OnActorBeginOverlap.RemoveDynamic(this,&UTTDRideFX::Cross);
        Bike->OnActorHit.RemoveDynamic(this,&UTTDRideFX::FrameHit);
    }
    if (SpawnHandle.IsValid()) GetWorld()->RemoveOnActorSpawnedHandler(SpawnHandle);
    SpawnHandle.Reset();
    for (auto& B : Bits) if (B.Mesh.IsValid()) B.Mesh->DestroyComponent();
    Bits.Reset();
    Heard.Reset();
    Shots.Reset();
    Bike.Reset();
    Move.Reset();
    Restart.Reset();
}

void UTTDRideFX::Deinitialize()
{
    Unbind();
    Super::Deinitialize();
}

void UTTDRideFX::Bind(AActor* Pawn,UHybridBikeMovementComponent* Movement)
{
    Unbind();
    Bike=Pawn;
    Move=Movement;
    Prev=Pawn->GetActorLocation();
    Epoch=Ticket=-1;
    bInitial=true;
    for (auto* C : Pawn->GetComponents())
        if (C && C->GetClass()->GetFName()=="restartSystem_C") Restart=C;
    if (Pawn->HasAuthority())
    {
        HookJump(true);
        Pawn->OnActorBeginOverlap.AddUniqueDynamic(this,&UTTDRideFX::Cross);
        Pawn->OnActorHit.AddUniqueDynamic(this,&UTTDRideFX::FrameHit);
    }
    if (GetWorld()->GetNetMode()==NM_DedicatedServer) return;
    Prepare();
    SpawnHandle=GetWorld()->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(this,&UTTDRideFX::Track));
    for (TActorIterator<ATTDChaosMeteor> It(GetWorld()); It; ++It) Track(*It);
    if (ShellClass) for (TActorIterator<AActor> It(GetWorld(),ShellClass); It; ++It) Track(*It);
}

void UTTDRideFX::HookJump(bool bAdd)
{
    // Both names are Blueprint event dispatchers. Their signature graphs are not callable functions.
    auto Hook=[&](FName Name,FName Callback)
    {
        auto* Event=FindFProperty<FMulticastDelegateProperty>(Bike->GetClass(),Name);
        if (!Event || !Event->SignatureFunction || Event->SignatureFunction->NumParms!=0) return;
        FScriptDelegate Delegate;
        Delegate.BindUFunction(this,Callback);
        if (bAdd) Event->AddDelegate(Delegate,Bike.Get());
        else Event->RemoveDelegate(Delegate,Bike.Get());
    };
    Hook("OnCoopJumpPrepare",GET_FUNCTION_NAME_CHECKED(UTTDRideFX,JumpReady));
    Hook("OnCoopJump",GET_FUNCTION_NAME_CHECKED(UTTDRideFX,JumpFired));
}

void UTTDRideFX::JumpReady() { if (Bike.IsValid()) Signal(Bike.Get(),"Ready"); }
void UTTDRideFX::JumpFired() { if (Bike.IsValid()) Signal(Bike.Get(),"Jump"); }

void UTTDRideFX::FrameHit(AActor* Self,AActor* Other,FVector Impulse,const FHitResult& Hit)
{
    // Ignore wheel landings, overlap triggers, ground noise and sustained scraping.
    if (!Other || Self!=Bike.Get() || Silence>0 || Hit.ImpactNormal.Z>.62 || Hit.bStartPenetrating) return;
    auto* Root=Cast<UPrimitiveComponent>(Self->GetRootComponent());
    if (!Root || !Root->IsSimulatingPhysics()) return;
    const double Strength=Impulse.Size()/FMath::Max(1.f,Root->GetMass());
    const bool bNew=Clock>=FrameUntil;
    FrameUntil=Clock+.32f;
    if (bNew && Strength>95.) Emit("Frame",Hit.ImpactPoint,FMath::Clamp(float(Strength/540.),.24f,1.f));
}

void UTTDRideFX::Track(AActor* Actor)
{
    if (Actor && (Actor->IsA<ATTDChaosMeteor>() || (ShellClass && Actor->IsA(ShellClass))))
        Shots.AddUnique(Actor);
}

void UTTDRideFX::Tick(float Dt)
{
    UWorld* W=GetWorld();
    if (!W || W->bIsTearingDown || Dt<=0) return;
    Clock+=Dt;
    if (!Bike.IsValid() || !Move.IsValid())
    {
        if (Clock<Seek) return;
        Seek=Clock+.6f;
        for (TActorIterator<APawn> It(W); It; ++It)
            if (auto* Movement=It->FindComponentByClass<UHybridBikeMovementComponent>())
            {
                Bind(*It,Movement);
                break;
            }
        if (!Move.IsValid()) return;
    }
    const FVector P=Bike->GetActorLocation();
    const bool bReset=Ride::Field<FBoolProperty>(Restart.Get(),"bIsRestarting");
    if (bReset || FVector::DistSquared(P,Prev)>250000. || Dt>.35f)
        ResetRide();
    Prev=P;
    if (Silence>0)
    {
        Silence=FMath::Max(0.f,Silence-Dt);
        return;
    }
    if (Bike->HasAuthority()) Watch();
    if (W->GetNetMode()!=NM_DedicatedServer) Animate(Dt);
    Sample(Dt);
#if WITH_EDITOR
    Demo(Dt);
#endif
    if (Outgoing.Rank)
    {
        Move->RideCue(Outgoing.Name,FVector_NetQuantize(Outgoing.P),Outgoing.Power);
        Outgoing=FAccent();
    }
    // Resolve the entire frame before starting a voice. Never start, then mute, a duplicate.
    if (Pending.Rank)
    {
        Paint(Pending.Name,Pending.P,Pending.Power);
        if (Pending.Name!="Rush" || Pending.Power>.9f) Hear(Pending);
        Pending=FAccent();
    }
    ProtectHazards();
}

void UTTDRideFX::ProtectHazards()
{
    // Never draw through a meteor or its projected landing ring. Compare in view space
    // so the test works for both normal and overhead cameras, at any viewport size.
    if (!Shots.IsEmpty() && Bits.ContainsByPredicate([](const FBit& B){return B.Age<B.Life;}))
    {
        const auto* Camera=UGameplayStatics::GetPlayerCameraManager(GetWorld(),0);
        if (!Camera) return;
        const FTransform View(Camera->GetCameraRotation(),Camera->GetCameraLocation());
        TArray<FBox2D,TInlineAllocator<8>> Areas;
        auto Project=[&](FBox2D& Rect,const FVector& Point,double Radius)
        {
            const FVector Local=View.InverseTransformPosition(Point);
            if (Local.X<=1.) return;
            const FVector2D Offset(Local.Y/Local.X,Local.Z/Local.X);
            const double Margin=Radius/FMath::Max(1.,Local.X-Radius);
            const FVector2D Extent(Margin,Margin);
            Rect+=Offset-Extent;
            Rect+=Offset+Extent;
        };
        for (const auto& Shot : Shots)
        {
            auto* Meteor=Cast<ATTDChaosMeteor>(Shot.Get());
            if (!Meteor || Meteor->Age>=0.f) continue;
            FBox2D Core(ForceInit),Target(ForceInit);
            Project(Core,Meteor->GetActorLocation(),Meteor->Radius*1.12);
            for (const auto& Mark : Meteor->Target)
                if (Mark.IsValid() && Mark->IsVisible()) Project(Target,Mark->GetComponentLocation(),9.);
            if (Core.bIsValid) Areas.Add(Core);
            if (Target.bIsValid) Areas.Add(Target);
        }
        if (Areas.IsEmpty()) return;
        for (auto& Bit : Bits)
        {
            if (Bit.Age>=Bit.Life || !Bit.Mesh.IsValid()) continue;
            FBox2D Bounds(ForceInit);
            Project(Bounds,Bit.Mesh->GetComponentLocation(),Bit.Size.GetMax()*50.);
            if (Bounds.bIsValid && Areas.ContainsByPredicate([&](const FBox2D& Area){return Area.Intersect(Bounds);}))
            {
                Bit.Age=Bit.Life;
                Bit.Mesh->SetVisibility(false);
            }
        }
    }
}

void UTTDRideFX::Cross(AActor* Self,AActor* Other)
{
    if (Self!=Bike.Get() || !Other || Silence>0 || !Self->HasAuthority()) return;
    if (Other->GetClass()->GetFName()=="Checkpoint_C" && !Ride::Field<FBoolProperty>(Other,"bIsDevelopmentOnly"))
    {
        Crossing=Ride::Field<FNameProperty>(Other,"Key");
        CrossUntil=Clock+.5f;
    }
}

void UTTDRideFX::Watch()
{
    if (bInitial && !Ride::Field<FBoolProperty>(Bike.Get(),"bIsLoadingFinished") && Ground<.25f) return;
    const FVector P=Bike->GetActorLocation();
    if (bInitial || !Crossing.IsNone())
    {
        const FName Key=Ride::Field<FNameProperty>(Restart.Get(),"Checkpoint Key");
        if (bInitial)
        {
            if (!Key.IsNone()) Visited.Add(Key);
            bInitial=false;
        }
        if (Clock>CrossUntil) Crossing=NAME_None;
        if (!Crossing.IsNone() && Key==Crossing)
        {
            Crossing=NAME_None;
            if (!Visited.Contains(Key))
            {
                Visited.Add(Key);
                Emit("Check",P);
            }
        }
    }
    if (Clock<NextCheck) return;
    NextCheck=Clock+.05f;
    APlayerController* PC=GetWorld()->GetFirstPlayerController();
    APlayerState* PS=PC ? PC->PlayerState.Get() : nullptr;
    if (!PS) return;
    const int32 CurrentEpoch=Ride::Field<FIntProperty>(PS,"SwapEpoch");
    const int32 CurrentTicket=Ride::Field<FIntProperty>(PS,"SwapTicket");
    if (Epoch>=0 && Epoch!=CurrentEpoch) Emit("Swap",P);
    else if (Ticket>=0 && CurrentTicket>0 && CurrentTicket!=Ticket) Emit("Ask",P);
    Epoch=CurrentEpoch;
    Ticket=CurrentTicket;
}

void URideFXLibrary::RideSignal(AActor* Source,FName Cue)
{
#if WITH_EDITOR
    if (FParse::Param(FCommandLine::Get(),TEXT("TTDRideFXTest")))
        UE_LOG(LogTemp,Display,TEXT("RideFX graph %s source=%s"),*Cue.ToString(),*GetNameSafe(Source));
#endif
    if (IsValid(Source) && Source->HasAuthority() && Source->GetWorld())
        if (auto* FX=Source->GetWorld()->GetSubsystem<UTTDRideFX>()) FX->Signal(Source,Cue);
}

void UTTDRideFX::Signal(AActor* Source,FName Cue)
{
    if (!Bike.IsValid() || Silence>0) return;
    const FVector P=Bike->GetActorLocation();
    if (Cue=="Ready" && Source==Bike.Get()) Emit(Cue,P-Bike->GetActorForwardVector()*55.+FVector(0,0,100));
    else if (Cue=="Jump" && Source==Bike.Get()) Emit(Cue,P);
    else if (Cue=="Pad" || Cue=="Finish") Emit(Cue,P);
}

void UTTDRideFX::Emit(FName Cue,FVector P,float Power)
{
    const int32 Priority=Ride::Priority(Cue);
    if (Move.IsValid() && Bike.IsValid() && Bike->HasAuthority() && Silence<=0 && Priority>Outgoing.Rank)
        Outgoing={Cue,P,Power,Priority};
}

void UHybridBikeMovementComponent::RideCue_Implementation(FName Cue,FVector_NetQuantize Point,float Power)
{
    if (GetWorld() && GetWorld()->GetNetMode()!=NM_DedicatedServer)
        if (auto* FX=GetWorld()->GetSubsystem<UTTDRideFX>()) FX->Burst(Cue,Point,Power);
}
void UTTDRideFX::Sample(float Dt)
{
    if (!Move->IsPhysicsStateCreated() || Move->GetNumWheels()<2) return;
    const auto& A=Move->GetWheelState(0);
    const auto& B=Move->GetWheelState(1);
    const FVector P=Bike->GetActorLocation(), V=Bike->GetVelocity();
    if (Bike->HasAuthority())
    {
        if (!A.bInContact && !B.bInContact)
        {
            Ground=0;
            Air+=Dt;
            if (V.Z<Incoming.Z) Incoming=V;
        }
        else
        {
            // One transition for the tandem regardless of which tyre arrives first.
            if (bArmed && Air>=.075f && Incoming.Z < -75.)
            {
                const auto& W=A.bInContact ? A : B;
                const FVector At=W.ContactPoint;
                FHitResult Hit;
                double Closing=-Incoming.Z;
                if (GetWorld()->LineTraceSingleByChannel(Hit,At+FVector(0,0,10),At-FVector(0,0,18),ECC_Visibility,
                        FCollisionQueryParams(SCENE_QUERY_STAT(RideLanding),false,Bike.Get())))
                {
                    const FVector Support=Hit.GetComponent() ? Hit.GetComponent()->GetComponentVelocity() : FVector::ZeroVector;
                    Closing=-FVector::DotProduct(Incoming-Support,Hit.ImpactNormal);
                }
                if (Closing>75.) Emit(Ride::Surface(GetWorld(),Bike.Get(),W),At,FMath::Clamp(float(Closing/620.),.15f,1.f));
                bArmed=false;
            }
            Ground+=Dt;
            if (Ground>.08f) bArmed=true;
            Air=0;
            Incoming=FVector::ZeroVector;
        }
    }
    if (GetWorld()->GetNetMode()==NM_DedicatedServer) return;

    const double Speed=V.Size2D();
    if (Clock>=SlipAt && (A.bInContact || B.bInContact))
    {
        auto Slip=[](const FWheelStatus& W)
        {
            return W.bInContact ? FMath::Max(W.bIsSlipping ? FMath::Abs(W.SlipMagnitude) : 0.f,
                W.bIsSkidding ? FMath::Abs(W.SkidMagnitude) : 0.f) : 0.f;
        };
        const float Diff=FMath::Max(Slip(A),Slip(B));
        if (Diff>32.f)
        {
            const auto& W=Slip(A)>Slip(B) ? A : B;
            const FName GroundType=Ride::Surface(GetWorld(),Bike.Get(),W);
            Burst(GroundType=="Snow" ? "Powder" : GroundType=="Candy" ? "Crumb" : GroundType=="Ice" ? "Frost" : "Slip",
                W.ContactPoint,FMath::Clamp(Diff/270.f,.2f,1.f));
            SlipAt=Clock+.115f;
        }
        else if (Speed>285. && B.bInContact)
        {
            SlipAt=Clock+.27f;
            const FName GroundType=Ride::Surface(GetWorld(),Bike.Get(),B);
            if (GroundType=="Snow" || GroundType=="Candy" || GroundType=="Ice")
                Burst(GroundType=="Snow" ? "Powder" : GroundType=="Ice" ? "Frost" : "Crumb",B.ContactPoint,.15f);
        }
    }
    if (Speed<675.) bFast=false;
    if (Speed>860. && Clock>=RushAt)
    {
        Burst("Rush",P+FVector(0,0,96),bFast ? .4f : 1.f);
        bFast=true;
        RushAt=Clock+.26f;
    }

    AActor* Threat=nullptr;
    double Best=FMath::Square(270.);
    for (int32 I=Shots.Num()-1;I>=0;--I)
    {
        AActor* Shot=Shots[I].Get();
        if (!Shot) { Heard.Remove(Shots[I]); Shots.RemoveAtSwap(I); continue; }
        if (Clock<NextPass || Heard.Contains(Shots[I]) || Shot->IsHidden()) continue;
        if (auto* Meteor=Cast<ATTDChaosMeteor>(Shot); Meteor && Meteor->Age>=0.f) continue;
        const FVector D=Shot->GetActorLocation()-P;
        if (D.SizeSquared()>FMath::Square(1300.)) continue;
        const FVector Rel=Shot->GetVelocity()-V;
        if (Rel.SizeSquared()<FMath::Square(150.)) continue;
        const double T=-FVector::DotProduct(D,Rel)/Rel.SizeSquared();
        const double Dist=(D+T*Rel).SizeSquared();
        if (T>.035 && T<.48 && Dist<Best) { Best=Dist; Threat=Shot; }
    }
    if (Threat)
    {
        Heard.Add(Threat);
        NextPass=Clock+.72f;
        Burst("Near",Threat->GetActorLocation(),Threat->IsA<ATTDChaosMeteor>() ? .5f : 1.f);
    }
}

void UTTDRideFX::Burst(FName Cue,FVector P,float Power)
{
    if (!Bike.IsValid() || Silence>0 || bFinished || P.ContainsNaN()) return;
    // The timing prompt must survive visual/audio priority filtering.
    if (Cue=="Ready") JumpUntil=Clock+1.f;
    if (Cue=="Jump") JumpUntil=0;
    const int32 Priority=Cue=="Near" && Power<.75f ? 1 : Ride::Priority(Cue);
    const float Interval=Ride::IsSlip(Cue) ? .09f : Cue=="Near" ? .65f : Cue=="Pad" ? .35f : .15f;
    if (const float* At=Last.Find(Cue); At && Clock-*At<Interval) return;
    if (!Ride::Accept(Priority,Pending.Rank,VisualRank,QuietUntil-Clock)) return;
    if (Cue=="Finish") bFinished=true;
    Last.Add(Cue,Clock);
    if (Priority>=3)
    {
        QuietUntil=Clock+.36f;
        VisualRank=Priority;
        // Leave the two sides of the bicycle clear for a new gameplay signal.
        for (auto& B : Bits)
            if (B.Mesh.IsValid() && B.Life<.6f) { B.Age=B.Life; B.Mesh->SetVisibility(false); }
    }
    Pending={Cue,P,Power,Priority};
#if WITH_EDITOR
    if (FParse::Param(FCommandLine::Get(),TEXT("TTDRideFXTest")))
        UE_LOG(LogTemp,Display,TEXT("RideFX burst %s %.2f t=%.3f net=%d"),*Cue.ToString(),Power,Clock,int32(GetWorld()->GetNetMode()));
#endif
}

void UTTDRideFX::Prepare()
{
    if (Ball && Box && Glow && Bus) return;
    Ball=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    Box=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    Glow=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/content0/worlds/overworld_chaos/M_ChaosGlow.M_ChaosGlow"));
    ShellClass=LoadClass<AActor>(nullptr,TEXT("/Game/content0/scripts/level/canon/canon_shell.canon_shell_C"));
    Bus=LoadObject<USoundClass>(nullptr,TEXT("/Game/content0/data/audio/sound_effects.sound_effects"));
    auto Add=[this](FName Name,FString Path)
    {
        const FString Full=Path+TEXT(".")+FPaths::GetCleanFilename(Path);
        USoundBase* S=LoadObject<USoundBase>(nullptr,*Full);
        if (ensure(S)) Samples.Add(Name,S);
    };
    for (const TCHAR* Name : {TEXT("Bell"),TEXT("Clank"),TEXT("Scuff")})
        Add(Name,FString(TEXT("/Game/content0/sounds/Feedback/sfx_ride_"))+Name);
    for (const TCHAR* Name : {TEXT("Snap"),TEXT("Ratchet"),TEXT("Boing"),TEXT("Pop"),TEXT("Thud"),TEXT("Rush")})
        Add(Name,FString(TEXT("/Game/content0/sounds/Feedback/sfx_ttd_"))+Name);
    Add("Land",TEXT("/Game/content3_MP/Sound_Music/player/cue_bike_landing"));
    Add("Pad",TEXT("/Game/content0/sounds/sfxm_trampoline"));
}

void UTTDRideFX::YieldAudio()
{
    if (Voice.IsValid() && Voice->IsPlaying()) Voice->Stop();
    Voice.Reset();
}

void UTTDRideFX::Hear(const FAccent& E)
{
    if (!Bus || !GetWorld()->AllowAudioPlayback()) return;
    if (auto* Chaos=UTTDSound::Get(GetWorld()); Chaos && Chaos->HasGameplayVoice()) return;
    const FName Id=E.Name;
    const float Force=E.Power;
    FName Clip;
    float Gain=.43f,Pitch=1.f;
    if (Ride::IsLand(Id))
    {
        Clip="Land"; Gain=.19f+.62f*Force; Pitch=1.22f-.43f*Force;
        if (Id=="Snow") { Clip="Scuff"; Pitch=.82f; }
        if (Id=="Ice") { Clip="Clank"; Gain*=.6f; Pitch=1.65f; }
        if (Id=="Candy") { Clip="Pop"; Pitch=.93f; }
    }
    else if (Ride::IsSlip(Id))
    {
        Clip=Id=="Crumb" ? "Pop" : "Scuff";
        Gain=.07f+Force*.26f; Pitch=Id=="Powder" ? .79f : Id=="Frost" ? 1.65f : 1.12f;
    }
    else if (Id=="Ready") { Clip="Ratchet"; Gain=.32f; Pitch=1.48f; }
    else if (Id=="Jump") { Clip="Boing"; Pitch=1.28f; }
    else if (Id=="Frame") { Clip="Clank"; Pitch=.79f; Gain=.18f+Force*.32f; }
    else if (Id=="Head") { Clip="Clank"; Pitch=1.19f; Gain=.36f+Force*.36f; }
    else if (Id=="Body") { Clip="Thud"; Pitch=.88f; Gain=.23f+Force*.31f; }
    else if (Id=="Rush") { Clip="Rush"; Gain=.14f; Pitch=.92f; }
    else if (Id=="Check") { Clip="Bell"; Gain=.68f; }
    else if (Id=="Pad") { Clip="Pad"; Gain=.74f; }
    else if (Id=="Near") { Clip="Rush"; Gain=.33f; Pitch=1.52f; }
    else if (Id=="Ask") { Clip="Snap"; Gain=.25f; Pitch=.82f; }
    else if (Id=="Swap") { Clip="Ratchet"; Gain=.42f; Pitch=.86f; }
    else if (Id=="Finish") { Clip="Pop"; Gain=.76f; Pitch=.68f; }
    USoundBase* Sample=Samples.FindRef(Clip);
    if (!Sample) return;
    if (Voice.IsValid() && Voice->IsPlaying())
    {
        if (Ride::HoldVoice(Rank,E.Rank,VoiceUntil-Clock)) return;
        Voice->Stop();
    }
    UAudioComponent* Audio=UGameplayStatics::CreateSound2D(GetWorld(),Sample,Gain,Pitch,0.f,nullptr,false,true);
    if (!Audio) return;
    Audio->SoundClassOverride=Bus;
    Audio->SetUISound(false);
    if (Id=="Near" || Id=="Frame")
    {
        Audio->bAllowSpatialization=true;
        Audio->bOverrideAttenuation=true;
        Audio->AttenuationOverrides.bSpatialize=true;
        Audio->AttenuationOverrides.AttenuationShapeExtents=FVector(1600.);
        Audio->AttenuationOverrides.FalloffDistance=1200.f;
        Audio->SetWorldLocation(E.P);
    }
    Audio->Play(Clip=="Land" ? .2f : 0.f);
    Voice=Audio;
    VoiceUntil=Clock+(Id=="Check" ? .65f : .29f);
    Rank=E.Rank;
#if WITH_EDITOR
    if (FParse::Param(FCommandLine::Get(),TEXT("TTDRideFXTest")))
        UE_LOG(LogTemp,Display,TEXT("RideFX audio %s clip=%s playing=%d t=%.3f net=%d"),*Id.ToString(),
            *Clip.ToString(),Audio->IsPlaying(),Clock,int32(GetWorld()->GetNetMode()));
#endif
}
UStaticMeshComponent* UTTDRideFX::DrawBit(FVector P,FVector V,FVector Size,FLinearColor Color,
    float Life,float Gravity,float Spin,bool Cube)
{
    if (!Glow || !Ball || !Box || !Bike.IsValid()) return nullptr;
    FBit* Slot=Bits.FindByPredicate([](const FBit& B){return B.Age>=B.Life || !B.Mesh.IsValid();});
    if (!Slot)
    {
        if (Bits.Num()>=48) return nullptr;
        Slot=&Bits.AddDefaulted_GetRef();
    }
    auto* M=Slot->Mesh.Get();
    if (!M)
    {
        M=NewObject<UStaticMeshComponent>(Bike.Get(),NAME_None,RF_Transient);
        M->SetMobility(EComponentMobility::Movable);
        M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        M->SetGenerateOverlapEvents(false);
        M->SetCanEverAffectNavigation(false);
        M->SetCastShadow(false);
        M->MinDrawDistance=85.f;
        M->SetStaticMesh(Cube ? Box.Get() : Ball.Get());
        M->CreateDynamicMaterialInstance(0,Glow);
        M->RegisterComponent();
        Slot->Mesh=M;
    }
    *Slot={M,V,Size*.01,0,Life,Gravity,Spin};
    M->SetStaticMesh(Cube ? Box.Get() : Ball.Get());
    if (auto* Mat=Cast<UMaterialInstanceDynamic>(M->GetMaterial(0))) Mat->SetVectorParameterValue("Glow",Color);
    M->SetWorldTransform(FTransform(FRotator::ZeroRotator,P,Slot->Size));
    M->SetVisibility(true);
    return M;
}

void UTTDRideFX::Animate(float Dt)
{
    for (auto& B : Bits)
    {
        if (B.Age>=B.Life) continue;
        auto* M=B.Mesh.Get();
        if (!M) continue;
        B.Age+=Dt;
        if (B.Age>=B.Life) { M->SetVisibility(false); continue; }
        B.V.Z-=B.Gravity*Dt;
        FRotator Rotation=M->GetComponentRotation();
        Rotation.Yaw+=B.Spin*Dt;
        Rotation.Roll+=B.Spin*Dt*.65f;
        const double Scale=FMath::Min(1.f,(1.f-B.Age/B.Life)*1.65f);
        M->SetWorldTransform(FTransform(Rotation,M->GetComponentLocation()+B.V*Dt,B.Size*Scale));
    }
}

void UTTDRideFX::Paint(FName Cue,FVector P,float Power)
{
    const FVector F=Bike->GetActorForwardVector(), R=Bike->GetActorRightVector(), U=FVector::UpVector;
    const FVector Drift=Bike->GetVelocity().GetClampedToMaxSize(1600.);
    const FLinearColor Gold(3.2f,1.52f,.12f), Blue(.21f,1.45f,2.1f), Cream(1.7f,1.52f,1.05f), Pink(2.6f,.37f,.33f);
    FRandomStream Stream(int32(Clock*1000.f));
    auto Rand=[&](float Range){return Stream.FRandRange(-Range,Range);};
    auto Dash=[&](FVector Q,FVector V,FVector D,FLinearColor C,float Life,double Width)
    {
        if (auto* M=DrawBit(Q,V,FVector(D.Size(),Width,Width),C,Life,0,0,true))
            M->SetWorldRotation(D.Rotation());
    };
    if (Ride::IsLand(Cue) || Ride::IsSlip(Cue))
    {
        const bool bLand=Ride::IsLand(Cue);
        const bool bSweet=Cue=="Candy" || Cue=="Crumb";
        const bool bIce=Cue=="Ice" || Cue=="Frost";
        const bool bSnow=Cue=="Snow" || Cue=="Powder";
        const int32 Count=bLand ? 2+FMath::RoundToInt(10*Power) : 2+FMath::RoundToInt(3*Power);
        for (int32 I=0;I<Count;++I)
        {
            const float T=2.f*UE_PI*I/Count;
            const FVector Dir=bLand ? F*FMath::Cos(T)+R*FMath::Sin(T) :
                (F*(FVector::DotProduct(F,Drift)<0 ? 1. : -1.)+R*Rand(.75f)).GetSafeNormal();
            const auto C=bSweet ? (I%2 ? Pink : Gold) : bSnow ? FLinearColor(1.45f,1.65f,1.9f) :
                bIce ? Blue : FLinearColor(.74f,.59f,.42f);
            float Radius=(bLand ? 3.f : 2.8f)+Power*4+Rand(1.3f);
            DrawBit(P+Dir*5.+U*3.,Dir*(70+125*Power+Rand(28))+U*(45+72*Power+Rand(14)),
                FVector(Radius,Radius,Radius*(bIce?.52:1.)),C,.24f+Power*.12f+Rand(.04f),405,Rand(310),bSweet||bIce);
        }
    }
    else if (Cue=="Head")
    {
        // Keep both star silhouettes readable even with the side camera.
        APlayerCameraManager* Cam=UGameplayStatics::GetPlayerCameraManager(GetWorld(),0);
        const FRotationMatrix Axes(Cam ? Cam->GetCameraRotation() : F.Rotation());
        const FVector X=Axes.GetUnitAxis(EAxis::Y), Y=Axes.GetUnitAxis(EAxis::Z);
        for (int S : {-1,1})
        {
            const FVector Origin=P+U*29.+X*(S*15.)+Y*(S*4.);
            auto Vertex=[&](int I)
            {
                const double T=I*UE_DOUBLE_PI*.2+S*.19;
                return (X*FMath::Sin(T)+Y*FMath::Cos(T))*(I%2 ? 5. : 11.);
            };
            for (int I=0;I<10;++I)
            {
                const FVector A=Vertex(I), B=Vertex(I+1);
                Dash(Origin+(A+B)*.5,Drift*.55+U*38.+X*(S*28.),B-A,Gold,.43f,2.7);
            }
        }
    }
    else if (Cue=="Body" || Cue=="Frame")
    {
        for (int S : {-1,1}) for (int I=0;I<3;++I)
        {
            const FVector D=(R*S+U*(I*.7-.25)).GetSafeNormal();
            Dash(P+D*14.,D*148.,D*12.,Cue=="Frame" ? Gold : Cream,.21f,2.6);
        }
    }
    else if (Cue=="Ready" || Cue=="Pad")
    {
        const bool Pad=Cue=="Pad";
        for (int I=0;I<12;++I)
        {
            const float T=I*UE_PI/6;
            const FVector D=F*FMath::Cos(T)+R*FMath::Sin(T);
            if (!Pad && FMath::Abs(FMath::Sin(T))<.7f) continue;
            Dash(P+D*(Pad?26.:41.)+U*3.,Pad ? D*226.+U*9. : Drift+D*55.+U*42.,
                FVector::CrossProduct(U,D)*(Pad?17.:8.),Pad?Blue:Gold,Pad?.32f:.26f,2.8);
        }
    }
    else if (Cue=="Rush" || Cue=="Near")
    {
        const bool Near=Cue=="Near";
        if (Near && Power<.75f) return; // Meteor has its own trail and target decal.
        const FVector Dir=Near ? (P-Bike->GetActorLocation()).GetSafeNormal() : F;
        for (int S : {-1,1}) for (int I=0;I<2;++I)
            Dash(P+R*(S*(Near?18:46+I*6))+U*(I*11)+Dir*(I*25.),Near ? -Dir*400. : Drift*.63,
                Dir*(I?28:48),Near?Gold:Cream,.155f+I*.04f,1.5);
    }
    else if (Cue=="Finish")
    {
        const FLinearColor Colors[]={Gold,Blue,Pink,Cream};
        for (int S : {-1,1}) for (int I=0;I<20;++I)
            DrawBit(P+R*(S*124)+U*27.,R*S*(58+Rand(145))+U*(410+Rand(158))+F*Rand(140),
                FVector(10,4,1.4),Colors[I%4],1.25f+Rand(.18f),640,Rand(740),true);
    }
    else if (Cue=="Check" || Cue=="Jump" || Cue=="Ask" || Cue=="Swap")
    {
        const bool Jump=Cue=="Jump", Check=Cue=="Check";
        for (int S : {-1,1}) for (int I=0;I<7;++I)
        {
            const double T=I/6.;
            const FVector Side=R*S;
            const FVector Q=Jump ? P+F*(S*69.)+Side*38.+U*6. : P+Side*(Check?100.:51.)+U*(Check?18:98);
            const FVector D=Side*FMath::Cos(T*UE_DOUBLE_PI)+U*FMath::Sin(T*UE_DOUBLE_PI);
            const auto C=Check?Blue:Jump?Cream:Cue=="Ask"?Gold:(S<0?Pink:Blue);
            Dash(Q+D*(Jump?22.:30.),(Jump?D*120.:Drift*.72+Side*46.+U*(Check?240.:60.)),
                Check ? U*18. : (U*FMath::Cos(T*UE_DOUBLE_PI)-Side*FMath::Sin(T*UE_DOUBLE_PI))*10.,
                C,Check?.38f:.26f,3.);
        }
    }
}

#if WITH_EDITOR
#include "Tests/TTDRideFXTest.inl"
#endif
