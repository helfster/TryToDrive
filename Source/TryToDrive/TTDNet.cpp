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
    UNetDriver *Driver = World ? World->GetNetDriver() : nullptr;
    UNetConnection *Conn = Driver ? Driver->ServerConnection.Get() : nullptr;
    if (!Conn && Driver && Driver->ClientConnections.Num() > 0)
        Conn = Driver->ClientConnections[0];
    if (!IsValid(Conn))
    {
        NetConnPrev.Reset();
        Ping = Jitter = Loss = -1.f;
        return;
    }

    const TTDDiagnostic::FPacketSample Packets{
        Conn->InTotalPackets, Conn->InTotalPacketsLost, Conn->GetOutTotalNotifiedPackets(), Conn->OutTotalPacketsLost};
    Loss = NetConnPrev.Get() == Conn ? Packets.LossSince(PreviousPackets) : 0.f;
    PreviousPackets = Packets;
    NetConnPrev = Conn;

    float NewPing = -1.f;
    APlayerController *PC = Conn->PlayerController;
    if (!PC)
        PC = World->GetFirstPlayerController();
    if (PC)
    {
        if (APlayerState *PS = PC->GetPlayerState<APlayerState>())
            NewPing = (float)PS->GetPingInMilliseconds();
    }
    Ping = NewPing;
    Jitter = FMath::Max(0.f, Conn->GetAverageJitterInMS());
    Row(TEXT("Net"), TEXT("sample"),
        {Ping, Jitter, Loss, double(Conn->InBytesPerSecond), double(Conn->OutBytesPerSecond),
         double(Conn->InPacketsPerSecond), double(Conn->OutPacketsPerSecond),
         double(Packets.Missed), double(Packets.Lost)});
}
