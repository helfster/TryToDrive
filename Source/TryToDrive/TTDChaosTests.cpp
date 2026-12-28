#include "TTDChaosMode.h"
#include "TTDChaosEvents.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Components/BoxComponent.h"
#include "Engine/SkeletalMesh.h"
#include "PhysicsEngine/PhysicsAsset.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTTDChaosEventPoolTest, "TTD.Chaos.Events.ZoneFlags",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTTDChaosEventPoolTest::RunTest(const FString& Parameters)
{
    FTTDChaosZone Zone;
    const FName Ids[] = { TEXT("E01"),TEXT("E02"),TEXT("E03"),TEXT("E04") };
    bool* Enabled[] = { &Zone.bSaucer,&Zone.bAquarium,&Zone.bBubble,&Zone.bLava };
    bool* Solo[] = { &Zone.bSaucerSingleplayer,&Zone.bAquariumSingleplayer,&Zone.bBubbleSingleplayer,&Zone.bLavaSingleplayer };
    for (int32 Flags=0; Flags<256; ++Flags)
    {
        for (int32 I=0; I<4; ++I)
        {
            *Enabled[I] = !!(Flags & (1<<I));
            *Solo[I] = !!(Flags & (16<<I));
        }
        for (int32 I=0; I<4; ++I)
        {
            TestEqual(TEXT("Network flag"),Zone.Allowed(false).Contains(Ids[I]),*Enabled[I]);
            TestEqual(TEXT("Solo flag"),Zone.Allowed(true).Contains(Ids[I]),*Enabled[I] && *Solo[I]);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTTDChaosEventRulesTest, "TTD.Chaos.Events.Mechanics",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTTDChaosEventRulesTest::RunTest(const FString& Parameters)
{
    using namespace TTDChaosEvents;
    TestTrue(TEXT("Beam rim"),Captured(FVector(208,0,180),FVector::ZeroVector));
    TestFalse(TEXT("Escape"),Captured(FVector(209,0,0),FVector::ZeroVector));
    TestFalse(TEXT("Separate road"),Captured(FVector(0,0,200),FVector::ZeroVector));
    TestTrue(TEXT("Beam lifts"),Pull(0,0)>980 && Pull(0,-900)<=3080);
    TestEqual(TEXT("Height cap"),Pull(360,-300),0.f);
    TestTrue(TEXT("Gentle release"),Pull(310,0)<Pull(150,0));
    TestEqual(TEXT("Spilled"),Tank(0,.1f,0,330),0.f);
    TestTrue(TEXT("Water loss"),Tank(1,.1f,2,330)<1.f);
    TestTrue(TEXT("Recovery"),FMath::IsNearlyEqual(Tank(.5f,.1f,0,330),.50405f,.000001f));
    TestEqual(TEXT("Cannot farm refill at idle"),Tank(.5f,.1f,0,0),.5f);
    TestEqual(TEXT("No jitter at rest"),Rebound(94.f),0.f);
    TestTrue(TEXT("Bounce"),Rebound(480)>400.f);
    TestEqual(TEXT("Burst"),Rebound(970),-1.f);
    TestEqual(TEXT("Brake cannot prevent burst"),Land(-1.f,970.f,0.f,1.f),-1.f);
    TestEqual(TEXT("Moving bounce"),Land(465.f,405.f,300.f,0.f),465.f);
    TestEqual(TEXT("Braking cancels bounce"),Land(465.f,405.f,300.f,.5f),0.f);
    TestTrue(TEXT("Idle bounce loses energy"),Land(465.f,405.f,0.f,0.f)<405.f);
    TestTrue(TEXT("Wall keeps lateral motion"),Kick(FVector(1,0,0),FVector(-400,20,99),300).Equals(FVector(700,0,0)));
    TestEqual(TEXT("Warning"),LavaZ(100,3,16),100.f);
    TestEqual(TEXT("Rising"),LavaZ(100,8,16),180.f);
    TestEqual(TEXT("Config cap"),LavaZ(100,8,90),400.f);
    float Exposure = 0.f;
    TestFalse(TEXT("One hitch does not burn"),Burned(-2,1,Exposure));
    TestFalse(TEXT("Jumping clears contact"),Burned(1,.05f,Exposure));
    TestEqual(TEXT("Fresh landing"),Exposure,0.f);
    for (int32 I=0; I<6; ++I)
        TestFalse(TEXT("Time to jump"), Burned(-8,.1f,Exposure));
    TestTrue(TEXT("Wheels stayed submerged"),Burned(-8,.1f,Exposure));
    Exposure = 0.f;
    TestTrue(TEXT("Deep fall"),Burned(-38,.01f,Exposure));
    return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTTDChaosRigTest, "TTD.Chaos.Bike",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTTDChaosRigTest::RunTest(const FString& Parameters)
{
    const auto* Settings = GetDefault<UTTDChaosSettings>();
    for (int32 Code : {1,2,3,4,6,7})
    {
        const FName Id(*FString::Printf(TEXT("Z%02d"),Code));
        const auto Shape = Settings->ShapeFor(Id);
        TestEqual(TEXT("Shape"), int32(Shape.Code), Code);
        auto* Model = LoadObject<USkeletalMesh>(nullptr,*Shape.AssetPath());
        auto* Collision = LoadObject<UPhysicsAsset>(nullptr,*Shape.AssetPath(true));
        if (!TestNotNull(TEXT("Variant mesh"),Model) || !TestNotNull(TEXT("Variant PA"),Collision)) continue;
        TestTrue(TEXT("Physics bodies"),Collision->SkeletalBodySetups.Num()>=3);
        TestTrue(TEXT("Seats"),Model->FindSocket(TEXT("front_seat")) && Model->FindSocket(TEXT("rear_seat")));
        TestTrue(TEXT("Color slots"),Model->GetMaterials().Num()>=7);
        for (int32 I=0; I<2; ++I)
        {
            const float Radius = Shape.Radius(I,29);
            const FVector Hub = Model->GetComposedRefPoseMatrix(I ? TEXT("rear_wheel") : TEXT("front_wheel")).GetOrigin();
            TestTrue(TEXT("Axle order"),I ? Hub.X<-40 : Hub.X>40);
            TestTrue(TEXT("Tire meets road"),FMath::Abs(Hub.Z-Radius+28.29)<.12);
            if (Code==6)
            {
                TestTrue(TEXT("Oval rolls"), Radius>38 && Shape.Radius(I,29,HALF_PI)<31);
                TestTrue(TEXT("Half turn"), FMath::IsNearlyEqual(Radius, Shape.Radius(I,29,PI),0.001f));
            }
        }
    }
    FTTDChaosZone Zone;
    Zone.bBigFront = Zone.bBigRear = Zone.bLongFrame = Zone.bShortFrame = Zone.bOval = Zone.bBalls = true;
    Zone.bBigFrontSingleplayer = Zone.bBigRearSingleplayer = Zone.bLongFrameSingleplayer = false;
    Zone.bShortFrameSingleplayer = Zone.bOvalSingleplayer = Zone.bBallsSingleplayer = false;
    TestEqual(TEXT("Solo exclusions"), Zone.Allowed(true).Num(),6);
    TestEqual(TEXT("Host pool"), Zone.Allowed(false).Num(),12);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTTDChaosGateTest, "TTD.Chaos.Gates",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTTDChaosGateTest::RunTest(const FString& Parameters)
{
    auto* Box = NewObject<UBoxComponent>();
    Box->InitBoxExtent(FVector(30,75,60));
    const FTransform Pose(FRotator(0,45,0), FVector(9000,-2000,300), FVector(2,0.5,1));
    Box->SetWorldTransform(Pose);
    auto Crosses = [&](FVector From, FVector To) {
        return ATTDChaosTrigger::Crosses(*Box,Pose.TransformPosition(From),Pose.TransformPosition(To));
    };
    TestTrue(TEXT("Entry"),Crosses({45,0,0},{10,0,0}));
    TestTrue(TEXT("Fast pass"),Crosses({45,0,0},{-60,0,0}));
    TestFalse(TEXT("Leave"),Crosses({10,0,0},{-60,0,0}));
    TestFalse(TEXT("Outside"),Crosses({45,90,0},{-60,90,0}));
    TestFalse(TEXT("Teleport over"),Crosses({800,0,0},{-800,0,0}));
    TestTrue(TEXT("Land inside"),Crosses({1100,0,0},{0,0,0}));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTTDChaosSoloControls, "TTD.Chaos.Solo.Controls",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTTDChaosSoloControls::RunTest(const FString& Parameters)
{
    const auto Check = [this](float Turn, float Gas, float Brake, float NewTurn, float NewGas, float NewBrake)
    {
        const auto Axes = FTTDChaosInput::SwapAxes(Turn, Gas, Brake);
        TestEqual(TEXT("Pedals steer"), Axes.Turn, NewTurn);
        TestEqual(TEXT("Right accelerates"), Axes.Throttle, NewGas);
        TestEqual(TEXT("Left brakes"), Axes.Brake, NewBrake);
    };
    Check(0,0,0,0,0,0);
    Check(1,1,0,1,1,0);
    Check(-1,0,1,-1,0,1);
    Check(-0.25f,0.75f,0.25f,0.5f,0,0.25f);
    Check(0.5f,1,1,0,0.5f,0);
    Check(2,-1,1,-1,1,0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTTDChaosSoloSettings, "TTD.Chaos.Solo.Settings",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTTDChaosSoloSettings::RunTest(const FString& Parameters)
{
    auto* Config = NewObject<UTTDChaosSettings>();
    Config->Zones.Reset();
    FTTDChaosZone& Zone = Config->Zones.AddDefaulted_GetRef();
    Zone.bSaucer = Zone.bAquarium = Zone.bBubble = Zone.bLava = false;
    Zone.Id = TEXT("Solo");
    Zone.Checkpoints = {TEXT("checkpoint_1")};
    FString Error;
    for (int32 Flags = 0; Flags < 16; ++Flags)
    {
        Zone.bUmbrella = !!(Flags & 1);
        Zone.bMeteors = !!(Flags & 2);
        Zone.bUmbrellaSingleplayer = !!(Flags & 4);
        Zone.bMeteorsSingleplayer = !!(Flags & 8);
        TestEqual(TEXT("Only global toggles affect validation"), Config->Validate(Error), (Flags & 3) != 0);
        TestEqual(TEXT("Solo umbrella"), Zone.Allowed(true).Contains(TEXT("Z08")), (Flags & 5) == 5);
        TestEqual(TEXT("Solo meteors"), Zone.Allowed(true).Contains(TEXT("Z09")), (Flags & 10) == 10);
        TestEqual(TEXT("Coop umbrella"), Zone.Allowed(false).Contains(TEXT("Z08")), !!(Flags & 1));
        TestEqual(TEXT("Coop meteors"), Zone.Allowed(false).Contains(TEXT("Z09")), !!(Flags & 2));
    }
    const auto All = Config->TemporaryPool(false);
    TestEqual(TEXT("All temporary effects"), All.Num(), 11);
    for (FName Id : All)
    {
        const FName FlagName(*(FString(TEXT("bSolo")) + Id.ToString()));
        auto* Flag = FindFProperty<FBoolProperty>(Config->GetClass(), FlagName);
        if (!TestNotNull(TEXT("Singleplayer toggle exists"), Flag)) continue;
        Flag->SetPropertyValue_InContainer(Config, true);
        TestTrue(TEXT("Enabled for solo"), Config->TemporaryPool(true).Contains(Id));
        Flag->SetPropertyValue_InContainer(Config, false);
        TestFalse(TEXT("Disabled for solo"), Config->TemporaryPool(true).Contains(Id));
        TestTrue(TEXT("Coop unaffected"), Config->TemporaryPool(false) == All);
    }
    TestTrue(TEXT("All solo effects disabled"), Config->TemporaryPool(true).IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTTDChaosViewTest, "TTD.Chaos.Camera.Overhead",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTTDChaosViewTest::RunTest(const FString& Parameters)
{
    float Heading=37.f;
    for (int32 Angle=0; Angle<=360; ++Angle)
    {
        const FQuat Rotation=FRotator(Angle,37.,0).Quaternion();
        Heading=TTDTopHeading(Heading,Rotation.GetForwardVector(),Rotation.GetUpVector().Z,1.f/60.f);
        if (!TestTrue(TEXT("No heading reversal in somersault"), FMath::IsNearlyEqual(Heading,37.f,.01f))) return false;
    }
    const float Turn=TTDTopHeading(Heading,FVector::RightVector,1.,1.f/60.f);
    TestTrue(TEXT("Steering resumes gradually"), Turn>37.f && Turn<40.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTTDChaosCruiseTest, "TTD.Chaos.Cruise",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTTDChaosCruiseTest::RunTest(const FString& Parameters)
{
    TestTrue(TEXT("No auto start after load"), TTDWaitForForward(true,0.f));
    TestTrue(TEXT("Ignore idle axis noise"), TTDWaitForForward(true,.02f));
    TestFalse(TEXT("W starts cruise"), TTDWaitForForward(true,1.f));
    TestFalse(TEXT("Cruise stays on after release"), TTDWaitForForward(false,0.f));
    TestTrue(TEXT("20% more sensitive"),FMath::IsNearlyEqual(TTDSharpAxis(.135f),.6f,.0001f));
    TestEqual(TEXT("Sharp deadzone"), TTDSharpAxis(.04f), 0.f);
    TestEqual(TEXT("Sharp reaches full left early"), TTDSharpAxis(-.42f), -1.f);
    TestEqual(TEXT("Sharp reaches full right early"), TTDSharpAxis(.42f), 1.f);
    for (float Speed : {0.f, 950.f, 1100.f, 1250.f, 1500.f})
    {
        TestEqual(TEXT("Cruise at speed"), TTDCruiseThrottle(Speed, 0.f),
            Speed <= 950.f ? 1.f : Speed == 1100.f ? 0.5f : 0.f);
        TestEqual(TEXT("Brake wins"), TTDCruiseThrottle(Speed, 1.f), 0.f);
        TestEqual(TEXT("Analog brake wins"), TTDCruiseThrottle(Speed, 0.005f), 0.f);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTTDChaosTransitions, "TTD.Chaos.Transitions",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTTDChaosTransitions::RunTest(const FString& Parameters)
{
    FTTDChaosRun R;
    const FName A(TEXT("Lower")), B(TEXT("Upper"));
    R.Start(NAME_None, 0);
    TestTrue(TEXT("Initial draw"), R.Phase == ETTDPhase::Temporary && R.EndTime == 240);
    R.BeginRespawn(55);
    TestFalse(TEXT("Keep on restart"), R.FinishRespawn(NAME_None, 56));
    TestEqual(TEXT("Keep deadline"), R.EndTime, 240.);
    R.BeginRespawn(230);
    TestTrue(TEXT("Renew at warning"), R.FinishRespawn(NAME_None, 231));
    TestEqual(TEXT("New deadline"), R.EndTime, 471.);
    TestTrue(TEXT("Enter during warning"), R.Enter(A, 461));
    TestFalse(TEXT("No duplicate"), R.Enter(A, 463));
    TestTrue(TEXT("Delay"), R.Phase == ETTDPhase::ZoneDelay && !R.Advance(465.999));
    TestTrue(TEXT("Zone draw"), R.Advance(466) && R.EndTime == 1066);
    R.BeginRespawn(470);
    TestFalse(TEXT("Zone preserved"), R.FinishRespawn(A, 471));
    TestFalse(TEXT("No on-road draw"), R.Advance(1066));
    R.BeginRespawn(1067);
    TestTrue(TEXT("Zone reroll"), R.FinishRespawn(A, 1068) && R.EndTime == 1668);
    TestTrue(TEXT("Exit"), R.Enter(NAME_None, 1070) && R.Phase == ETTDPhase::Free);
    TestFalse(TEXT("Free until reset"), R.Advance(3000));
    TestTrue(TEXT("Next zone"), R.Enter(B, 3001));
    R.BeginRespawn(3002);
    TestFalse(TEXT("Freeze during recovery"), R.Advance(3007));
    TestTrue(TEXT("Recover inside zone"), R.FinishRespawn(B, 3008) && R.Phase == ETTDPhase::Zone);
    TestTrue(TEXT("Adjacent zone"), R.Enter(A, 3009) && R.Phase == ETTDPhase::ZoneDelay);
    R.Enter(NAME_None, 3011);
    R.BeginRespawn(3012);
    TestTrue(TEXT("Reset outside"), R.FinishRespawn(NAME_None, 3013) && R.EndTime == 3253);
    TestTrue(TEXT("Rotation at speed"), R.Advance(3253) && R.EndTime == 3493);
    R.BeginRespawn(3254);
    TestTrue(TEXT("New session in zone"), R.Start(A, 0) && !R.bRespawning && R.EndTime == 5);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTTDChaosDrawTest, "TTD.Chaos.Draw",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTTDChaosDrawTest::RunTest(const FString& Parameters)
{
    const FName A(TEXT("A")), B(TEXT("B")), C(TEXT("C")), D(TEXT("D"));
    FRandomStream Random(2026);
    FTTDRecentEffects Draw;
    TestTrue(TEXT("Empty"), Draw.Draw({}, Random).IsNone());
    Draw.Recent = {A,B,A};
    TestEqual(TEXT("Fallback uses last occurrence"), Draw.Draw({A,B}, Random), B);
    Draw.Recent = {A,B,C};
    TestEqual(TEXT("Fallback"), Draw.Draw({B,C,NAME_None,A,B}, Random), A);
    TestEqual(TEXT("New candidate"), Draw.Draw({C,A,D,B}, Random), D);
    const TArray<FName> Pool = {A,B,C,D,TEXT("E")};
    for (int32 I=0; I<128; ++I)
    {
        const auto History = Draw.Recent;
        FName Pick = Draw.Draw(Pool, Random);
        TestTrue(TEXT("Allowed outside history"), Pool.Contains(Pick) && !History.Contains(Pick) && Draw.Recent.Num()==3);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTTDChaosConfigTest, "TTD.Chaos.Zones",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTTDChaosConfigTest::RunTest(const FString& Parameters)
{
    auto* Defaults = GetDefault<UTTDChaosSettings>();
    FString Error;
    TestTrue(TEXT("Settings valid"), Defaults->Validate(Error));
    if (Defaults->Zones.IsEmpty()) { AddError(TEXT("No zones configured")); return false; }
    for (const auto& Z : Defaults->Zones)
        for (const FName Key : Z.Checkpoints)
            TestTrue(TEXT("Zone lookup"), Defaults->FindZone(Key) == &Z);
    auto* Config = NewObject<UTTDChaosSettings>();
    Config->Zones = Defaults->Zones;
    auto& Z = Config->Zones[0];
    Z.bBigFront = Z.bBigRear = Z.bLongFrame = Z.bShortFrame = Z.bOval = Z.bBalls = false;
    Z.bSaucer = Z.bAquarium = Z.bBubble = Z.bLava = false;
    Z.bUmbrella = Z.bMeteors = false;
    TestFalse(TEXT("Empty pool rejected"), Config->Validate(Error));
    Config->Zones[0].bUmbrella = true;
    if (Config->Zones[0].Checkpoints.IsEmpty()) return false;
    const FName Repeated = Config->Zones[0].Checkpoints[0];
    Config->Zones[0].Checkpoints.Add(Repeated);
    TestFalse(TEXT("Duplicates rejected"), Config->Validate(Error));
    return true;
}
#endif
