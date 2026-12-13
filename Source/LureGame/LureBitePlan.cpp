#include "LureBitePlan.h"
#include "LureWorld.h"
#include "PondLegends.h"

int32 ALurePawn::RunBitePlanTest(){
 int32 Errors=0;
 auto Check=[&](bool Pass,const TCHAR* Label){
  Errors+=!Pass;
  UE_LOG(LogTemp,Display,TEXT("LURE_BITEPLAN_TEST %s: %s"),Pass?TEXT("PASS"):TEXT("FAIL"),Label);
 };
 constexpr int32 OpeningBaits[]={0,1,2,3,2};
 constexpr const TCHAR* Baits[]={TEXT("米诺"),TEXT("软虫"),TEXT("亮片"),TEXT("波爬"),TEXT("铅头钩")};
 bool Opening=true,Forecast=true;
 for(int32 SpotId=0;SpotId<5;++SpotId){
  const auto Plan=BitePlan::At(SpotId,0,0,0);
  Opening&=Plan.Activity==1.f && Plan.Lure==OpeningBaits[SpotId];
 }
 Check(Opening,TEXT("opening morning preserves all five original presentations and activity multipliers"));
 constexpr int32 NaturalSky[]={2,0,1,3};
 constexpr int32 FirstDay[]={4,2,3,1};
 for(int32 Hour=0;Hour<4;++Hour)
  Forecast&=BitePlan::BestSpot(Hour,NaturalSky[Hour],0)==FirstDay[Hour];
 Check(Forecast,TEXT("first natural day moves from mist pond to point, timber pond and reeds"));

 // Five feeding peaks and three presentation rotations repeat after 15 days.
 // Exhaust every cell, including combinations selected through manual weather.
 bool Bounds=true,Labels=true,Peak=true,Rotation=true,Trophies=true;
 uint32 Options[5]={},Used=0;
 for(int32 Hour=0;Hour<4;++Hour)for(int32 Sky=0;Sky<4;++Sky){
  uint32 Visited=0;
  for(int32 Day=1;Day<=15;++Day){
   const int32 Best=BitePlan::BestSpot(Hour,Sky,Day);
   if(Best<0 || Best>4){Peak=false;continue;}
   if(Day<=5)Visited|=1u<<Best;
   const float Top=BitePlan::ActivityAt(Best,Hour,Sky,Day);
   for(int32 SpotId=0;SpotId<5;++SpotId){
    const auto Plan=BitePlan::At(SpotId,Hour,Sky,Day);
    Bounds&=Plan.Activity>=.85f && Plan.Activity<=1.30f &&
     Plan.Activity==BitePlan::ActivityAt(SpotId,Hour,Sky,Day) &&
     Plan.Lure==BitePlan::LureAt(SpotId,Hour,Sky,Day);
    Peak&=Top>=1.20f && (SpotId==Best || Top>Plan.Activity);
    if(Plan.Lure<0 || Plan.Lure>4){Bounds=false;continue;}
    Options[SpotId]|=1u<<Plan.Lure;Used|=1u<<Plan.Lure;
    Labels&=Plan.Hint.Len()<=12 && Plan.Hint.Contains(Baits[Plan.Lure]) &&
     Plan.Hint.Contains(TEXT("口")) && Plan.Hint.Contains(TEXT(" · "));
   }
   for(const auto& Legend:PondLegends::Fish)if(Legend.IsPresent(Hour,Sky))
    Trophies&=BitePlan::LureAt(Legend.Spot,Hour,Sky,Day)==Legend.Lure;
  }
  Rotation&=Visited==31u;
 }
 Check(Bounds,TEXT("1200 seasonal plans respect activity and lure bounds and agree with the fish simulation"));
 Check(Labels,TEXT("all compact hints pair a bite rate with the actual recommended lure"));
 Check(Peak,TEXT("each forecast selects the uniquely most active reach"));
 Check(Rotation,TEXT("all five reaches peak within five days for every light and weather combination"));
 Check(Trophies,TEXT("dusk bass and mist pike retain their preferred baits throughout their windows"));
 bool Variety=Used==31u;
 for(uint32 Choices:Options)Variety&=FMath::CountBits(Choices)>=3;
 Check(Variety,TEXT("each reach offers at least three presentations and the calendar uses every lure"));
 const auto Invalid=BitePlan::At(-3,-7,-2,-1);
 const auto Last=BitePlan::At(8,12,9,MAX_int32);
 Check(Invalid.Lure==0 && Invalid.Activity==1.f && Last.Lure==2 &&
       Last.Activity==BitePlan::ActivityAt(4,3,3,MAX_int32),
       TEXT("invalid indices clamp safely and a long-running calendar cannot overflow the rotation"));
 UE_LOG(LogTemp,Display,TEXT("LURE_BITEPLAN_TEST COMPLETE failures=%d"),Errors);
 return Errors;
}
