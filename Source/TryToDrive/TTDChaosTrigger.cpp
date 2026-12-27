#include "TTDChaosMode.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"

ATTDChaosTrigger::ATTDChaosTrigger()
{
    Entry = CreateDefaultSubobject<UBoxComponent>(TEXT("Entry"));
    SetRootComponent(Entry);
    Exit = CreateDefaultSubobject<UBoxComponent>(TEXT("Exit"));
    Exit->SetupAttachment(Entry);
    Exit->SetRelativeLocation(FVector(3000,0,0));
    for (UBoxComponent* Box : { Entry.Get(), Exit.Get() })
    {
        Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Box->SetGenerateOverlapEvents(false);
        Box->SetCanEverAffectNavigation(false);
        Box->InitBoxExtent(FVector(235,390,240));
        Box->SetHiddenInGame(true);
        Box->ShapeColor = Box == Entry.Get() ? FColor(32,226,105) : FColor(255,97,46);
        Box->SetLineThickness(4.f);
    }
}

bool ATTDChaosTrigger::Crosses(const UBoxComponent& Box, const FVector& From, const FVector& To)
{
    const FTransform T = Box.GetComponentTransform();
    const FVector A = T.InverseTransformPosition(From);
    const FVector B = T.InverseTransformPosition(To);
    const FVector Size = Box.GetUnscaledBoxExtent();
    const FBox Bounds(-Size, Size);
    if (A.Equals(B) || Bounds.IsInsideOrOn(A)) return false;
    if (Bounds.IsInsideOrOn(B)) return true;
    // A restart or F10 teleport must not fire every intervening gate.
    return FVector::DistSquared(From, To) < FMath::Square(1800.) &&
        FMath::LineBoxIntersection(Bounds, A, B, B - A);
}

void ATTDChaosManager::FindTriggers()
{
    for (TActorIterator<ATTDChaosTrigger> It(GetWorld()); It; ++It)
    {
        if (It->GetLevel() != GetWorld()->PersistentLevel) continue;
        Triggers.Add(*It);
        LiveZones.Add(It->Zone);
    }
    if (Triggers.IsEmpty()) LiveZones = GetDefault<UTTDChaosSettings>()->Zones;
}

FName ATTDChaosManager::ZoneAt(FName Key) const
{
    const auto* Found = LiveZones.FindByPredicate([Key](const FTTDChaosZone& Z){ return Z.Checkpoints.Contains(Key); });
    return Found ? Found->Id : NAME_None;
}

void ATTDChaosManager::CheckGates(double Now)
{
    const FVector Pos = Bike->GetActorLocation();
    if (LastPos.IsSet())
    {
        for (const auto& Ref : Triggers)
        {
            const auto* Gate = Ref.Get();
            if (!Gate) continue;
            const bool bIn = Run.ZoneId == Gate->Zone.Id;
            if (ATTDChaosTrigger::Crosses(bIn ? *Gate->Exit : *Gate->Entry, LastPos.GetValue(), Pos))
            {
                const FName Next = bIn ? NAME_None : Gate->Zone.Id;
                if (Run.Enter(Next, Now)) Publish();
                break;
            }
        }
    }
    LastPos = Pos;
}
