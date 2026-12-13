#pragma once
#include "CoreMinimal.h"

namespace BitePlan {
struct FPlan {
 int32 Lure;
 float Activity;
 FString Hint;
};

namespace Detail {
// Columns follow the in-game clock (dawn, afternoon, dusk, night) and
// weather (clear, cloud, mist, rain). Values are percentages of normal.
struct FReach {
 int32 Light[4],Sky[4];
 int32 Primary[4],Alternate[4];
};
inline constexpr FReach Reaches[]={
 // Timber cover: suspend a minnow, or work the shady bottom at midday.
 {{105, 97,107,94},{ 0,2, 1,3},{0,1,3,0},{3,4,0,1}},
 // Shallow reeds: perch take worms, bass rise to surface baits.
 {{103, 96,104,97},{-2,4, 1,2},{1,1,3,0},{0,4,1,1}},
 // The rocky drop-off holds trout and pike below the bright surface.
 {{104,102, 99,93},{ 3,0,-2,1},{2,4,2,0},{0,2,0,4}},
 // Shaded pond: keep the dusk popper window open every day.
 {{103, 94,110,96},{-2,4, 0,3},{3,1,3,0},{0,4,3,1}},
 // Cold open water: flash for a fast pursuit, jig the deeper shelves.
 {{108, 98,102,92},{ 0,1, 5,2},{2,4,2,0},{0,2,0,4}}
};
// The optimized Windows build can replace /100.f by multiply-by-reciprocal.
// Round the supported hundredths once so the exact 85% and 120% boundaries
// are identical in the HUD, simulation and forecast in every build.
struct FRates {
 float Values[46]{};
 constexpr FRates(){
  for(int32 I=0;I<46;++I)Values[I]=static_cast<float>((85+I)*.01);
 }
};
inline constexpr FRates Rates{};
inline bool Opening(int32 Hour,int32 Weather,int32 Day){
 return Hour==0 && Weather==0 && Day<=0;
}
}

inline int32 BestSpot(int32 Hour,int32 Weather,int32 Day){
 // The first natural calendar visits mist pond, rocky point, timber pond
 // and reeds. Shift the feeding peak daily so each reach gets its turn.
 constexpr int32 First[4][4]={{0,1,4,2},{2,1,0,4},{3,3,3,3},{1,0,4,1}};
 const int32 Initial=First[FMath::Clamp(Hour,0,3)][FMath::Clamp(Weather,0,3)];
 return (Initial+FMath::Max(0,Day)%5)%5;
}

// Scalar accessors keep simulated fish and surface cues free of UI strings.
inline float ActivityAt(int32 Spot,int32 Hour,int32 Weather,int32 Day){
 Spot=FMath::Clamp(Spot,0,4);Hour=FMath::Clamp(Hour,0,3);Weather=FMath::Clamp(Weather,0,3);
 if(Detail::Opening(Hour,Weather,Day))return 1.f;
 const auto& Reach=Detail::Reaches[Spot];
 const int32 Local=Reach.Light[Hour]+Reach.Sky[Weather];
 const int32 Phase=(Spot-BestSpot(Hour,Weather,Day)+5)%5;
 constexpr int32 Adjust[]={0,4,-4,-6,0};
 // Keep one clear peak. Nearby reaches can still fish well in good light.
 const int32 Percent=Phase==0?FMath::Clamp(Local+18,120,130):FMath::Clamp(Local+Adjust[Phase],85,119);
 return Detail::Rates.Values[Percent-85];
}

inline int32 LureAt(int32 Spot,int32 Hour,int32 Weather,int32 Day){
 Spot=FMath::Clamp(Spot,0,4);Hour=FMath::Clamp(Hour,0,3);Weather=FMath::Clamp(Weather,0,3);
 const auto& Reach=Detail::Reaches[Spot];
 if(Detail::Opening(Hour,Weather,Day) || (Spot==4 && Hour==0 && Weather==2))return Reach.Primary[Hour];
 // Rain favours moving or surface baits. Clear afternoons favour the bottom.
 if(Weather==3 && (Spot==2 || Spot==4))return 2;
 if(Weather==0 && Hour==1 && (Spot==2 || Spot==4))return 4;
 const bool Change=(FMath::Max(0,Day)%3+Weather+Spot+Hour)%3==1;
 return Change?Reach.Alternate[Hour]:Reach.Primary[Hour];
}

inline FPlan At(int32 Spot,int32 Hour,int32 Weather,int32 Day){
 const int32 Lure=LureAt(Spot,Hour,Weather,Day);
 const float Activity=ActivityAt(Spot,Hour,Weather,Day);
 const TCHAR* Rate=Activity>=1.14f?TEXT("旺口"):Activity<.96f?TEXT("慢口"):TEXT("平口");
 constexpr const TCHAR* Tips[]={TEXT("米诺抽停"),TEXT("软虫慢收轻抽"),TEXT("亮片停后快收"),
                                TEXT("波爬短抽停顿"),TEXT("铅头钩跳底")};
 return {Lure,Activity,FString::Printf(TEXT("%s · %s"),Rate,Tips[Lure])};
}
}
