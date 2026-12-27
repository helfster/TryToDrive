#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "UObject/UnrealType.h"

namespace TTDMenu
{
inline UObject* Field(UObject* Obj, FName Name)
{
    auto* P = Obj ? FindFProperty<FObjectPropertyBase>(Obj->GetClass(), Name) : nullptr;
    return P ? P->GetObjectPropertyValue_InContainer(Obj) : nullptr;
}

inline FName Layer(UObject* Picker, FName Property = TEXT("Layer"))
{
    auto* P = Picker ? FindFProperty<FStructProperty>(Picker->GetClass(), Property) : nullptr;
    return P && P->Struct == FGameplayTag::StaticStruct()
        ? P->ContainerPtrToValuePtr<FGameplayTag>(Picker)->GetTagName() : NAME_None;
}

// Only the existing single argument Blueprint signatures are allowed here.
template<typename T>
bool PickerCall(UObject* Widget, FName Fn, T Value)
{
    UFunction* F = Widget ? Widget->FindFunction(Fn) : nullptr;
    if (!F || F->NumParms != 1 || F->ParmsSize != sizeof(T)) return false;
    TFieldIterator<FProperty> Arg(F);
    if (!Arg || !Arg->HasAnyPropertyFlags(CPF_Parm) || Arg->HasAnyPropertyFlags(CPF_ReturnParm)) return false;
    if constexpr (std::is_pointer_v<T>)
    {
        auto* Obj = CastField<FObjectPropertyBase>(*Arg);
        if (!Obj || !Value || !Value->IsA(Obj->PropertyClass)) return false;
    }
    else if constexpr (std::is_same_v<T,double>)
    {
        if (!CastField<FDoubleProperty>(*Arg) || Arg->HasAnyPropertyFlags(CPF_OutParm)) return false;
    }
    else if (!CastField<FIntProperty>(*Arg)) return false;
    Widget->ProcessEvent(F, &Value);
    return true;
}
}
