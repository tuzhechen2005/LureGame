#pragma once
#include "CoreMinimal.h"

namespace Cove {
// Distances in centimetres, measured on the minor axis. A negative
// distance is inside the water. The first three spots share the lake.
struct FPond {
 float X,Y,RX,RY;
 float Distance(float PX,float PY) const {
  return (FMath::Sqrt(FMath::Square((PX-X)/RX)+FMath::Square((PY-Y)/RY))-1.f)*RX;
 }
};
inline const FPond& Basin(int32 Spot){
 static constexpr FPond Basins[]={{3500,0,3500,5600},{-6300,-400,1800,2200},{-5200,5200,1500,1540}};
 return Basins[Spot==3?1:(Spot==4?2:0)];
}
inline FVector Constrain(FVector P,int32 Spot,float Inset){
 const auto& B=Basin(Spot);
 const double Radius=1.+B.Distance(P.X,P.Y)/B.RX;
 const double Limit=1.-FMath::Clamp(Inset/B.RX,0.f,1.f);
 if(Radius>Limit){
  P.X=B.X+(P.X-B.X)*Limit/Radius;
  P.Y=B.Y+(P.Y-B.Y)*Limit/Radius;
 }
 return P;
}
inline float ShoreX(float Y) { return 3500.f-3500.f*FMath::Sqrt(FMath::Max(0.f,1.f-FMath::Square(Y/5600.f))); }
// Keep the analytic surface in sync with Tools/build_trails.py. Both the
// player's feet and the fish sample this surface instead of a collision grid.
inline float Height(float X,float Y) {
 const float D=Basin(0).Distance(X,Y);
 if(D<0) return FMath::Max(-580.f,D*.30f);
 const float Fade=FMath::Clamp(D/800.f,0.f,1.f);
 const float Hill=1000.f*FMath::Exp(-FMath::Square((X-9500.f)/4200.f)-FMath::Square((Y+4500.f)/5000.f));
 const float H=FMath::Min(D*.12f,450.f)+Fade*(Hill+65.f*FMath::Sin(X*.0012f)*FMath::Cos(Y*.0009f)+18.f*FMath::Sin(X*.0041f+Y*.0023f));
 if(X>-1200.f)return H;
 const float Bank=FMath::Min(Basin(3).Distance(X,Y),Basin(4).Distance(X,Y));
 if(Bank<0)return FMath::Max(-400.f,Bank*.34f);
 const float Ridge=FMath::SmoothStep(1200.f,3300.f,-X)*FMath::SmoothStep(8500.f,11000.f,FMath::Max(-X,FMath::Abs(Y)+1200.f));
 const float Woodland=H+Ridge*(530.f+136.f*FMath::Sin(Y*.0021f+X*.001f));
 return FMath::Lerp(Bank*.19f,Woodland,FMath::SmoothStep(1000.f,2460.f,Bank));
}
inline const FVector2f Amber[]={{-420,0},{-1170,0},{-1730,-220},{-2360,-140},{-3020,120},{-3550,-60},{-4100,-400}};
inline const FVector2f Blue[]={{-1730,-220},{-1950,680},{-2500,1340},{-2450,2140},{-2060,2770},{-2130,3560},{-2580,4030},{-2940,4770},{-3350,5200}};
inline TConstArrayView<FVector2f> Route(int32 Spot){
 return Spot==3?MakeArrayView(Amber):TConstArrayView<FVector2f>(Blue);
}
inline float PathDistance(float X,float Y){
 float Best=MAX_flt;
 for(int32 I:{3,4}){
  auto Trail=Route(I);
  for(int32 J=1;J<Trail.Num();++J){
   const FVector2f D=Trail[J]-Trail[J-1],V=FVector2f(X,Y)-Trail[J-1];
   Best=FMath::Min(Best,(V-D*FMath::Clamp(V.Dot(D)/D.SizeSquared(),0.f,1.f)).SizeSquared());
  }
 }
 return FMath::Sqrt(Best);
}
}
