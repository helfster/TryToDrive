#include "TTDDiagnostics.h"
#include "OnlineSubsystemUtils.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "Engine/World.h"

void UTTDDiagnostics::Session(bool bBind)
{
    IOnlineSessionPtr S = Online::GetSessionInterface(W());
    if (!S.IsValid())
        return;
    if (!bBind)
    {
        if (CreateHandle.IsValid())
        {
            S->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
            CreateHandle.Reset();
        }
        if (JoinHandle.IsValid())
        {
            S->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle);
            JoinHandle.Reset();
        }
        if (DestroyHandle.IsValid())
        {
            S->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle);
            DestroyHandle.Reset();
        }
        return;
    }
    if (CreateHandle.IsValid() && JoinHandle.IsValid() && DestroyHandle.IsValid())
        return;

    CreateHandle = S->AddOnCreateSessionCompleteDelegate_Handle(FOnCreateSessionCompleteDelegate::CreateWeakLambda(
        this, [this](FName, bool bOk) { Event(TEXT("SessionCreate"), bOk ? TEXT("1") : TEXT("0")); }));
    JoinHandle = S->AddOnJoinSessionCompleteDelegate_Handle(
        FOnJoinSessionCompleteDelegate::CreateWeakLambda(this, [this](FName, EOnJoinSessionCompleteResult::Type R) {
            Event(TEXT("SessionJoin"), R == EOnJoinSessionCompleteResult::Success ? TEXT("1") : TEXT("0"));
        }));
    DestroyHandle = S->AddOnDestroySessionCompleteDelegate_Handle(FOnDestroySessionCompleteDelegate::CreateWeakLambda(
        this, [this](FName, bool bOk) { Event(TEXT("SessionDestroy"), bOk ? TEXT("1") : TEXT("0")); }));
}
