#include "../TTDRiderCollision.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTTDRiderContactTest, "TTD.Bike.RiderContact.Impulse",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTTDRiderContactTest::RunTest(const FString& Parameters)
{
    const FVector Wall(-1., 0., 0.);
    const FVector Velocity(600., 100., -50.);
    FTTDRiderImpact Impact;
    Impact.Consider(Wall, Velocity, true);
    TestTrue(TEXT("Rebound on the normal only"),
        (Velocity + Impact.DeltaVelocity).Equals(FVector(-120., 100., -50.), 0.001));
    Impact.Consider(Wall, Velocity, true);
    TestTrue(TEXT("Both riders at a wall give a single response"),
        Impact.DeltaVelocity.Equals(FVector(-720., 0., 0.), 0.001));
    Impact.Consider(FVector::UpVector, Velocity, true);
    TestTrue(TEXT("A weaker contact cannot displace the strongest one"), Impact.DeltaVelocity.X == -720.);
    FTTDRiderImpact Sustained;
    Sustained.Consider(Wall, Velocity, false);
    TestTrue(TEXT("Persistent contact cancels inward speed without a new launch"),
        !Sustained.bRebounded && Sustained.DeltaVelocity.Equals(FVector(-600., 0., 0.)));
    FTTDRiderImpact MovingWall;
    const FVector Surface(100., 0., 0.);
    MovingWall.Consider(Wall, Velocity - Surface, true);
    TestTrue(TEXT("Return speed is relative to the moving surface"),
        FMath::IsNearlyEqual((Velocity + MovingWall.DeltaVelocity - Surface).X,
                             -FTTDRiderImpact::Rebound(500.), 0.001));
    FTTDRiderImpact Free;
    Free.Consider(Wall, -Velocity, true);
    Free.Consider(Wall, FVector::ZeroVector, true);
    Free.Consider(Wall, FVector::UpVector, true);
    TestTrue(TEXT("Separating, idle and tangential motion do not kick"), Free.DeltaVelocity.IsZero());
    TestTrue(TEXT("High-speed rebound is bounded"), FTTDRiderImpact::Rebound(10000.) < 240.);
    return true;
}
#endif
