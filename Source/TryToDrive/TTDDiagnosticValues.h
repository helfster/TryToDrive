#pragma once

#include "CoreMinimal.h"
#include "Misc/StringBuilder.h"
#include <initializer_list>

namespace TTDDiagnostic
{
constexpr int32 CsvLimit = 10 * 1024 * 1024;
constexpr int32 JsonLimit = 2 * 1024 * 1024;

// Count encoded bytes, including the newline. Never truncate a row or resume after overflow.
inline bool AppendLine(FString& Buffer, int32& Used, FStringView Line, int32 Limit)
{
    if (Used >= Limit)
        return false;
    const int32 Bytes = FTCHARToUTF8_Convert::ConvertedLength(Line.GetData(), Line.Len());
    if (Bytes < 0 || Bytes > Limit - Used)
    {
        Used = Limit;
        return false;
    }
    Buffer.AppendChars(Line.GetData(), Line.Len());
    Used += Bytes;
    return true;
}

inline void AppendField(FStringBuilderBase& Out, FStringView Text)
{
    Out.Append(TEXT(",\""));
    for (const TCHAR C : Text)
    {
        if (C == TEXT('"'))
            Out.AppendChar(C);
        Out.AppendChar(C);
    }
    Out.AppendChar(TEXT('"'));
}

// The first eight columns are already present. A missing measurement is empty, not zero.
inline void AppendMeasurements(FStringBuilderBase& Out, std::initializer_list<double> Values)
{
    constexpr int32 Columns = 12;
    const int32 Count = FMath::Min(int32(Values.size()), Columns);
    for (int32 Index = 0; Index < Columns; ++Index)
    {
        Out.AppendChar(TEXT(','));
        if (Index < Count)
        {
            const double Value = Values.begin()[Index];
            Out.Appendf(TEXT("%.4f"), FMath::IsFinite(Value) ? Value : 0.0);
        }
    }
    Out.AppendChar(TEXT('\n'));
}

struct FWorldSample
{
    FName Controller;
    FName Hud;
    FName Pawn;
    int32 Players = 0;
    int32 Ready = 0;
    int32 Countdown = -1;
    bool bMappingApplied = false;

    bool operator==(const FWorldSample&) const = default;
};

struct FPacketSample
{
    int32 Received = 0;
    int32 Missed = 0;
    uint32 Notified = 0;
    int32 Lost = 0;

    bool IsValid() const
    {
        return Received >= 0 && Missed >= 0 && Lost >= 0;
    }

    float LossSince(const FPacketSample& Previous) const
    {
        if (!IsValid() || !Previous.IsValid() || Received < Previous.Received || Missed < Previous.Missed ||
            Notified < Previous.Notified || Lost < Previous.Lost)
            return 0.f;

        const double InLost = double(Missed) - Previous.Missed;
        const double InTotal = double(Received) - Previous.Received + InLost;
        // Outgoing notifications already include losses. Exclude packets still in flight.
        const double OutTotal = double(Notified) - Previous.Notified;
        const double InRate = InTotal > 0.0 ? InLost / InTotal : 0.0;
        const double OutRate = OutTotal > 0.0 ? (double(Lost) - Previous.Lost) / OutTotal : 0.0;
        return float(100.0 * FMath::Clamp(FMath::Max(InRate, OutRate), 0.0, 1.0));
    }
};
}
