#pragma once
#include "CoreMinimal.h"

class ALureFish;

// The clue is a recent surface break by a live fish, not a second waypoint.
// A cast can retain its result after the fish disappears under the surface.
struct FLureFeeding {
 static constexpr float Radius=240.f;
 FVector Position=FVector::ZeroVector;
 float Until=0,NextSplash=0;
 int32 Spot=-1,Species=-1,Sequence=0,Previous=-1;
 bool bHit=false;
 TWeakObjectPtr<ALureFish> Resident;
};
