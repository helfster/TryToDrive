#include "../TTDDiagnosticValues.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include <limits>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTTDDiagnosticRowTest, "TTD.Diagnostics.Row",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTTDDiagnosticRowTest::RunTest(const FString& Parameters)
{
    using namespace TTDDiagnostic;
    TStringBuilder<512> Row;
    Row.Append(TEXT("sample"));
    AppendField(Row, TEXT("key,\"a\""));
    AppendMeasurements(Row, {1.25, std::numeric_limits<double>::quiet_NaN()});
    TestEqual(TEXT("Quoted field, nonfinite value, ten empty slots"), FString(Row.ToString()),
              FString(TEXT("sample,\"key,\"\"a\"\"\",1.2500,0.0000,,,,,,,,,,\n")));
    Row.Reset();
    AppendMeasurements(Row, {});
    TestEqual(TEXT("Twelve empty slots"), FString(Row.ToString()), FString(TEXT(",,,,,,,,,,,,\n")));
    Row.Reset();
    AppendMeasurements(Row, {1,2,3,4,5,6,7,8,9,10,11,12});
    TestTrue(TEXT("Last measurement has its own slot"), Row.ToView().EndsWith(TEXT(",11.0000,12.0000\n")));

    FString Buffer;
    int32 Used = 0;
    TestTrue(TEXT("UTF-8 byte limit inclusive"), AppendLine(Buffer, Used, TEXT("Я\n"), 3));
    TestEqual(TEXT("Two-byte character and newline"), Used, 3);
    TestFalse(TEXT("Full stream stops"), AppendLine(Buffer, Used, TEXT("a"), 3));
    Used = 3;
    TestFalse(TEXT("Overflow rejected before appending"), AppendLine(Buffer, Used, TEXT("abc"), 5));
    TestFalse(TEXT("Overflow latches for shorter rows"), AppendLine(Buffer, Used, TEXT("x"), 5));
    TestEqual(TEXT("No partial data"), Buffer, FString(TEXT("Я\n")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTTDDiagnosticNetTest, "TTD.Diagnostics.Samples",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTTDDiagnosticNetTest::RunTest(const FString& Parameters)
{
    using namespace TTDDiagnostic;
    const FPacketSample Old{100, 10, 100, 5};
    TestEqual(TEXT("Idle"), Old.LossSince(Old), 0.f);
    TestEqual(TEXT("Missed plus received"), FPacketSample{190, 20, 100, 5}.LossSince(Old), 10.f);
    TestEqual(TEXT("Notified includes lost"), FPacketSample{100, 10, 150, 10}.LossSince(Old), 10.f);
    TestEqual(TEXT("Reset lost count"), FPacketSample{200, 1, 150, 15}.LossSince(Old), 0.f);
    TestEqual(TEXT("Reset notified count"), FPacketSample{200, 20, 1, 5}.LossSince(Old), 0.f);
    TestEqual(TEXT("Invalid counters"), FPacketSample{-1, 20, 105, 6}.LossSince(Old), 0.f);
    FWorldSample First;
    FWorldSample Second = First;
    TestTrue(TEXT("Identical state"), First == Second);
    Second.bMappingApplied = true;
    TestFalse(TEXT("Mapping change is logged"), First == Second);
    return true;
}
#endif
