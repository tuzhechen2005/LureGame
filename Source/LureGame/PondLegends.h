#pragma once
#include "CoreMinimal.h"

namespace PondLegends {
// The array index is a stable journal id, independent of the localised name.
struct FResident {
 const TCHAR* Name;
 int32 Spot,Species,Lure,Time,Weather;
 float Weight,MinDepth,MaxDepth;
 FVector Landmark,Home;

 bool IsPresent(int32 Hour,int32 Sky) const {return Hour==Time && (Weather<0 || Weather==Sky);}
 bool CanDetect(FVector Bait) const {
  return -Bait.Z>=MinDepth && -Bait.Z<=MaxDepth &&
   FVector::DistSquared2D(Bait,Landmark)<=FMath::Square(800.f);
 }
};
inline const FResident Fish[]={
 // Include the crest of a popper's rod-driven hop above the surface.
 {TEXT("断尾之王"),3,0,3,2,-1,8.6f,-10,60,FVector(-5630,110,0),FVector(-5750,-70,-46)},
 {TEXT("白色幽灵"),4,2,2,0,2,12.4f,50,180,FVector(-5200,5200,0),FVector(-5230,5020,-114)}
};
// Separate from the two woodland residents. The field notes, pond balance
// simulation and exploration map retain their original two-bit contract.
inline constexpr int32 GiantId=2;
static_assert(UE_ARRAY_COUNT(Fish)==GiantId);
inline const FResident Giant={TEXT("夜巡者"),2,2,2,3,3,15.6f,58,160,
 FVector(2130,1865,0),FVector(2130,1865,-109)};
inline const FResident& Profile(int32 Id){return Id==GiantId?Giant:Fish[Id];}
}
