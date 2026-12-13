#pragma once
#include "CoreMinimal.h"
#include "LureSnag.h"
#include "LureWorkshop.h"

enum class EFightMove : uint8 { Recover, RunLeft, RunRight, Dive, HeadShake, Jump };
struct FFightInput {
 bool bReeling=false;
 float Drag=.5f;
 float RodSide=0; // -1 left, +1 right
 float RodLift=0; // -1 lowered, +1 lifted
};
struct FFishingFight {
 static constexpr float NetEnergy=.18f;
 static constexpr float PumpDuration=.8f;
 static float TrophyThreshold(int32 Species){
  constexpr float Kg[]={2.7f,.8f,5.5f,2.1f};
  return Species>=0 && Species<UE_ARRAY_COUNT(Kg)?Kg[Species]:MAX_flt;
 }
 EFightMove Move=EFightMove::Recover;
 FWorkshopStats Tackle;
 float Tension=.4f,Energy=1,LineCondition=1,HookSecurity=1,Distance=20;
 float Time=0,MoveTime=0,MoveDuration=3,Pull=.5f,Control=0,CleanSeconds=0;
 float LateralOffset=0,JumpHeight=0,Strength=1;
 float NetDistance=6.f,WindupSeconds=.75f;
 float LineSpeed=0; // Horizontal metres per second, positive when line runs out.
 int32 MoveIndex=0,Seed=0,FishType=0;
 bool bBroken=false,bLost=false,bCountering=false;
 bool bFinalBurst=false,bCoverCut=false;
 float CoverRisk=0;
 int32 PumpCount=0;
 float PumpRemaining=0;
 float PumpOpenTime() const {return .20f*MoveDuration;}
 float PumpCloseTime() const {return PumpOpenTime()+FMath::Clamp(.26f*MoveDuration,.8f,1.05f);}
 bool PumpAvailable() const;
 bool CanPump() const;
 bool TryPump(bool bReeling);
 void Start(float Weight,int32 Species,float HookQuality,float DistanceMetres);
 void UpdateCover(const FCoverProbe& Probe,const FVector& Right);
 void Step(float Dt,const FFightInput& Input);
 void MissNet();
 bool CanNet() const {return Distance<NetDistance && Energy<NetEnergy && !bBurstPending && !bFinalBurst;}
 bool IsSurging() const;
 bool IsTelegraphing() const;
 float RequiredSide() const;
 FString MoveName() const;
 FString Instruction() const;
private:
 ELureCover Cover=ELureCover::None;
 float CoverGap=MAX_flt,CoverSide=0;
 bool bBurstPending=false;
 bool bPumpSpent=false;
 float PumpRetry=0;
 bool InGreen() const {return Tension>=.28f && Tension<=.88f;}
 void AimForCover();
 void LastRun();
 void AdvanceMove();
 void StepOnce(float Dt,const FFightInput& Input);
};
