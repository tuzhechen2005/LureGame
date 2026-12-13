#pragma once
#include "CoreMinimal.h"

// These multipliers are shared by the equipment preview and the live simulation.
// Launch scales the velocity gained by charging, not the uncharged cast.
struct FWorkshopStats {
 float Launch=1.f,Retrieve=1.f,Control=1.f,Resistance=1.f;
};

struct FWorkshopMenu {
 enum EAction : int32 { None,Up,Down,Left,Right,Upgrade,Apply };
 int32 Row=0;
 int32 Choice[4]={};
 FString Feedback;
 bool bFromGame=false;
};
