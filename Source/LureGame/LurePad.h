#pragma once
#include "CoreMinimal.h"
#include "InputCoreTypes.h"

// Transient input latches. They never cross a save or a change of pawn.
struct FLurePad {
 FVector2D Move=FVector2D::ZeroVector,Look=FVector2D::ZeroVector;
 FKey Direction,Shoulder;
 float NavDelay=0,ShoulderDelay=0,SurgeDelay=0,ViewAge=-1;
 bool bSprint=false,bAim=false,bTrigger=false,bCast=false,bReel=false;
 bool bCenterStick=false,bLost=false,bMenu=false,bBuzzed=false;
 bool bSimulated=false,bAbandonArmed=false,bInactive=false;
 static FVector2D Stick(float X,float Y,float Zone);
};
