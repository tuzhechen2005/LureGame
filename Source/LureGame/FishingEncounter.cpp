#include "FishingEncounter.h"

namespace {
using EMove = EFightMove;
struct FFightStyle {
 float Burst, Rest, Windup, JumpMetres;
 float RunSpeed, DivePower, ShakeRate;
 EMove Moves[6];
};
// Durations in seconds. The first run teaches the response. After that, bass
// alternate cover and air, perch shake, pike dive and trout break the surface.
constexpr FFightStyle FightStyles[] = {
 {3.10f,3.10f,.82f,1.00f,1.12f,1.00f,17.f,{EMove::RunLeft,EMove::Jump,EMove::RunRight,EMove::HeadShake,EMove::Dive,EMove::RunRight}},
 {2.40f,3.05f,.72f, .00f, .82f, .85f,25.f,{EMove::RunLeft,EMove::HeadShake,EMove::Dive,EMove::HeadShake,EMove::RunRight,EMove::HeadShake}},
 {3.65f,3.10f,.88f, .00f,1.18f,1.22f,14.f,{EMove::RunLeft,EMove::Dive,EMove::RunRight,EMove::Dive,EMove::HeadShake,EMove::RunRight}},
 {2.65f,2.60f,.68f,1.35f,1.03f, .93f,17.f,{EMove::RunLeft,EMove::Jump,EMove::Jump,EMove::RunRight,EMove::Jump,EMove::Dive}}
};
}

void FFishingFight::Start(float Weight,int32 Species,float Quality,float Metres){
 *this=FFishingFight();
 FishType=FMath::Clamp(Species,0,3);
 bBurstPending=Weight>=TrophyThreshold(FishType);
 Strength=FMath::Clamp(.73f+FMath::Sqrt(FMath::Max(.1f,Weight))*.24f,.82f,1.40f);
 Seed=FishType*37+FMath::RoundToInt(Weight*100);
 Distance=FMath::Max(NetDistance,Metres);
 HookSecurity=FMath::Lerp(.50f,.97f,FMath::Clamp(Quality,0.f,1.f));
 MoveIndex=-1;
 AdvanceMove();
}

void FFishingFight::UpdateCover(const FCoverProbe& Probe,const FVector& Right){
 Cover=Probe.Kind;
 CoverGap=Probe.Gap;
 CoverSide=float(Probe.Offset.Dot(Right));
 if(MoveTime==0)AimForCover();
}

void FFishingFight::AimForCover(){
 // A bass seeks refuge at the start of a run. Commit to the telegraphed
 // direction so crossing the trunk never reverses the player's controls.
 if(FishType==0 && RequiredSide()!=0 && CoverGap<620.f && FMath::Abs(CoverSide)>35.f)
  Move=CoverSide<0?EFightMove::RunLeft:EFightMove::RunRight;
}

void FFishingFight::LastRun(){
 PumpRemaining=PumpRetry=0;
 bBurstPending=false;bFinalBurst=true;bCountering=false;
 MoveIndex+=MoveIndex%2?1:2; // Always followed by a recovery.
 MoveTime=0;WindupSeconds=1.05f;
 Move=FightStyles[FishType].Moves[1];
 if(FishType==0 && CoverGap<620.f && FMath::Abs(CoverSide)>35.f){
  Move=EFightMove::RunLeft;AimForCover();
 }
 MoveDuration=WindupSeconds+(IsSurging()?2.45f:1.85f);
}

void FFishingFight::AdvanceMove(){
 const FFightStyle& Style=FightStyles[FishType];
 PumpRemaining=PumpRetry=0;bPumpSpent=false;
 ++MoveIndex;
 MoveTime=0;
 bCountering=false;bFinalBurst=false;
 const float Variation=1.f+.075f*FMath::Sin(float(Seed)+MoveIndex*2.31f);
 // Tired fish need longer rests, letting the angler finish a long cast.
 if(MoveIndex%2){
  Move=EFightMove::Recover;
  MoveDuration=(Style.Rest+.9f*(1.f-Energy))*Variation;
  return;
 }
 const int32 Attack=MoveIndex/2;
 Move=Style.Moves[Attack%6];
 if((Seed+Attack/6)%2){
  if(Move==EFightMove::RunLeft)Move=EFightMove::RunRight;
  else if(Move==EFightMove::RunRight)Move=EFightMove::RunLeft;
 }
 AimForCover();
 WindupSeconds=Style.Windup+.12f*(1.f-Energy);
 const float Duration=Move==EFightMove::Jump?1.43f:(Move==EFightMove::HeadShake?1.70f:Style.Burst-Style.Windup);
 MoveDuration=WindupSeconds+Duration*Variation*(.72f+.28f*Strength);
}

void FFishingFight::MissNet(){
 // A missed scoop buys the fish one more burst without undoing earned control.
 Distance=NetDistance+1.f;
 Energy=.26f;
 JumpHeight=LineSpeed=0;
 if(Move!=EFightMove::Recover)++MoveIndex;
 AdvanceMove();
}

bool FFishingFight::IsSurging() const{return Move==EFightMove::RunLeft||Move==EFightMove::RunRight||Move==EFightMove::Dive;}
bool FFishingFight::IsTelegraphing() const{return Move!=EFightMove::Recover&&MoveTime<WindupSeconds;}
float FFishingFight::RequiredSide() const{return Move==EFightMove::RunLeft?1.f:(Move==EFightMove::RunRight?-1.f:0.f);}

bool FFishingFight::PumpAvailable() const{
 return Move==EFightMove::Recover && !bFinalBurst && !bPumpSpent && !bBroken && !bLost &&
        MoveTime<PumpCloseTime() && !CanNet();
}

bool FFishingFight::CanPump() const{
 return PumpAvailable() && MoveTime>=PumpOpenTime() && PumpRetry<=0 && InGreen();
}

bool FFishingFight::TryPump(bool bReeling){
 // Only a new press during a controlled retrieve earns a lift. Repeated
 // early taps delay another attempt but never affect ordinary reeling.
 if(!PumpAvailable())return false;
 if(!bReeling || !CanPump()){PumpRetry=.24f;return false;}
 bPumpSpent=true;
 PumpRemaining=PumpDuration;
 ++PumpCount;
 return true;
}

void FFishingFight::Step(float Dt,const FFightInput& Input){
 // Keep the short head-shake pulses and damage integral stable on slow frames.
 Dt=FMath::Clamp(Dt,0.f,.25f);
 const int32 Steps=FMath::CeilToInt(Dt*60.f);
 for(int32 I=0;I<Steps&&!bBroken&&!bLost;++I)StepOnce(Dt/Steps,Input);
}

void FFishingFight::StepOnce(float Dt,const FFightInput& In){
 if(bBurstPending && Distance<=NetDistance+3.f && Energy<=.275f && JumpHeight<=0)LastRun();
 Time+=Dt;
 MoveTime+=Dt;
 if(MoveTime>=MoveDuration){
  const float Remainder=MoveTime-MoveDuration;
  AdvanceMove();
  MoveTime=Remainder;
 }
 const float Drag=FMath::Clamp(In.Drag,.1f,1.f);
 const float Side=FMath::Clamp(In.RodSide,-1.f,1.f);
 const float Lift=FMath::Clamp(In.RodLift,-1.f,1.f);
 const bool Resting=Move==EFightMove::Recover;
 const bool Surging=IsSurging();
 const float Force=FMath::SmoothStep(0.f,.4f,MoveTime-WindupSeconds);
 const float SideDemand=RequiredSide();
 const FFightStyle& Style=FightStyles[FishType];
 const bool TowardCover=Surging && (SideDemand==0 || SideDemand*CoverSide<45.f);
 CoverRisk=TowardCover?1.f-FMath::SmoothStep(0.f,280.f,CoverGap):0.f;
 const bool Correct=SideDemand!=0?Side*SideDemand>.30f:
     Move==EFightMove::Dive?Lift>.20f:
     Move==EFightMove::Jump?Lift<-.20f:
     Move==EFightMove::HeadShake&&FMath::Abs(Side)>.25f;
 const bool Wrong=Side*SideDemand<-.30f || (Move==EFightMove::Dive&&Lift<-.20f) || (Move==EFightMove::Jump&&Lift>.20f);
 const bool Forcing=In.bReeling&&!Resting&&(Energy>.12f||bFinalBurst);
 bCountering=Correct&&!Forcing;

 if(Resting)Pull=.18f;
 else if(Surging)Pull=FMath::Lerp(.38f,1.27f,Force);
 else if(Move==EFightMove::HeadShake)Pull=.48f+Force*(.22f+.38f*FMath::Sin(MoveTime*Style.ShakeRate));
 else Pull=FMath::Lerp(.42f,.12f,Force);
 Pull*=FMath::Lerp(.60f,1.f,Energy)*Strength;
 if(Move==EFightMove::Dive)Pull*=FMath::Lerp(1.f,Style.DivePower,Force);
 if(bFinalBurst)Pull*=1.f+.45f*Force;

 float Target=.06f+Drag*.62f+Pull*.38f;
 if(In.bReeling)Target+=.175f;
 if(Forcing)Target+=Force*(Surging?.23f:.08f);
 if(Surging&&bCountering)Target-=.19f*Force;
 if(Surging)Target+=Force*(.14f*FMath::SmoothStep(.70f,.98f,Drag)+(bCountering?0.f:.14f*CoverRisk));
 if(Wrong)Target+=.11f*Force;
 if(Move==EFightMove::HeadShake&&Correct)Target+=.05f;
 Tension=FMath::FInterpTo(Tension,FMath::Clamp(Target,.03f,1.4f),Dt,5.5f);

 // Sustained overload wears line. Slack and winding against a bucking fish
 // loosen the hook even on a light drag. A prompt release limits both risks.
 const bool Loose=Tension<.20f;
 const bool Overloaded=Tension>1.f;
 if(Overloaded)LineCondition-=Dt*(Tension-1.f)*2.6f/Tackle.Resistance;
 // Warn on the approach. Only a fish actually rubbing the line against
 // the cover damages it. Back off the drag and turn its head to get clear.
 if(CoverRisk>0 && !bCountering && CoverGap<45.f){
  const float Rubbing=Force*(1.f-FMath::SmoothStep(-15.f,45.f,CoverGap));
  LineCondition-=Dt*Rubbing*(.15f+.34f*Drag+(Wrong?.18f:0.f))/Tackle.Resistance;
  if(LineCondition<=0 && Rubbing>0)bCoverCut=true;
 }
 if(Loose)HookSecurity-=Dt*(.20f-Tension)*2.5f;
 if(Forcing&&!Overloaded)HookSecurity-=Dt*Force*.115f;
 if(Wrong)HookSecurity-=Dt*Force*.065f;
 if(Move==EFightMove::Jump&&!bCountering)HookSecurity-=Dt*Force*(FishType==3?.18f:.135f);
 if(Move==EFightMove::HeadShake&&!bCountering&&(Tension<.3f||Forcing||bFinalBurst))HookSecurity-=Dt*Force*(FishType==1?.16f:.10f);
 LineCondition=FMath::Clamp(LineCondition,0.f,1.f);
 HookSecurity=FMath::Clamp(HookSecurity,0.f,1.f);

 // Only deliberate pressure wins the fight. Turning the rod cuts a run short;
 // missing a recovery window actually gives the fish time to regain strength.
 const bool Comfortable=InGreen();
 PumpRetry=FMath::Max(0.f,PumpRetry-Dt);
 // Weight the last substep by the fraction of the lift still available.
 // Releasing the reel or losing control consumes the rest of this lift.
 if(!Resting || !In.bReeling || !Comfortable)PumpRemaining=0;
 const float Pump=FMath::Min(PumpRemaining/Dt,1.f);
 PumpRemaining=FMath::Max(0.f,PumpRemaining-Dt);
 const float Quality=Comfortable?1.f:(Overloaded||Loose?0.f:.55f);
 if(Resting)Control=In.bReeling||MoveTime<.25f?Quality:0.f;
 else if(IsTelegraphing())Control=Forcing&&MoveTime>.3f?0.f:Quality;
 else if(Forcing)Control=0.f;
 else Control=Quality*(Correct?1.f:Wrong?0.f:Move==EFightMove::HeadShake?.7f:.35f);
 CleanSeconds+=Control*Dt;
 float Work=0;
 if(Resting)Work=In.bReeling?.048f*Quality:-.028f;
 else if(!IsTelegraphing())Work=.052f*Control;
 if(Loose)Work=-.025f;
 if(Work>0)Work*=Tackle.Control*(1.f+.25f*Pump);
 Energy=FMath::Clamp(Energy-Dt*Work/Strength,0.f,1.f);

 const float Run=Move==EFightMove::Dive?Style.DivePower:Style.RunSpeed;
 const float Outward=Surging?Force*(bFinalBurst?2.65f:.8f+Energy*1.8f)*Run*(1.f-Drag)*Strength*(bCountering?.46f:1.f):0.f;
 const float Speed=Resting?3.35f:Energy<=.12f&&!bFinalBurst?1.8f:0.f;
 const float Inward=In.bReeling?Speed*(1.f-Energy*.38f)*FMath::Clamp(Drag*1.75f,.15f,1.f)*Tackle.Retrieve*(1.f+.45f*Pump):0.f;
 LineSpeed=Outward-Inward;
 Distance=FMath::Max(1.5f,Distance+LineSpeed*Dt);
 if(SideDemand!=0){
  // A small lateral wake starts before the drag screams. It is visible in
  // shore mode even when the player has all tactical overlays disabled.
  const float Across=bCountering?.85f-CoverRisk*1.95f:1.95f*Style.RunSpeed;
  LateralOffset-=SideDemand*Dt*FMath::Lerp(.52f,Across,Force);
 }else LateralOffset=FMath::FInterpTo(LateralOffset,0.f,Dt,.78f);
 LateralOffset=FMath::Clamp(LateralOffset,-9.f,9.f);
 JumpHeight=0;
 if(Move==EFightMove::Jump){
  const float T=FMath::Clamp((MoveTime-WindupSeconds)/(MoveDuration-WindupSeconds),0.f,1.f);
  JumpHeight=4.f*T*(1.f-T)*Style.JumpMetres*(bFinalBurst?1.25f:1.f);
 }
 bBroken=LineCondition<=0;
 bLost=HookSecurity<=0||Distance>95;
}

FString FFishingFight::MoveName() const{
 if(bFinalBurst){
  if(IsTelegraphing())return TEXT("末段蓄力");
  if(Move==EFightMove::Jump)return TEXT("末段洗鳃");
  if(Move==EFightMove::Dive)return TEXT("末段急潜");
  if(Move==EFightMove::HeadShake)return TEXT("末段甩头");
  return Move==EFightMove::RunLeft?TEXT("末段左冲"):TEXT("末段右冲");
 }
 if(CoverRisk>0)return FString::Printf(TEXT("钻向%s"),FCoverProbe::Label(Cover));
 switch(Move){
 case EFightMove::Recover:return TEXT("回气");
 case EFightMove::RunLeft:return IsTelegraphing()?TEXT("鱼头向左"):TEXT("向左急冲");
 case EFightMove::RunRight:return IsTelegraphing()?TEXT("鱼头向右"):TEXT("向右急冲");
 case EFightMove::Dive:return IsTelegraphing()?TEXT("鱼头朝下"):TEXT("快速下潜");
 case EFightMove::HeadShake:return IsTelegraphing()?TEXT("竿尖抖动"):TEXT("猛烈甩头");
 default:return IsTelegraphing()?TEXT("冲向水面"):TEXT("洗鳃");
 }
}

FString FFishingFight::Instruction() const{
 if(Tension>.95f)return TEXT("松开右键，滚轮向下调松泄力");
 if(Tension<.20f)return TEXT("线松了，轻收线或调紧泄力");
 if(CoverRisk>0){
  const TCHAR* Turn=Move==EFightMove::Dive?TEXT("W 抬竿"):RequiredSide()>0?TEXT("D 右压"):TEXT("A 左压");
  return FString::Printf(TEXT("%s磨线风险 · 松右键，%s"),FCoverProbe::Label(Cover),Turn);
 }
 if(Energy<=.12f && !bFinalBurst)return TEXT("鱼已乏力，按住右键带到岸边");
 switch(Move){
 case EFightMove::Recover:return TEXT("按住右键收线，抓住回气间隙");
 case EFightMove::RunLeft:return TEXT("松开右键，向右压竿（D）");
 case EFightMove::RunRight:return TEXT("松开右键，向左压竿（A）");
 case EFightMove::Dive:return TEXT("松开右键，抬高竿尖（W）");
 case EFightMove::HeadShake:return TEXT("暂停收线，向任一侧压竿（A / D）");
 default:return TEXT("松开右键，压低竿尖（S）");
 }
}
