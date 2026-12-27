#include "TTDChaosMode.h"
#include "TTDChaosEvents.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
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
        const FVector Floater = Base + Turn.RotateVector(FVector(553,261*FMath::Sin(T*.83),235+18*FMath::Sin(T*2.7)));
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
        Glow({0,0,-49},{136,136,18},Aqua);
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

    void Aquarium(const FTTDEventCue& Cue,FVector P,FQuat Turn,FVector V,double T,double Age,float Dt)
    {
        const float Fill = Cue.Level*.01f;
        const FVector G = Turn.UnrotateVector((V-LastV)/FMath::Max(Dt,.001f));
        LocalG = FMath::VInterpTo(LocalG,G.GetClampedToMaxSize(1300),Dt,7.f);
        Tilt = FMath::RInterpTo(Tilt,TTDChaosEvents::Slosh(LocalG),Dt,5.f);
        LastV = V;
        const FTransform TankFrame(Turn,P+Turn.RotateVector(FVector(-154,0,63)));
        Basis = TankFrame;
        for (int32 I : {-1,1})
        {
            Rod({-13,25.*I,-36},{69,10.*I,-33},4.,Navy);
            Rod({18,26.*I,-36},{99,11.*I,6},4.,Navy);
        }
        Box({0,0,-36},{66,157,8},Navy);
        Box({0,0,-33},{65,156,3},ChaosVisualGold);
        Box({0,0,-29},{59,148,5},C(.72f,.42f,.17f));
        for (int32 I : {-1,1})
        {
            Box({30.*I,0,35},{4,158,5},Navy);
            Box({0,76.*I,35},{64,5,5},Navy);
            Box({0,76.*I,-2},{64,5,66},Coral);
            for (int32 J : {-1,1})
            {
                Box({29.*J,74.*I,1},{5,5,69},Navy);
                Box({30.*J,74.*I,34},{8,10,9},ChaosVisualGold);
            }
        }
        Part(EPart::Block,ESkin::Glass,{0,0,1},{61,150,67},C(.07f,.42f,.6f,.054f));
        const double Depth=12.+Fill*39.;
        const double WaterZ=Depth-27.;
        Part(EPart::Block,ESkin::Glass,{0,0,-27.+Depth*.5},{58,146,Depth},C(.003f,.245f,.44f,.24f));
        const FQuat WaterQ = FRotator(Tilt.Pitch*.7+2*FMath::Sin(T*2.7),0,Tilt.Roll*.58+2*FMath::Sin(T*3.1)).Quaternion();
        Part(EPart::Ball,ESkin::Glass,{0,0,WaterZ},{58,150,7},C(.09f,.64f,.8f,.46f),WaterQ);
        for (int32 I=0; I<10; ++I)
            Disk({-15.+(I%3)*14.,-62.+I*13.8,-25.},{10.,12.,6.},I%2?Snow:Coral);
        for (int32 Side : {-1,1})
        {
            for (int32 Stem=0; Stem<3; ++Stem)
            {
                const double X = -4.+Stem*5.;
                Part(EPart::Ball,ESkin::Paint,{X,Side*(62.-4.*Stem),-17.+Stem*3.},
                    {4.,7.,24.+Stem*6.},C(.025f,.48f,.19f),FRotator(0,0,Side*(14.*Stem-9.)).Quaternion());
            }
        }
        for (int32 I=0; I<9; ++I)
        {
            const double F = FMath::Frac(T*(.38+.02*I)+I*.36);
            Lens({-15.+I*3.,(I%2 ? 52. : -52.)+6.*FMath::Sin(I+T*3),-21.+F*(Depth-8)},
                FVector(3.+I%4),C(.68f,1.6f,2.f,.67f));
        }
        for (int32 I=0; I<12; ++I)
        {
            const double F=FMath::Clamp(Age*2.4,0.,1.);
            Part(EPart::Ball,ESkin::Glass,{-28.-F*(I+2)*5.,(I%2?1.:-1.)*(50.+F*I*5),34.+F*(100+I*6)-F*F*218.},
                 {4.,4.,8.},C(.05f,1.12f,2.4f,.78f),FQuat::Identity,Cue.Stage==1 && Age<.42);
        }
        const double Swim = T*(Fill<.33 ? 4.3 : 1.65);
        const double Direction=FMath::Clamp(3.0*FMath::Cos(Swim),-1.,1.);
        const double FishZ=FMath::Max(-13.,-24.+Depth*.48)+2.*FMath::Cos(Swim*2.);
        const auto FishTurn=FRotator(8*FMath::Sin(Swim*1.6),90.+90.*(1.-Direction),6.*FMath::Sin(Swim*2.));
        Basis = FTransform(Turn*FishTurn.Quaternion(),TankFrame.TransformPosition({0,35*FMath::Sin(Swim),FishZ}));
        auto Fish = [this](FVector Pos,FVector Size,FLinearColor Tint,double Pitch=0.)
        {
            Part(EPart::Ball,ESkin::Paint,Pos*1.27,Size*1.27,Tint,FRotator(Pitch,0,0).Quaternion());
        };
        Fish({0,0,0},{31,17,21},Coral);
        Fish({4,0,1},{10,18,21},Snow);
        Fish({9,0,1},{15,16,19},ChaosVisualGold);
        Fish({-8,0,1},{4,15,17},Snow);
        Fish({-3,0,10},{12,4,8},ChaosVisualGold,25);
        Fish({16,0,0},{3,6,3},Coral);
        for (int32 I : {-1,1})
        {
            Fish({9,7.*I,3},{8,4,9},Snow);
            Fish({10,9.*I,3},{5,3,6},Navy);
            Fish({11,10.4*I,4.4},FVector(1.7),Snow);
            Fish({-4,9.*I,-3},{10,4,7},ChaosVisualGold,30.+18.*FMath::Sin(T*8.));
            Fish({-18,2.5*FMath::Sin(Swim*6.),5.*I},{16,5,9},Coral,-28.*I);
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
        const FVector Radius(200.*(1.+Squash),170.*(1.+Squash),148.*(1.-Squash));
        Part(EPart::Ball,ESkin::Film,FVector::ZeroVector,Radius*(2*FMath::Max(.01,Scale)),Snow,FQuat::Identity,Scale>.01);
        for (int32 I=0; I<10; ++I)
        {
            const double A = .3*FMath::Sin(T*1.1)+I*.035;
            const double U = I<7 ? .72+A*.31 : .12+.06*I;
            const double V = FMath::Sqrt(1.-U*U);
            const FVector S = FVector(-.61*V,(I<7?-.79:.79)*V,U)*Radius*Scale;
            const double D=I==0 ? 13. : I==7 ? 8. : 3.2;
            Part(EPart::Ball,ESkin::Glass,S,FVector(D,D,D*1.6),C(.96f,1.26f,1.52f,.81f),FQuat::Identity,Scale>.15);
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
                    J%2 ? C(7.f,.94f,.035f) : C(6.f,.34f,.018f),Q,Crack.bOnRoad);
                From=End;
            }
            const double Burst=FMath::Frac(Life*4.);
            const FVector FlamePoint=Crack.Point+FVector(8.*FMath::Sin(T*6.+I),0,11.+Burst*106.);
            Part(EPart::Ball,ESkin::Glow,FlamePoint,{6.,6.,14.},C(7.f,1.8f,.05f),FQuat::Identity,Crack.bOnRoad);
        }
    }

    void Lava(AActor* Vehicle,const FTTDEventCue& Cue,FVector P,double T,float Age)
    {
        const double Z = TTDChaosEvents::LavaZ(float(Cue.Mark.Z),Age,Cue.Value);
        // Keep the material stationary between checkpoints, including on steep climbs.
        const FVector Center(Cue.Mark.X,Cue.Mark.Y,Z);
        Basis=FTransform::Identity;
        Part(EPart::Plane,ESkin::Lava,Center,FVector(36000,36000,1),Coral);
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
                I%3 ? C(6,.51f,.015f) : C(9,3.8f,.11f));
        }
        for (int32 I=0; I<11; ++I)
        {
            const double F=FMath::Frac(T*.45+I*.245);
            const FVector Offset=Circle(I*2.4)*(235.+(I%5)*150.);
            const double R = 44.+24.*FMath::Sin(I+T*3.);
            const FVector Point=Floor+Offset+FVector(0,0,180.*F*(1.-F)-29.);
            Glow(Point,FVector(R,R,R*.75),C(4.5f,.39f,.016f));
            Disk(Point+FVector(0,0,R*.27),FVector(R*.72,R*.82,R*.32),C(.095f,.023f,.019f));
        }
        Illuminate(P+FVector(0,0,6),C(1,.125f,.004f),float((18000.+3500.*FMath::Sin(T*11.))*Heat));
    }
};

void ATTDChaosManager::RemoveEventDisplay()
{
    if (!EventDisplay) return;
    for (auto M : EventDisplay->Parts) if (M.IsValid()) M->DestroyComponent();
    if (EventDisplay->Light.IsValid()) EventDisplay->Light->DestroyComponent();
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
    if (Active==TEXT("E02")) D.Aquarium(Cue,P,Turn,V,T,Age,DeltaSeconds);
    if (Active==TEXT("E03")) D.Bubble(Cue,P,Turn,T,Age);
    if (Active==TEXT("E04")) D.Lava(Bike.Get(),Cue,P,T,Age);
#if WITH_EDITOR && TT_ENABLE_PRACTICE
    if (bNew) UE_LOG(LogTemp,Display,TEXT("Chaos event visual %s net=%d parts=%d serial=%d"),
        *Active.ToString(),int32(GetNetMode()),D.Parts.Num(),Cue.Serial);
#endif
}
