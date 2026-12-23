#include "TTDProbe.h"
#include "Net/UnrealNetwork.h"
#include "TTDDiagnostics.h"
ATTDProbe::ATTDProbe()
{
    bReplicates = true;
    SetCanBeDamaged(false);
    PrimaryActorTick.bCanEverTick = false;
    SetActorEnableCollision(false);
    bAlwaysRelevant = true;
}
void ATTDProbe::GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ATTDProbe, Match);
}
void ATTDProbe::OnRep_Match()
{
    UTTDDiagnostics *D = GetGameInstance()->GetSubsystem<UTTDDiagnostics>();
    if (D && D->bEnabled)
    {
        D->Match = Match;
        D->Event(TEXT("ProbeMatch"), Match);
    }
}
void ATTDProbe::Snapshot_Implementation(FVector_NetQuantize10 Location, FRotator Rotation, float InServerTime)
{
    UTTDDiagnostics *D = GetGameInstance()->GetSubsystem<UTTDDiagnostics>();
    if (D && D->bEnabled && !HasAuthority())
    {
        D->ComparePose(Location, Rotation, InServerTime);
    }
}
void UTTDDiagnostics::HandleProbe()
{
    if (W()->GetNetMode() != NM_ListenServer)
    {
        return;
    }

    if (!Probe.IsValid() || Probe->GetWorld() != W())
    {
        const bool bEligible = Map.Equals(TEXT("lobby_new")) || Map.StartsWith(TEXT("overworld"));
        if (bEligible)
        {
            ATTDProbe *P = W()->SpawnActor<ATTDProbe>(ATTDProbe::StaticClass(), FTransform::Identity);
            if (P)
            {
                P->SetFlags(RF_Transient);
                Probe = P;
            }
        }
    }

    if (!Probe.IsValid() || Probe->GetWorld() != W())
        return;
    if (Probe->Match.IsEmpty())
    {
        if (Match.IsEmpty() || Map.Equals(TEXT("lobby_new")))
        {
            Match = FGuid::NewGuid().ToString();
        }

        Probe->Match = Match;
        Probe->ForceNetUpdate();
        Event(TEXT("match"), Match);
    }
    if (Bike.IsValid())
    {
        Probe->Snapshot(Bike->GetActorLocation(), Bike->GetActorRotation(), W()->GetTimeSeconds());
    }
}
