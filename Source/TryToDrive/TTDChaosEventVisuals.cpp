#include "TTDChaosMode.h"
#include "TTDChaosEvents.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
enum class ESkin : uint8 { Paint, Glass, Film, Glow, Lava, Beam };
enum class EPart : uint8 { Ball, Block, Post, Cone, Plane };

FLinearColor C(float R,float G,float B,float A=1.f) { return FLinearColor(R,G,B,A); }
const FLinearColor Navy = C(.024f,.046f,.10f);
const FLinearColor Coral = C(.96f,.115f,.035f);
const FLinearColor Aqua = C(.10f,3.8f,2.1f);
const FLinearColor ChaosVisualGold = C(1.f,.48f,.055f);
const FLinearColor Snow = C(.98f,.95f,.84f);
const FLinearColor GlassBlue = C(.23f,.84f,1.3f,.145f);

FVector Circle(double Angle)
{
    return FVector(FMath::Cos(Angle),FMath::Sin(Angle),0);
}
}

// A local model built once per effect. Positions are in centimetres. Slots stay
// in the same order each frame, including hidden droplets and burst fragments.
struct FTTDEventDisplay
{
    AActor* Owner;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Parts;
    TWeakObjectPtr<UPointLightComponent> Light;
    int32 Cursor = 0;
    double Spin = 0.;
    TArray<TWeakObjectPtr<UMeshComponent>> Ocean;
    TWeakObjectPtr<USkeletalMeshComponent> Riders[2];
    FVector LastV;
    FVector LocalG = FVector::ZeroVector;
    FRotator Tilt = FRotator::ZeroRotator;
    FTransform Basis = FTransform::Identity;
    explicit FTTDEventDisplay(AActor* InOwner,FVector V):Owner(InOwner),LastV(V) {}

    UStaticMeshComponent* Model(EPart Kind, ESkin Skin, FLinearColor Color)
    {
        const int32 Index = Cursor++;
        if (Parts.IsValidIndex(Index)) return Parts[Index].Get();
        static const TCHAR* Shapes[] = { TEXT("Sphere"),TEXT("Cube"),TEXT("Cylinder"),TEXT("Cone"),TEXT("Plane") };
        static const TCHAR* Names[] = { TEXT("M_EventPaint"),TEXT("M_EventGlass"),TEXT("M_EventFilm"),
            TEXT("M_ChaosGlow"),TEXT("M_EventLava"),TEXT("M_EventBeam") };
        const TCHAR* Name = Names[int32(Skin)];
        const TCHAR* Shape = Shapes[int32(Kind)];
        const FString ModelPath = FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"),Shape,Shape);
        const FString SkinPath = FString::Printf(TEXT("/Game/content0/worlds/overworld_chaos/%s.%s"),Name,Name);
        auto* Mesh = LoadObject<UStaticMesh>(nullptr,*ModelPath);
        auto* Mat = LoadObject<UMaterialInterface>(nullptr,*SkinPath);
        if (!Mesh || !Mat)
        {
            UE_LOG(LogTemp,Error,TEXT("Chaos event missing art %s %s"),Shape,Name);
            Parts.AddDefaulted();
            return nullptr;
        }
        auto* M = NewObject<UStaticMeshComponent>(Owner,NAME_None,RF_Transient);
        M->SetMobility(EComponentMobility::Movable);
        M->SetGenerateOverlapEvents(false);
        M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        M->SetCanEverAffectNavigation(false);
        M->SetCastShadow(false);
        M->SetStaticMesh(Mesh);
        M->SetMaterial(0,Mat);
        if (Skin==ESkin::Paint || Skin==ESkin::Glass || Skin==ESkin::Glow)
        {
            if (auto* MID = M->CreateDynamicMaterialInstance(0))
            {
                MID->SetVectorParameterValue(Skin==ESkin::Glow ? TEXT("Glow") : TEXT("Tint"),Color);
                if (Skin==ESkin::Glass) MID->SetScalarParameterValue(TEXT("Alpha"),Color.A);
            }
        }
        M->RegisterComponent();
        Parts.Add(M);
        return M;
    }

    void Part(EPart Kind,ESkin Skin,FVector P,FVector Diameter,FLinearColor Color,
              FQuat Q=FQuat::Identity,bool bVisible=true)
    {
        auto* M = Model(Kind,Skin,Color);
        if (!M) return;
        M->SetVisibility(bVisible);
        if (!bVisible) return;
        M->SetWorldTransform(FTransform(Basis.GetRotation()*Q,Basis.TransformPosition(P),Diameter*.01));
    }
    void Disk(FVector P,FVector D,FLinearColor Tint) { Part(EPart::Ball,ESkin::Paint,P,D,Tint); }
    void Lens(FVector P,FVector D,FLinearColor Tint) { Part(EPart::Ball,ESkin::Glass,P,D,Tint); }
    void Glow(FVector P,FVector D,FLinearColor Tint) { Part(EPart::Ball,ESkin::Glow,P,D,Tint); }
    void Box(FVector P,FVector D,FLinearColor Tint) { Part(EPart::Block,ESkin::Paint,P,D,Tint); }
    void Rod(FVector A,FVector B,double Width,FLinearColor Tint)
    {
        Part(EPart::Post,ESkin::Paint,(A+B)*.5,FVector(Width,Width,(A-B).Size()),Tint,
            FRotationMatrix::MakeFromZ(B-A).ToQuat());
    }
    void Illuminate(FVector P, FLinearColor Tint, float Strength)
    {
        if (!Light.IsValid())
        {
            auto* L = NewObject<UPointLightComponent>(Owner,NAME_None,RF_Transient);
            L->SetMobility(EComponentMobility::Movable);
            L->SetCastShadows(false);
            L->SetAttenuationRadius(600.f);
            L->SetLightColor(Tint);
            L->RegisterComponent();
            Light = L;
        }
        Light->SetWorldLocation(P);
        Light->SetIntensity(Strength);
    }

    void Saucer(AActor* Vehicle,const FTTDEventCue& Cue,FVector P,FQuat Turn,double T,double Age)
    {
        const bool Grab = Cue.Stage==1;
        const bool Alert = Cue.Stage==0;
        const FVector Aim = Grab ? P : FVector(Cue.Mark);
        const FVector Base = Grab || Alert ? Aim : P;
        const FVector Floater = Base + Turn.RotateVector(FVector(706,310+86*FMath::Sin(T*.83),323+19*FMath::Sin(T*2.7)));
        const FQuat TiltUfo = Turn * FRotator(22,0,8*FMath::Sin(T*2.)).Quaternion();
        Basis = FTransform(TiltUfo,Floater);
        Disk({0,0,0},{390,390,63},Navy);
        Disk({0,0,10},{388,388,31},Coral);
        Disk({0,0,24},{304,304,58},C(.13f,.24f,.38f));
        Disk({0,0,47},{202,202,28},Navy);
        Disk({0,0,-18},{260,260,40},Coral);
        Disk({0,0,-36},{169,169,22},Navy);
        Lens({0,0,63},{186,186,164},GlassBlue);
        Disk({-15,0,85},{68,73,71},C(.34f,.93f,.094f));
        for (int32 I : {-1,1})
        {
            Disk({-44,16.*I,90},{14,21,28},Navy);
            Glow({-50,16.*I+2.,96},{5,6,6},Snow);
            Rod({-10,15.*I,102},{-10,30.*I,128},3.,Navy);
            Glow({-10,30.*I,128},FVector(8),Aqua);
        }
        for (int32 I=0; I<12; ++I)
        {
            const FVector Offset = Circle(I*PI/6+T*.82)*174.-FVector(0,0,11);
            Disk(Offset,{38,38,26},Navy);
            Glow(Offset-FVector(0,0,5),{29,29,25},I%3 ? Aqua : C(5,2,.14f));
        }
        // Three swept fins, rotating turbine petals and a suspended pickup magnet.
        for (int32 I=0; I<3; ++I)
        {
            const double A = I*2.*PI/3. + T*.38;
            const FVector Side = Circle(A), Tangent = Circle(A+PI*.5);
            const FQuat Q = FRotator(0,FMath::RadiansToDegrees(A)-28.,-16).Quaternion();
            const FVector Fin = Side*183. - Tangent*23. + FVector(0,0,9);
            Part(EPart::Block,ESkin::Paint,Fin,{86,37,17},Coral,Q);
            Part(EPart::Ball,ESkin::Paint,Fin+Side*27.,{71,48,41},Navy,Q);
            Part(EPart::Ball,ESkin::Glow,Fin+Side*30.-FVector(0,0,14),{48,34,26},Aqua,Q);
            Rod(Fin+Side*27.,Fin+Side*42.+FVector(0,0,39),6.,Snow);
            Glow(Fin+Side*42.+FVector(0,0,39),FVector(15),C(4,.48f,.05f));
        }
        for (int32 I=0;I<8;++I)
        {
            const double A = I*PI/4.-T*1.17;
            const FQuat Q=FRotator(-13,FMath::RadiansToDegrees(A)+18,0).Quaternion();
            Part(EPart::Block,ESkin::Paint,Circle(A)*113.-FVector(0,0,35),{80,33,12},I%2?Snow:Coral,Q);
        }
        for (int32 I : {-1,1})
        {
            const FVector Claw(0,I*65.,-54.-(Grab?16:0));
            Rod({0,31.*I,-30},Claw,11.,Navy);
            Rod(Claw,Claw+FVector(0,-16.*I,-16),9.,ChaosVisualGold);
        }
        Glow({0,0,-49},{120,120,18},Aqua);
        const FVector Apex = Basis.TransformPosition(FVector(0,0,-46));
        Basis = FTransform::Identity;
        FVector Foot = Aim-FVector(0,0,27);
        FHitResult Floor;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(BeamTarget),false,Owner);
        Params.AddIgnoredActor(Vehicle);
        if ((Grab || Alert) && Owner->GetWorld()->LineTraceSingleByChannel(Floor,Aim+FVector(0,0,20),
            Aim-FVector(0,0,620),ECC_Visibility,Params)) Foot = Floor.ImpactPoint+FVector(0,0,5);
        const FVector Ray = Apex-Foot;
        const double Width = Grab ? 412 : 170;
        Part(EPart::Cone, ESkin::Beam, (Apex+Foot)*.5, {Width,Width,Ray.Size()},Aqua,
            FRotationMatrix::MakeFromZ(Ray).ToQuat(), Grab || Alert);
        for (int32 I=0; I<24; ++I)
        {
            const double A = I*PI/12 + T*.7;
            Part(EPart::Ball,ESkin::Glow,Foot+Circle(A)*208.,FVector(9,47,5),
                I%3 ? Aqua : C(6,3,.18f),FRotator(0,FMath::RadiansToDegrees(A),0).Quaternion(),Alert || Grab);
        }
        for (int32 I=0; I<14; ++I)
        {
            const double F = FMath::Frac(Age*(Grab ? 1.5 : .6)+I*.167);
            const FVector Dot = Foot+Ray*F+Circle(T*3+I*2.4)*(1.-F)*Width*.36;
            Part(EPart::Ball,ESkin::Glow,Dot,{5,5,16},Aqua,FQuat::Identity,Grab || Alert);
        }
        Illuminate(Foot+FVector(0,0,120),C(.04f,1,.46f),Grab ? 58000 : Alert ? 16000 : 0);
    }

    void Pitchers(APawn* Bike,const FTTDEventCue& Cue,FQuat Turn,FVector V,double T,double Age,float Dt)
    {
        const double Fill = Cue.Level*.01;
        const FVector G = Turn.UnrotateVector((V-LastV)/FMath::Max(Dt,.001f));
        LocalG = FMath::VInterpTo(LocalG,G.GetClampedToMaxSize(1300),Dt,7.f);
        Tilt = FMath::RInterpTo(Tilt,TTDChaosEvents::Slosh(LocalG),Dt,5.f);
        LastV = V;
        if (!Riders[0].IsValid() || !Riders[1].IsValid())
        {
            TInlineComponentArray<USkeletalMeshComponent*> Meshes;
            Bike->GetComponents(Meshes);
            for (auto* Rider : Meshes)
            {
                if (Rider->GetFName()==TEXT("stylized_man_front")) Riders[0]=Rider;
                if (Rider->GetFName()==TEXT("stylized_man_rear")) Riders[1]=Rider;
            }
        }
        for (int32 I=0;I<2;++I)
        {
            auto* Rider=Riders[I].Get();
            // The base follows the animated crown, the water lags behind the jar.
            if (!Rider) continue;
            const int32 Begin = Cursor;
            const FVector Crown=Rider->GetSocketLocation(TEXT("HeadTop_End"));
            Basis=FTransform(Turn,Crown+Turn.GetUpVector()*2.);
            const double Side=I ? -1. : 1.;
            const FLinearColor Band=I?Coral:ChaosVisualGold;
            Part(EPart::Post,ESkin::Paint,{0,0,1},{29,29,4},Navy);
            Part(EPart::Post,ESkin::Paint,{0,0,4},{32,32,3},Band);
            Lens({0,0,19},{39,39,39},C(.37f,.87f,1.08f,.18f));
            Part(EPart::Post,ESkin::Glass,{0,0,34},{24,24,12},GlassBlue);
            Part(EPart::Post,ESkin::Paint,{0,0,40},{28,28,3},Band);
            Part(EPart::Post,ESkin::Paint,{0,0,41.6},{22,22,.55},Navy);
            Part(EPart::Block,ESkin::Paint,{0,-13.*Side,41},{10,10,3},Band,FRotator(0,0,Side*22).Quaternion());
            FVector H(0,Side*10.,34);
            for (int32 J=1;J<=7;++J)
            {
                const double A=PI*J/7.;
                const FVector Next(0,Side*(11.+17.*FMath::Sin(A)),24.+10.*FMath::Cos(A));
                Rod(H,Next,3.8,Band);
                H=Next;
            }
            const double Surface=5.+Fill*26.;
            const double Radius=FMath::Sqrt(FMath::Max(1.,18.5*18.5-FMath::Square(Surface-19.)));
            const FQuat Wave=(Tilt+FRotator(2.4*FMath::Sin(T*3.2+I),0,3.1*FMath::Sin(T*4+I))).Quaternion();
            // Five horizontal slices fill the round belly, a tilted meniscus rides on top.
            for (int32 J=0;J<5;++J)
            {
                const double Z=5.+(J+.5)*Fill*5.2;
                const double D=2.*FMath::Sqrt(FMath::Max(1.,18.*18.-FMath::Square(Z-19.)));
                Part(EPart::Post,ESkin::Glass,{0,0,Z},{D,D,Fill*5.2+.18},C(.008f,.33f,1.12f,.72f),FQuat::Identity,Fill>.01);
            }
            Part(EPart::Ball,ESkin::Glass,{0,0,Surface},{2*Radius,2*Radius,3.8},C(.15f,1.12f,1.45f,.91f),Wave,Fill>.01);
            for (int32 J=0;J<5;++J)
            {
                const FVector Rim=Wave.RotateVector(Circle(T*1.3+J*.6)*Radius*.82);
                Glow(Rim+FVector(0,0,Surface+1.),FVector(2.4),C(.65f,1.36f,1.65f));
                const double U=FMath::Clamp(Age*1.7-J*.065,0.,1.);
                const FVector Drop=Circle(J*2.4+I)*(16.+27.*U)+FVector(0,0,39.+53.*U-115.*U*U);
                Part(EPart::Ball,ESkin::Glass,Drop,{4,4,7},C(.03f,.64f,1.66f,.84f),FQuat::Identity,Cue.Stage==1 && U>0 && U<1);
            }
            if (Rider->bHiddenInGame || !Rider->IsVisible())
                for (int32 J=Begin;J<Cursor;++J) if (Parts[J].IsValid()) Parts[J]->SetVisibility(false);
        }
    }

    void Bubble(const FTTDEventCue& Cue,FVector P,FQuat Turn,double T,double Age)
    {
        const bool Burst=Cue.Stage==2;
        const double F = FMath::Clamp(Age/.64,0.,1.);
        const double Squash=Cue.Stage==1 ? FMath::Sin(F*PI*3)*FMath::Exp(-5.*F)*.25 : 0.;
        const double Scale=Burst ? FMath::Clamp((Age-3.)*2.,0.,1.) : 1.;
        const FVector Center = P+FVector(0,0,89);
        Basis=FTransform(Turn,Center);
        const FVector Radius(186.*(1.+Squash),176.*(1.+Squash),158.*(1.-Squash));
        const FQuat Roll(FVector::RightVector,Spin);
        Part(EPart::Ball,ESkin::Film,FVector::ZeroVector,Radius*(2*FMath::Max(.01,Scale)),Snow,Roll,Scale>.01);
        Part(EPart::Ball,ESkin::Glass,FVector::ZeroVector,Radius*(1.73*FMath::Max(.01,Scale)),C(.26f,.73f,1.f,.052f),Roll,Scale>.01);
        for (int32 I=0; I<28; ++I)
        {
            const FVector N=Roll.RotateVector(FVector(FMath::Cos(I*PI/7.)*.79,I<14 ? .613 : -.613,FMath::Sin(I*PI/7.)*.79));
            const FQuat Face=FRotationMatrix::MakeFromZ(N).ToQuat();
            Part(EPart::Post,ESkin::Glass,N*Radius*(.931*Scale),{3.4,3.4,23.},C(.33f,.92f,1.17f,.63f),Face,Scale>.15);
            Part(EPart::Ball,ESkin::Paint,N*Radius*Scale,{8,8,4},I%2 ? Coral:ChaosVisualGold,Face,Scale>.15);
        }
        Basis=FTransform::Identity;
        for (int32 I=0; I<22; ++I)
        {
            const FVector Dir=Circle(2.4*I);
            const FVector Point=FVector(Cue.Mark)+Dir*(117.+F*(75.+I*6.))+FVector(0,0,100*FMath::Sin(I*1.9)+F*260.-F*F*235.);
            Part(EPart::Ball,ESkin::Glass,Point,FVector((1.-F)*(8.+I%5*5)),
                I%2 ? C(1.6f,.37f,1.12f,.62f) : C(.15f,1.6f,1.87f,.62f),FQuat::Identity,F<1. && (Burst || Cue.Stage==1));
        }
    }

    struct FFissure
    {
        FVector Point = FVector::ZeroVector;
        FVector N = FVector::UpVector;
        double Born = -100.;
        bool bOnRoad = false;
    };
    FFissure Fissures[9];

    void Cracks(AActor* Vehicle,FVector P,FQuat Turn,double T,double Heat)
    {
        // Anchor each short fissure to a surface. Never draw across the gap between platforms.
        for (int32 I=0; I<9; ++I)
        {
            FFissure& Crack = Fissures[I];
            const bool bNew = Crack.Born<0.;
            if (bNew || T-Crack.Born>2.6 || FVector::DistSquared2D(P,Crack.Point)>FMath::Square(1650.))
            {
                const double X = -120.+I*151.;
                const double Y = ((I%2) ? 1. : -1.)*(92.+(I%3)*78.);
                const FVector Test = P+Turn.RotateVector(FVector(X,Y,0));
                FHitResult Hit;
                Crack.Born = T-(bNew ? I*.235 : 0.);
                Crack.bOnRoad=Owner->GetWorld()->LineTraceSingleByChannel(Hit,Test+FVector(0,0,95),Test-FVector(0,0,245),
                    ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(HeatCracks),false,Vehicle)) && Hit.ImpactNormal.Z>.66;
                Crack.Point=Crack.bOnRoad ? Hit.ImpactPoint+Hit.ImpactNormal*2.6 : Test;
                Crack.N=Crack.bOnRoad ? Hit.ImpactNormal : FVector::UpVector;
            }
            const double Life=FMath::Clamp((T-Crack.Born)/2.6,0.,1.);
            const double Flame=FMath::Max(.01,FMath::Sin(PI*Life))*(.5+Heat*.5);
            const FQuat Ground=FRotationMatrix::MakeFromZ(Crack.N).ToQuat();
            FVector From=Crack.Point;
            for (int32 J=0; J<5; ++J)
            {
                const double A=I*2.4+(J%2 ? .59 : -.58)+.14*J;
                const double Length=24.+(I+J*2)%5*5.;
                const FVector End=From+Ground.RotateVector(Circle(A))*Length;
                const FQuat Q=Ground*FRotator(0,FMath::RadiansToDegrees(A),0).Quaternion();
                Part(EPart::Block,ESkin::Glow,(From+End)*.5,{Length+1.,(4.+(J%3)*2.)*Flame,1.3},
                    J%2 ? C(1.45f,.32f,.048f) : C(.85f,.14f,.02f),Q,Crack.bOnRoad);
                From=End;
            }
            const double Burst=FMath::Frac(Life*4.);
            const FVector FlamePoint=Crack.Point+FVector(8.*FMath::Sin(T*6.+I),0,11.+Burst*106.);
            Part(EPart::Ball,ESkin::Glow,FlamePoint,{6.,6.,14.},C(1.74f,.52f,.05f),FQuat::Identity,Crack.bOnRoad);
        }
    }

    void Lava(AActor* Vehicle,const FTTDEventCue& Cue,FVector P,double T,float Age)
    {
        const double Z = TTDChaosEvents::LavaZ(float(Cue.Mark.Z),Age,Cue.Value);
        // Keep the material stationary between checkpoints, including on steep climbs.
        const FVector Center(Cue.Mark.X,Cue.Mark.Y,Z);
        Basis=FTransform::Identity;
        Part(EPart::Plane,ESkin::Lava,Center,FVector(360000,360000,1),Coral);
        const FVector Floor(P.X,P.Y,Z);
        const double Heat=FMath::Clamp(1.-(P.Z-Z)/500.,0.,1.);
        Cracks(Vehicle,P,FRotator(0,Vehicle->GetActorRotation().Yaw,0).Quaternion(),T,Heat);
        for (int32 I=0; I<26; ++I)
        {
            const double F=FMath::Frac(T*(.28+I%6*.09)+I*.163);
            const FVector Offset = Circle(I*2.39996)*(176.+(I%9)*84.);
            const double Size=6.+I%4*3.;
            const FVector Ember = Floor+Offset+FVector(51.*FMath::Sin(T*2.+I),39.*FMath::Cos(T*2.+I),F*(460.+I%7*85.));
            Part(EPart::Ball,ESkin::Glow,Ember,FVector(Size,Size,Size*1.6)*(1.-F*.88),
                I%3 ? C(1.25f,.19f,.025f) : C(1.98f,.54f,.07f));
        }
        for (int32 I=0; I<11; ++I)
        {
            const double F=FMath::Frac(T*.45+I*.245);
            const FVector Offset=Circle(I*2.4)*(235.+(I%5)*150.);
            const double R = 44.+24.*FMath::Sin(I+T*3.);
            const FVector Point=Floor+Offset+FVector(0,0,180.*F*(1.-F)-29.);
            Glow(Point,FVector(R,R,R*.75),C(1.18f,.22f,.022f));
            Disk(Point+FVector(0,0,R*.27),FVector(R*.72,R*.82,R*.32),C(.095f,.023f,.019f));
        }
        Illuminate(P+FVector(0,0,6),C(1,.125f,.004f),float((7500.+500.*FMath::Sin(T*2.))*Heat));
    }
};

void ATTDChaosManager::RemoveEventDisplay()
{
    if (!EventDisplay) return;
    for (auto M : EventDisplay->Parts) if (M.IsValid()) M->DestroyComponent();
    if (EventDisplay->Light.IsValid()) EventDisplay->Light->DestroyComponent();
    for (auto Mesh : EventDisplay->Ocean) if (Mesh.IsValid()) Mesh->SetVisibility(true);
    EventDisplay.Reset();
}

void ATTDChaosManager::DrawEvent(float DeltaSeconds)
{
    const FVector P=Bike->GetActorLocation();
    const FVector V=Bike->GetVelocity();
    const FQuat Turn=Bike->GetActorQuat();
    const double T = ServerTime();
    const float Age = FMath::Max(0.f,float(T)-Cue.Since);
    const bool bNew = !EventDisplay;
    if (bNew) EventDisplay=MakeShared<FTTDEventDisplay>(this,V);
    auto& D=*EventDisplay;
    D.Cursor=0;
    if (Active==TEXT("E01")) D.Saucer(Bike.Get(),Cue,P,FRotator(0,Turn.Rotator().Yaw,0).Quaternion(),T,Age);
    if (Active==TEXT("E02")) D.Pitchers(Bike.Get(),Cue,Turn,V,T,Age,DeltaSeconds);
    if (Active==TEXT("E03"))
    {
        D.Spin = FMath::Fmod(D.Spin + FVector::DotProduct(V,Turn.GetForwardVector())*DeltaSeconds/173.,2.*PI);
        D.Bubble(Cue,P,Turn,T,Age);
    }
    if (Active==TEXT("E04") && bNew)
    {
        for (TActorIterator<AActor> It(GetWorld()); It; ++It)
        {
            if (It->GetClass()->GetFName()!=TEXT("BP_CartoonWater_Ocean_C")) continue;
            TInlineComponentArray<UMeshComponent*> Meshes;
            It->GetComponents(Meshes);
            for (auto* M : Meshes)
                if (M && M->IsVisible()) { D.Ocean.Add(M); M->SetVisibility(false); }
        }
    }
    if (Active==TEXT("E04")) D.Lava(Bike.Get(),Cue,P,T,Age);
#if WITH_EDITOR && TT_ENABLE_PRACTICE
    if (bNew) UE_LOG(LogTemp,Display,TEXT("Chaos event visual %s net=%d parts=%d serial=%d"),
        *Active.ToString(),int32(GetNetMode()),D.Parts.Num(),Cue.Serial);
#endif
}
