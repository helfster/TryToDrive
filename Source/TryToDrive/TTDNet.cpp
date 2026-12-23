#include "TTDDiagnostics.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Engine/World.h"

void UTTDDiagnostics::SampleNet(float Dt)
{
    if (!bEnabled)
        return;
    UWorld *World = W();
    if (!World)
        return;
    UNetDriver *Driver = World->GetNetDriver();
    if (!Driver)
        return;
    UNetConnection *Conn = Driver->ServerConnection;
    if (!Conn && Driver->ClientConnections.Num() > 0)
        Conn = Driver->ClientConnections[0];
    if (!Conn)
    {
        Ping = Jitter = Loss = -1.f;
        return;
    }

    uint32 NewIn = Conn->InTotalPackets;
    uint32 NewOut = Conn->OutTotalPackets;
    bool bReset =
        !NetConnPrev.IsValid() || NetConnPrev.Get() != Conn || NewIn < NetPrevInTotal || NewOut < NetPrevOutTotal;
    if (bReset && NetConnPrev.Get() != Conn)
    {
        NetPrevInTotal = NetPrevOutTotal = NetPrevInLost = NetPrevOutLost = 0;
        NetPrevPing = -1.f;
        NetJitterAcc = 0.f;
        NetJitterSamples = 0;
    }
    float InLossPct = 0.f, OutLossPct = 0.f;
    if (!bReset)
    {
        uint32 DInTot = NewIn - NetPrevInTotal;
        uint32 DInLost = Conn->InTotalPacketsLost - NetPrevInLost;
        uint32 DOutTot = NewOut - NetPrevOutTotal;
        uint32 DOutLost = Conn->OutTotalPacketsLost - NetPrevOutLost;
        if (DInTot + DInLost > 0)
            InLossPct = FMath::Clamp(100.f * (float)DInLost / (float)(DInTot + DInLost), 0.f, 100.f);
        if (DOutTot > 0)
            OutLossPct = FMath::Clamp(100.f * (float)DOutLost / (float)DOutTot, 0.f, 100.f);
    }
    NetConnPrev = Conn;
    NetPrevInTotal = NewIn;
    NetPrevOutTotal = NewOut;
    NetPrevInLost = Conn->InTotalPacketsLost;
    NetPrevOutLost = Conn->OutTotalPacketsLost;

    float NewPing = -1.f;
    APlayerController *PC = Conn->PlayerController;
    if (!PC)
        PC = World->GetFirstPlayerController();
    if (PC)
    {
        if (APlayerState *PS = PC->GetPlayerState<APlayerState>())
            NewPing = (float)PS->GetPingInMilliseconds();
    }
    float NewJitter = FMath::Max(0.f, Conn->GetAverageJitterInMS());
    if (NewPing > 0.f)
    {
        if (NetPrevPing > 0.f)
        {
            NetJitterAcc += FMath::Abs(NewPing - NetPrevPing);
            NetJitterSamples++;
        }
        NetPrevPing = NewPing;
    }
    Ping = NewPing;
    Jitter = NewJitter;
    Loss = FMath::Clamp(FMath::Max(InLossPct, OutLossPct), 0.f, 100.f);

    Row(TEXT("Net"), TEXT("sample"),
        FString::Printf(TEXT("%.3f,%.3f,%.3f,%d,%d,%d,%d,%d,%d"), Ping, Jitter, Loss, Conn->InBytesPerSecond,
                        Conn->OutBytesPerSecond, Conn->InPacketsPerSecond, Conn->OutPacketsPerSecond,
                        Conn->InTotalPacketsLost, Conn->OutTotalPacketsLost));
}
