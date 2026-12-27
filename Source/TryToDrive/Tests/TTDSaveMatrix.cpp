#include "TTDSaveMatrix.h"

bool UTTDSaveMatrix::ShouldCreateSubsystem(UObject* Outer) const
{
#if WITH_EDITOR
    FString ModeForTest;
    const TCHAR* Args = FCommandLine::Get();
    return Super::ShouldCreateSubsystem(Outer) && (FParse::Param(Args,TEXT("game")) || FParse::Param(Args,TEXT("TTDSavePIE"))) &&
        FParse::Param(Args,TEXT("NoSteam")) &&
        (FParse::Param(Args,TEXT("TTDTracksTest")) || FParse::Value(Args,TEXT("TTDSaveMatrix="),ModeForTest));
#else
    return false;
#endif
}

#if WITH_EDITOR
#include "../HybridBikeMovementComponent.h"
#include "../TTDChaosMode.h"
#include "Containers/Ticker.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/SaveGame.h"
#include "GameplayTagContainer.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "OnlineSubsystem.h"
#include "TimerManager.h"
#include "UObject/StructOnScope.h"

namespace TTDMatrix
{
const TArray<FString> Maps = {TEXT("overworld"),TEXT("overworld_boom"),TEXT("overworld_halloween_1"),
    TEXT("overworld_winterA"),TEXT("overworld_winterI"),TEXT("overworld_chaos")};

template<class T>
T* Prop(UObject* Obj, FName Name)
{
    return Obj ? FindFProperty<T>(Obj->GetClass(),Name) : nullptr;
}

FName Key(UObject* O,FName Name)
{
    auto* P = Prop<FNameProperty>(O,Name);
    return P ? P->GetPropertyValue_InContainer(O) : NAME_None;
}

void SetBool(UObject* O,FName Name,bool Value)
{
    if (auto* P = Prop<FBoolProperty>(O,Name)) P->SetPropertyValue_InContainer(O,Value);
}

void SetTag(UGameInstance* GI,FName FnName,FName Name,FGameplayTag Tag)
{
    auto* Fn = GI->FindFunction(FnName);
    auto* Param = Fn ? FindFProperty<FStructProperty>(Fn,Name) : nullptr;
    if (!Param || Param->Struct!=FGameplayTag::StaticStruct()) return;
    FStructOnScope Args(Fn);
    *Param->ContainerPtrToValuePtr<FGameplayTag>(Args.GetStructMemory())=Tag;
    if (auto* P=FindFProperty<FObjectProperty>(Fn,TEXT("Source"))) P->SetObjectPropertyValue_InContainer(Args.GetStructMemory(),GI);
    GI->ProcessEvent(Fn,Args.GetStructMemory());
}

bool SaveCall(UWorld& World, bool bPush, bool bCheckpoint=false)
{
    auto* Lib=LoadClass<UObject>(nullptr,TEXT("/Game/content0/scripts/base/SavDataLib.SavDataLib_C"));
    auto* Fn=Lib ? Lib->FindFunctionByName(bPush ? TEXT("Push Sav") : TEXT("Pull Sav")) : nullptr;
    if (!Fn) return false;
    FStructOnScope Args(Fn);
    auto* Data=Args.GetStructMemory();
    auto* Context=FindFProperty<FObjectProperty>(Fn,TEXT("__WorldContext"));
    if (!Context) return false;
    Context->SetObjectPropertyValue_InContainer(Data,&World);
    if (bPush)
    {
        auto* Type=FindFProperty<FByteProperty>(Fn,TEXT("SavType"));
        auto* Host=FindFProperty<FBoolProperty>(Fn,TEXT("Host Only"));
        if (!Type || !Type->GetIntPropertyEnum() || !Host) return false;
        int64 Value=Type->GetIntPropertyEnum()->GetValueByNameString(bCheckpoint ? TEXT("NewEnumerator1") : TEXT("NewEnumerator0"));
        if (Value==INDEX_NONE) return false;
        Type->SetPropertyValue_InContainer(Data,uint8(Value));
        Host->SetPropertyValue_InContainer(Data,true);
    }
    Lib->GetDefaultObject()->ProcessEvent(Fn,Data);
    return true;
}

bool LoadMap(UGameInstance* GI,const FString& Name)
{
    auto* Fn=GI->FindFunction(TEXT("Load Game Map"));
    auto* P=Fn ? FindFProperty<FStrProperty>(Fn,TEXT("Map SlotName")) : nullptr;
    if (!P) return false;
    FStructOnScope Args(Fn);
    P->SetPropertyValue_InContainer(Args.GetStructMemory(),Name);
    GI->ProcessEvent(Fn,Args.GetStructMemory());
    return true;
}

struct FView
{
    UStruct* Type = nullptr;
    void* Data = nullptr;

    template<class P> P* Field(FString Name) const
    {
        if (!Type || !Data) return nullptr;
        for (TFieldIterator<P> It(Type); It; ++It)
        {
            FString Id=It->GetName().Replace(TEXT(" "),TEXT(""));
            if (Id.Equals(Name,ESearchCase::IgnoreCase) || Id.StartsWith(Name+TEXT("_"))) return *It;
        }
        return nullptr;
    }
    FView Child(FString Name) const
    {
        if (auto* P=Field<FStructProperty>(Name)) return {P->Struct,P->ContainerPtrToValuePtr<void>(Data)};
        return {};
    }
    FName ReadName(FString Name) const
    {
        if (auto* P=Field<FNameProperty>(Name)) return P->GetPropertyValue_InContainer(Data);
        return NAME_None;
    }
    FGameplayTag Tag(FString Name) const
    {
        auto V=Child(Name);
        return V.Type==FGameplayTag::StaticStruct() ? *static_cast<FGameplayTag*>(V.Data) : FGameplayTag();
    }
    FTransform Transform() const
    {
        auto V=Child(TEXT("BikeTransform"));
        return V.Type==TBaseStructure<FTransform>::Get() ? *static_cast<FTransform*>(V.Data) : FTransform::Identity;
    }
};

struct FRecord
{
    FName Key,Map;
    FGameplayTag Difficulty;
    FTransform Bike=FTransform::Identity;
    int32 Solo=-1;
    int32 Stats=-1,Booleans=-1;
    bool Valid() const { return !Key.IsNone() && !Map.IsNone() && Difficulty.IsValid() && Bike.IsValid() && !Bike.GetLocation().IsNearlyZero(); }
    bool Same(const FRecord& R) const
    {
        return Valid() && Key==R.Key && Map==R.Map && Difficulty==R.Difficulty && Bike.Equals(R.Bike,.01) && Solo==R.Solo && Stats>=0 && Stats==R.Stats && Booleans>=0 && Booleans==R.Booleans;
    }
};

FRecord Read(const FString& File,bool bAggregate=false)
{
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes,*FPaths::Combine(FPaths::ProjectDir(),TEXT("Data/0"),File))) return {};
    auto* Obj=UGameplayStatics::LoadGameFromMemory(Bytes);
    if (!Obj) return {};
    FView V{Obj->GetClass(),Obj};
    if (bAggregate)
    {
        V=V.Child(TEXT("data"));
        auto* P=V.Field<FArrayProperty>(TEXT("PlaySavs"));
        auto* Inner=P ? CastField<FStructProperty>(P->Inner) : nullptr;
        if (!Inner) return {};
        FScriptArrayHelper Array(P,P->ContainerPtrToValuePtr<void>(V.Data));
        if (!Array.Num()) return {};
        V={Inner->Struct,Array.GetRawPtr(0)};
    }
    else V=V.Child(TEXT("MapSaveData"));
    FRecord R;
    R.Key=V.ReadName(TEXT("CheckpointKey"));
    R.Map=V.ReadName(TEXT("Map"));
    R.Difficulty=V.Tag(TEXT("Difficulty"));
    R.Bike=V.Transform();
    if (auto* P=V.Field<FMapProperty>(TEXT("Stats"))) R.Stats=FScriptMapHelper(P,P->ContainerPtrToValuePtr<void>(V.Data)).Num();
    if (auto* P=V.Field<FMapProperty>(TEXT("GameplayBooleans"))) R.Booleans=FScriptMapHelper(P,P->ContainerPtrToValuePtr<void>(V.Data)).Num();
    auto* Mods=V.Field<FArrayProperty>(TEXT("Modifiers"));
    auto* Inner=Mods ? CastField<FStructProperty>(Mods->Inner) : nullptr;
    if (Inner && Inner->Struct==FGameplayTag::StaticStruct())
    {
        R.Solo=0;
        FScriptArrayHelper A(Mods,Mods->ContainerPtrToValuePtr<void>(V.Data));
        for (int32 I=0; I<A.Num(); ++I)
            if (reinterpret_cast<FGameplayTag*>(A.GetRawPtr(I))->GetTagName()==TEXT("Game.Modifier.Singleplayer")) R.Solo=1;
    }
    return R;
}
FGameplayTag Level(const FString& Short)
{
    return FGameplayTag::RequestGameplayTag(FName(*(TEXT("Game.Difficulty.")+Short)),false);
}

USceneComponent* Part(AActor* Owner,FName Name)
{
    auto* P=Prop<FObjectProperty>(Owner,Name);
    return P ? Cast<USceneComponent>(P->GetObjectPropertyValue_InContainer(Owner)) : nullptr;
}

bool SetKey(UActorComponent* Restart,FName Value)
{
    auto* Fn=Restart->FindFunction(TEXT("Set Checkpoint Key"));
    auto* Arg=Fn ? FindFProperty<FNameProperty>(Fn,TEXT("New Key")) : nullptr;
    if (!Arg) return false;
    FStructOnScope Args(Fn);
    Arg->SetPropertyValue_InContainer(Args.GetStructMemory(),Value);
    Restart->ProcessEvent(Fn,Args.GetStructMemory());
    return Key(Restart,TEXT("Checkpoint Key"))==Value;
}

struct FRun
{
    FString Mode,Map,Phase,File;
    FTimerHandle Timer;
    FRecord Expected;
    bool bOnly=false,bHost=false,bPeer=false,bLocal=false,bRead=false,bFinished=false;
    int32 Index=-1,Step=0;
    float WaitUntil=0,ReadyAt=-1.f,PairAt=-1.f;
    double Closest=1.e10;
    bool bKey=false;
#if TT_ENABLE_PRACTICE
    bool bEffectsStopped=false;
#endif
    FName StartKey;
    TArray<FString> Levels;
    TWeakObjectPtr<AActor> Target;
    FTransform Spawn,Initial;
    FGameplayTag Current;
    TWeakObjectPtr<APawn> Bike;
    TWeakObjectPtr<UActorComponent> Restart;

    void Finish(UWorld& World)
    {
        if (bFinished) return;
        bFinished=true;
        World.GetTimerManager().ClearTimer(Timer);
        const bool bLast=bOnly || Index >= (bLocal ? 4 : 5);
        UE_LOG(LogTemp,Display,TEXT("SaveMatrix completed mode=%s map=%s phase=%s last=%d"),*Mode,*Map,*Phase,bLast);
        if (bPeer)
        {
            if (bLast && World.WorldType!=EWorldType::PIE)
            {
                FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
                {
                    FPlatformMisc::RequestExit(false);
                    return false;
                }),26.f);
            }
            return;
        }
        if (bLast) { if (World.WorldType!=EWorldType::PIE) FPlatformMisc::RequestExit(false); return; }
        const FString& Next=Maps[Index+1];
        const FString Package=TEXT("/Game/content0/worlds/")+Next+TEXT("/")+Next;
        if (bHost) World.ServerTravel(Package+TEXT("?listen"),true);
        else UGameplayStatics::OpenLevel(&World,FName(*Package));
    }

    AActor* FindTarget(UWorld& World)
    {
        TArray<AActor*> Points;
        TArray<AActor*> Standard;
        for (TActorIterator<AActor> It(&World); It; ++It)
        {
            bool bCheckpoint=false;
            for (auto* C=It->GetClass(); C; C=C->GetSuperClass())
                if (C->GetFName()==TEXT("Checkpoint_C")) { bCheckpoint=true; break; }
            if (!bCheckpoint) continue;
            const auto* Dev=Prop<FBoolProperty>(*It,TEXT("bIsDevelopmentOnly"));
            if (Dev && Dev->GetPropertyValue_InContainer(*It)) continue;
            auto* P=Prop<FStructProperty>(*It,TEXT("Difficulties"));
            if (!P || P->Struct!=FGameplayTagContainer::StaticStruct() ||
                !P->ContainerPtrToValuePtr<FGameplayTagContainer>(*It)->HasTagExact(Current)) continue;
            FName Id=Key(*It,TEXT("Key"));
            if (Id.IsNone() || Id==StartKey || Id==TEXT("checkpoint_start") || Id==TEXT("checkpoint_0") || !Part(*It,TEXT("bike projection"))) continue;
            Points.Add(*It);
            FString Suffix=Id.ToString();
            if (Suffix.RemoveFromStart(TEXT("checkpoint_")) && Suffix.IsNumeric()) Standard.Add(*It);
        }
        if (!Standard.IsEmpty()) Points=MoveTemp(Standard);
        Points.Sort([](const AActor& A,const AActor& B)
        {
            return Key(const_cast<AActor*>(&A),TEXT("Key")).GetNumber()<Key(const_cast<AActor*>(&B),TEXT("Key")).GetNumber();
        });
        if (Points.IsEmpty()) return nullptr;
        return Points[FMath::Min(Points.Num()-1,(bLocal ? 1 : bHost ? 2 : 0)+Step)];
    }

    void BeginCase(UWorld& World)
    {
        // Each difficulty starts from the same spawn. Never inherit a later milestone
        // or an active overlap from the previous case on the same level.
        if (Step>0)
        {
            if (Key(Restart.Get(),TEXT("Checkpoint Key"))!=StartKey) SetKey(Restart.Get(),StartKey);
            Bike->SetActorTransform(Initial,false,nullptr,ETeleportType::TeleportPhysics);
            if (auto* Body=Cast<UPrimitiveComponent>(Bike->GetRootComponent()))
            {
                Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
                Body->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
            }
        }
        Current=Level(Levels[Step]);
        SetTag(World.GetGameInstance(),TEXT("Set Difficulty"),TEXT("Difficulty"),Current);
        Target=FindTarget(World);
        if (Target.IsValid())
        {
            Spawn=Part(Target.Get(),TEXT("bike projection"))->GetComponentTransform();
            Spawn.SetScale3D(FVector::OneVector);
            if (auto* Area=Part(Target.Get(),TEXT("Trigger Area")))
            {
                if (auto* Body=Cast<UPrimitiveComponent>(Bike->GetRootComponent()))
                {
                    Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
                    Body->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
                }
                Bike->SetActorLocationAndRotation(Area->GetComponentLocation(),Spawn.GetRotation(),false,nullptr,ETeleportType::TeleportPhysics);
            }
        }
        WaitUntil=World.GetTimeSeconds()+.45f;
    }

    void CheckCase(UWorld& World)
    {
        auto* GI=World.GetGameInstance();
        const FName Id=Target.IsValid() ? Key(Target.Get(),TEXT("Key")) : StartKey;
        const TCHAR* Route=TEXT("overlap");
        bool bOK=true;
        FRecord R=Read(File);
        if (!Target.IsValid())
        {
            Route=TEXT("position");
            if (Key(Restart.Get(),TEXT("Checkpoint Key"))!=Id) SetKey(Restart.Get(),Id);
            Spawn=Bike->GetActorTransform();
            bOK=SaveCall(World,true,false);
        }
        else if (Key(Restart.Get(),TEXT("Checkpoint Key"))!=Id || R.Key!=Id || R.Difficulty!=Current)
        {
            Route=TEXT("checkpoint-call");
            bOK=SetKey(Restart.Get(),Id) && SaveCall(World,true,true);
        }
        R=Read(File);
        const FRecord Aggregate=Read(TEXT("savdata.rcf"),true);
        const bool bPair=R.Same(Aggregate);
        const bool bPayload=R.Valid() && R.Map==FName(*Map) && R.Difficulty==Current && R.Key==Id && R.Solo==int32(!bHost)
            && FVector::Dist(R.Bike.GetLocation(),Spawn.GetLocation())<1. && R.Bike.GetRotation().Equals(Spawn.GetRotation(),.001);
        const bool bLoaded=LoadMap(GI,Map);
        FView G{GI->GetClass(),GI};
        const bool bReturn=bLoaded && Key(GI,TEXT("Checkpoint Key"))==Id && G.Tag(TEXT("DifficultTemp"))==Current &&
            G.Transform().Equals(R.Bike,.01);
        UE_LOG(LogTemp,Display,TEXT("SaveMatrix %s mode=%s map=%s level=%s route=%s want=%s key=%s slotMap=%s tag=%s solo=%d pos=%.2f file=%d aggregate=%d reload=%d stats=%d flags=%d at=%s"),
            bOK && bPair && bPayload && bReturn ? TEXT("PASS") : TEXT("FAIL"),*Mode,*Map,*Levels[Step],Route,*Id.ToString(),
            *R.Key.ToString(),*R.Map.ToString(),*R.Difficulty.ToString(),R.Solo,FVector::Dist(R.Bike.GetLocation(),Spawn.GetLocation()),
            bPayload,bPair,bReturn,R.Stats,R.Booleans,*R.Bike.GetLocation().ToString());
        ++Step;
        WaitUntil=0;
    }
    void Update(UWorld& World)
    {
        if (bFinished || World.bIsTearingDown) return;
#if TT_ENABLE_PRACTICE
        // The position check is taken after both players join. Cruise control
        // can drive away from a correctly loaded checkpoint before that check.
        if (!bPeer && !bEffectsStopped && Map.Equals(TEXT("overworld_chaos"), ESearchCase::IgnoreCase))
        {
            for (TActorIterator<ATTDChaosManager> It(&World); It; ++It)
            {
                if (!It->CanDebugEffect(TEXT("Stop"))) continue;
                It->DebugEffect(TEXT("Stop"));
                bEffectsStopped=true;
                UE_LOG(LogTemp,Display,TEXT("SaveMatrix stopped automatic Chaos effects for stationary check"));
                break;
            }
        }
#endif
        auto* GI=World.GetGameInstance();
        const float Time=World.GetTimeSeconds();
        auto* State=World.GetGameState();
        const int32 Num=State ? State->PlayerArray.Num() : 0;
        if (!Bike.IsValid() || !Restart.IsValid())
        {
            for (TActorIterator<APawn> It(&World); It; ++It)
            {
                if (!It->FindComponentByClass<UHybridBikeMovementComponent>()) continue;
                Bike=*It;
                for (auto* C : It->GetComponents())
                    if (C && C->GetClass()->GetFName()==TEXT("restartSystem_C")) Restart=C;
                break;
            }
        }
        if (Bike.IsValid() && bRead)
        {
            Closest=FMath::Min(Closest,FVector::Dist(Bike->GetActorLocation(),Expected.Bike.GetLocation()));
            bKey|=Expected.Key==Key(Restart.Get(),TEXT("Checkpoint Key"));
        }
        const int32 Wanted=bHost || bLocal || bPeer ? 2 : 1;
        if (Num!=Wanted || !Bike.IsValid() || !Restart.IsValid() || GI->GetNumLocalPlayers()!=(bLocal ? 2 : 1))
        {
            if (Time<33.f) return;
            UE_LOG(LogTemp,Display,TEXT("SaveMatrix FAIL mode=%s map=%s players=%d local=%d bike=%d restart=%d timeout=1"),
                *Mode,*Map,Num,GI->GetNumLocalPlayers(),Bike.IsValid(),Restart.IsValid());
            Finish(World);
            return;
        }
        auto* Loaded=Prop<FBoolProperty>(Bike.Get(),TEXT("bIsLoadingFinished"));
        const bool bReady=Loaded && Loaded->GetPropertyValue_InContainer(Bike.Get());
        if (Time<(bPeer && bRead ? 8.f : 4.f) || (!bPeer && !bReady && Time<27.f)) return;
        if (bHost && PairAt<0) PairAt=Time;
        // The remote controller asks the host for difficulty after the level streams in.
        // Leave the client on each map long enough to finish that exchange.
        if (bHost && Time-PairAt<(bRead ? 13.f : 7.f)) return;
        if (bReady && ReadyAt<0) ReadyAt=Time;
        if (bReady && Time-ReadyAt<.45f) return;
        if (!bReady && !bPeer && Step==0 && WaitUntil==0)
            UE_LOG(LogTemp,Display,TEXT("SaveMatrix WARN mode=%s map=%s loading unfinished at %.2f"),*Mode,*Map,Time);
        if (bRead || bPeer)
        {
            FView G{GI->GetClass(),GI};
            const auto Now=Key(Restart.Get(),TEXT("Checkpoint Key"));
            const bool bLoaded=Expected.Valid() && Expected.Map==FName(*Map) && Expected.Solo==int32(!bHost && !bPeer)
                && Expected.Key==Now && G.Tag(TEXT("Difficulty"))==Expected.Difficulty && G.Transform().Equals(Expected.Bike,.01);
            const double Gap=FVector::Dist(Bike->GetActorLocation(),Expected.Bike.GetLocation());
            const bool bOK=bPeer ? (!bRead || (Expected.Valid() && Gap < 150 && G.Tag(TEXT("Difficulty"))==Expected.Difficulty)) : (bReady && bLoaded && Gap < 100);
            if (!bOK && Time<(bPeer ? 11.5f : 20.f)) return;
            UE_LOG(LogTemp,Display,TEXT("SaveMatrix %s mode=%s map=%s phase=%s players=%d local=%d disk=%s key=%s seen=%d nearest=%.2f difficulty=%s slot=%s pos=%s"),
                bOK ? TEXT("PASS") : TEXT("FAIL"),*Mode,*Map,*Phase,Num,GI->GetNumLocalPlayers(),*Expected.Key.ToString(),*Now.ToString(),
                bKey,Closest,*G.Tag(TEXT("Difficulty")).ToString(),*Expected.Difficulty.ToString(),*Bike->GetActorLocation().ToString());
            Finish(World);
            return;
        }
        if (WaitUntil==0 && Step==0)
        {
            Initial=Bike->GetActorTransform();
            StartKey=Key(Restart.Get(),TEXT("Checkpoint Key"));
            UE_LOG(LogTemp,Display,TEXT("SaveMatrix ready mode=%s map=%s players=%d local=%d start=%s"),*Mode,*Map,Num,GI->GetNumLocalPlayers(),*StartKey.ToString());
        }
        if (Step==Levels.Num()) { Finish(World); return; }
        if (WaitUntil==0) BeginCase(World);
        else if (Time>WaitUntil) CheckCase(World);
    }
};
}

void UTTDSaveMatrix::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    using namespace TTDMatrix;
    auto* OSS=IOnlineSubsystem::Get();
    auto* GI=World.GetGameInstance();
    const FString Map=UGameplayStatics::GetCurrentLevelName(&World,true);
    const int32 Index=Maps.IndexOfByPredicate([&](const FString& S){return S.Equals(Map,ESearchCase::IgnoreCase);});
    if (Index==INDEX_NONE || !GI || !OSS || OSS->GetSubsystemName()!=FName(TEXT("NULL"))) return;
    const TCHAR* Args=FCommandLine::Get();
    const bool bTrack=FParse::Param(Args,TEXT("TTDTracksTest"));
    FString Mode,Phase;
    FParse::Value(Args,TEXT("TTDSaveMatrix="),Mode);
    FParse::Value(Args,TEXT("TTDSavePhase="),Phase);
    if (FParse::Param(Args,TEXT("TTDSavePIE")))
    {
        if (World.WorldType!=EWorldType::PIE || Mode!=TEXT("pair")) return;
        Mode=World.GetNetMode()==NM_Client ? TEXT("peer") : TEXT("host");
    }
    const bool bHost=Mode==TEXT("host"), bPeer=Mode==TEXT("peer"), bLocal=Mode==TEXT("local");
    if (bHost || bPeer)
    {
        FString Interface;
        if (!FParse::Value(Args,TEXT("MULTIHOME="),Interface) || Interface!=TEXT("127.0.0.1") ||
            World.GetNetMode()!=(bHost ? NM_ListenServer : NM_Client)) return;
    }
    else if (World.GetNetMode()!=NM_Standalone || (!bTrack && !bLocal && Mode!=TEXT("single"))) return;
    if (bLocal && Index==5) return;
    if (!bTrack && Phase!=TEXT("write") && Phase!=TEXT("read")) return;
    if (!bPeer)
    {
        if (!bHost) SetTag(GI,TEXT("Add Modifier"),TEXT("New Mod"),FGameplayTag::RequestGameplayTag(TEXT("Game.Modifier.Singleplayer")));
        SetBool(GI,TEXT("Single or Mult"),!bHost);
        SetBool(GI,TEXT("Is Map Saver?"),Phase==TEXT("read"));
        SetBool(GI,TEXT("Is Load?"),Phase==TEXT("read"));
        SetTag(GI,TEXT("Set Difficulty"),TEXT("Difficulty"),Level(Phase==TEXT("read") ? TEXT("Hard") : TEXT("Medium")));
        if (bLocal && GI->GetNumLocalPlayers()==1) UGameplayStatics::CreatePlayer(&World,1,true);
        if (bTrack) return;
        SaveCall(World,false);
    }
    auto Run=MakeShared<FRun>();
    Run->Mode=Mode;
    Run->Phase=Phase;
    Run->Index=Index;
    Run->Map=Map;
    Run->bRead=Phase==TEXT("read");
    Run->bHost=bHost;
    Run->bLocal=bLocal;
    Run->bOnly=FParse::Param(Args,TEXT("TTDSaveOnly"));
    Run->bPeer=bPeer;
    Run->File=Map+((bHost || bPeer) ? TEXT("Mult.sav") : TEXT("Single.sav"));
    if (Run->bRead) Run->Expected=Read(Run->File);
    if (Index==0 || Index==5) Run->Levels.Add(TEXT("Easy"));
    Run->Levels.Add(TEXT("Hard"));
    if (Index!=1 && Index!=2) Run->Levels.Add(TEXT("Hardcore"));
    Run->Levels.Add(TEXT("Medium"));
    FString LastLevel;
    if (FParse::Value(Args,TEXT("TTDSaveLast="),LastLevel) && Run->Levels.Contains(LastLevel))
    {
        Run->Levels.Remove(LastLevel);
        Run->Levels.Add(LastLevel);
    }
    UE_LOG(LogTemp,Display,TEXT("SaveMatrix begin mode=%s map=%s phase=%s file=%s key=%s at=%s"),*Mode,*Map,*Phase,*Run->File,
        *Run->Expected.Key.ToString(),*Run->Expected.Bike.GetLocation().ToString());
    World.GetTimerManager().SetTimer(Run->Timer,FTimerDelegate::CreateWeakLambda(this,[Run,&World](){auto Hold=Run; Hold->Update(World);}),.05f,true);
}
#endif
