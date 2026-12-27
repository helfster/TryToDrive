#include "TTDDiagnostics.h"
#include "Misc/Paths.h"
#include "Misc/DateTime.h"
#include "Misc/Guid.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"

#include "GameFramework/GameStateBase.h"

static FString TTDEsc(const FString &S)
{
    return S.ReplaceCharWithEscapedChar();
}
static double TTDServerTime(UWorld *W)
{
    if (!W)
        return -1.0;
    AGameStateBase *GS = W->GetGameState();
    return GS ? GS->GetServerWorldTimeSeconds() : -1.0;
}

static bool IsTTDFile(const FString &F)
{
    // TTD_ (4) + YYYYMMDDTHHMMSSZ (16) + _ (1) + guid32 (32) + .csv (4) = 57
    if (F.Len() != 57)
        return false;
    if (!F.StartsWith(TEXT("TTD_")))
        return false;
    if (!F.EndsWith(TEXT(".csv")))
        return false;

    // Timestamp: positions 4..19 inclusive (16 chars): YYYYMMDDTHHMMSSZ
    static const int32 TS[16] = {4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19};
    for (int32 i = 0; i < 16; ++i)
    {
        const TCHAR C = F[TS[i]];
        if (i == 8) // 'T' separator at index 8 of the 16-char stamp => absolute pos 12
        {
            if (C != TEXT('T'))
                return false;
        }
        else if (i == 15) // 'Z' terminator => absolute pos 19
        {
            if (C != TEXT('Z'))
                return false;
        }
        else
        {
            if (C < TEXT('0') || C > TEXT('9'))
                return false;
        }
    }

    // Separator underscore at pos 20
    if (F[20] != TEXT('_'))
        return false;

    // GUID 32 hex chars at 21..52
    const FString GuidStr = F.Mid(21, 32);
    if (GuidStr.Len() != 32)
        return false;
    for (int32 i = 0; i < 32; ++i)
    {
        const TCHAR C = GuidStr[i];
        const bool bHex = (C >= TEXT('0') && C <= TEXT('9')) || (C >= TEXT('a') && C <= TEXT('f')) ||
                          (C >= TEXT('A') && C <= TEXT('F'));
        if (!bHex)
            return false;
    }

    FGuid G;
    return FGuid::ParseExact(GuidStr, EGuidFormats::Digits, G);
}

void UTTDDiagnostics::StartFiles()
{
    const FString Dir = FPaths::ProjectSavedDir() / TEXT("Diagnostics");
    IFileManager::Get().MakeDirectory(*Dir, true);
    const FString Stamp = FDateTime::UtcNow().ToString(TEXT("%Y%m%dT%H%M%SZ"));
    const FString Guid = FGuid::NewGuid().ToString(EGuidFormats::Digits);
    const FString Base = FString::Printf(TEXT("TTD_%s_%s"), *Stamp, *Guid);
    CsvPath = Dir / (Base + TEXT(".csv"));
    JsonPath = Dir / (Base + TEXT(".jsonl"));
    CsvBuffer.Reset();
    JsonBuffer.Reset();
    CsvUsed = 0;
    JsonUsed = 0;
    const FString Hdr =
        TEXT("utc,elapsed_ms,server_s,role,map,match,kind,key,v1,v2,v3,v4,v5,v6,v7,v8,v9,v10,v11,v12\n");
    CsvUsed = Hdr.Len();
    FFileHelper::SaveStringToFile(Hdr, *CsvPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
                                  &IFileManager::Get(), FILEWRITE_Append);
    TArray<FString> Files;
    IFileManager::Get().FindFiles(Files, *(Dir / TEXT("TTD_*.csv")), true, false);
    Files.RemoveAll([](const FString &File) { return !IsTTDFile(File); });
    Files.Sort();
    for (int32 i = 0; i + 10 < Files.Num(); ++i)
    {
        if (!IsTTDFile(Files[i]))
            continue;
        IFileManager::Get().Delete(*(Dir / Files[i]), false, true, true);
        FString J = Files[i];
        J.RemoveFromEnd(TEXT(".csv"));
        J += TEXT(".jsonl");
        IFileManager::Get().Delete(*(Dir / J), false, true, true);
    }
}

void UTTDDiagnostics::Event(const FString &Kind, const FString &Detail)
{
    if (!bEnabled)
        return;
    if (JsonUsed >= TTDDiagnostic::JsonLimit)
        return;
    const FDateTime NowUtc = FDateTime::UtcNow();
    const int64 Ms = int64((Now() - StartTime) * 1000.0);
    const double Server = TTDServerTime(W());
    const FString L = FString::Printf(TEXT("{\"utc\":%lld,\"elapsed_ms\":%lld,\"server_s\":%.4f,\"role\":\"%s\","
                                           "\"map\":\"%s\",\"match\":\"%s\",\"kind\":\"%s\",\"detail\":\"%s\"}\n"),
                                      (long long)NowUtc.ToUnixTimestamp(), (long long)Ms, Server, *TTDEsc(Role),
                                      *TTDEsc(Map), *TTDEsc(Match), *TTDEsc(Kind), *TTDEsc(Detail));
    TTDDiagnostic::AppendLine(JsonBuffer, JsonUsed, L, TTDDiagnostic::JsonLimit);
}

void UTTDDiagnostics::Row(FStringView Kind, FStringView Key, std::initializer_list<double> Values)
{
    if (!bEnabled || CsvUsed >= TTDDiagnostic::CsvLimit)
        return;

    const int64 Ms = int64((Now() - StartTime) * 1000.0);
    TStringBuilder<512> Line;
    Line.Appendf(TEXT("%lld,%lld,%.4f"), (long long)FDateTime::UtcNow().ToUnixTimestamp(),
                 (long long)Ms, TTDServerTime(W()));
    TTDDiagnostic::AppendField(Line, Role);
    TTDDiagnostic::AppendField(Line, Map);
    TTDDiagnostic::AppendField(Line, Match);
    TTDDiagnostic::AppendField(Line, Kind);
    TTDDiagnostic::AppendField(Line, Key);
    TTDDiagnostic::AppendMeasurements(Line, Values);
    TTDDiagnostic::AppendLine(CsvBuffer, CsvUsed, Line.ToView(), TTDDiagnostic::CsvLimit);
}

void UTTDDiagnostics::FlushFiles()
{
    if (!bEnabled)
        return;
    if (CsvBuffer.Len() > 0)
    {
        FFileHelper::SaveStringToFile(CsvBuffer, *CsvPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
                                      &IFileManager::Get(), FILEWRITE_Append);
    }
    CsvBuffer.Reset();
    if (JsonBuffer.Len() > 0)
    {
        FFileHelper::SaveStringToFile(JsonBuffer, *JsonPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
                                      &IFileManager::Get(), FILEWRITE_Append);
    }
    JsonBuffer.Reset();
}
