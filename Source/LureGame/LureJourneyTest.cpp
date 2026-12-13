#include "LureWorld.h"
#include "LureSave.h"
#include "FishingVisuals.h"
#include "CoveTerrain.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "HAL/PlatformMisc.h"
#include "UnrealClient.h"

namespace {
const TCHAR* const ReviewSpecies[]={TEXT("Bass"),TEXT("Perch"),TEXT("Pike"),TEXT("Trout")};

FString ReviewMeshPath(int32 Type,const TCHAR* Part){
 const FString Name=Type==1?FString(TEXT("SM_PerchNatural"))+Part:
  FString::Printf(TEXT("SM_%s%s"),ReviewSpecies[Type],Part);
 return FString::Printf(TEXT("/Game/Fishing/%s/%s.%s"),Type==1?TEXT("Perch"):TEXT("JourneyFish"),*Name,*Name);
}
}

void ALurePawn::RunJourneyTest(){
 int32 Failures=0;
 auto Check=[&](bool Pass,const TCHAR* Label){
  UE_LOG(LogTemp,Display,TEXT("LURE_JOURNEY %s: %s"),Pass?TEXT("PASS"):TEXT("FAIL"),Label);
  Failures+=!Pass;
 };
 auto* PC=Cast<APlayerController>(GetController());
 auto Step=[&](int32 Frames){for(int32 I=0;I<Frames;++I)Tick(1.f/60.f);};
 Check(!OnTour() && Fish.Num()==18 && PC,TEXT("free fishing starts with the live habitat layout"));
 if(FParse::Param(FCommandLine::Get(),TEXT("LureModelReview"))){
  // Verify the meshes actually bound to live residents. Loading an asset by
  // name here would miss regressions that still bind the old fallback mesh.
  for(int32 Type=0;Type<UE_ARRAY_COUNT(ReviewSpecies);++Type){
   const FString BodyPath=ReviewMeshPath(Type,TEXT("Body"));
   const FString TailPath=ReviewMeshPath(Type,TEXT("Tail"));
   bool bBody=true,bTail=true;
   int32 Residents=0;
   for(ALureFish* Resident:Fish){
    if(!IsValid(Resident) || Resident->Species!=Type)continue;
    ++Residents;
    bBody&=Resident->Body && GetPathNameSafe(Resident->Body->GetStaticMesh())==BodyPath;
    bTail&=Resident->Tail && GetPathNameSafe(Resident->Tail->GetStaticMesh())==TailPath;
   }
   Check(Residents>0 && bBody,*BodyPath);
   Check(Residents>0 && bTail,*TailPath);
  }
 }
 Check(bUseAuthoredRig && AuthoredRig->GetSkeletalMeshAsset() &&
       AuthoredRig->GetSkeletalMeshAsset()->GetName()==TEXT("SK_JourneyRig"),TEXT("rebuilt hands and reel use live skeleton"));
 Check(bAnglerAvailable && !UsingThirdPerson(),TEXT("third person model available and first person default"));
 // Sample one 24 fps, two-second cycle through the production pose paths.
 // Drive the shared angle directly without advancing the game clock or AI.
 {
  const float OriginalAngle=CrankAngle;
  const bool OriginalReel=Reeling,OriginalView=SaveData->bThirdPerson;
  const EFishingPhase OriginalPhase=Phase;
  const FVector OriginalPosition=GetActorLocation(),OriginalTip=AnglerTip;
  Reeling=true;Phase=EFishingPhase::Retrieving;
  const bool HasBones=bUseAuthoredRig && AuthoredRig && AuthoredRig->DoesSocketExist(TEXT("FP_Rod")) &&
   AuthoredRig->DoesSocketExist(TEXT("hand_r")) && AuthoredRig->DoesSocketExist(TEXT("hand_l")) &&
   AuthoredRig->DoesSocketExist(TEXT("FP_Crank")) && AuthoredRig->DoesSocketExist(TEXT("lowerarm_r")) &&
   AuthoredRig->DoesSocketExist(TEXT("middle_01_r")) && AuthoredRig->DoesSocketExist(TEXT("FP_Rotor")) &&
   AuthoredRig->DoesSocketExist(TEXT("FP_Spool"));
  Check(HasBones,TEXT("authored rod, both wrists and spindle are present"));
  if(HasBones){
   FVector Left[49],Right0=FVector::ZeroVector,Rod0=FVector::ZeroVector;
   FTransform Spindle[49];
   double Drift=0,Turn=0,FollowError=0,WristBend=0;
   double RotorTravel=0,Stroke=0,LineError=0;
   FQuat PrevRotor=FQuat::Identity;
   FVector SpoolAtMin=FVector::ZeroVector;
   auto Bone=[&](const TCHAR* Name){return AuthoredRig->GetSocketTransform(FName(Name),RTS_Component);};
   for(int32 I=0;I<=48;++I){
    CrankAngle=I*7.5f;UpdateRig(0);
    const FVector Right=Bone(TEXT("hand_r")).GetLocation(),Base=Bone(TEXT("FP_Rod")).GetLocation();
    // A hand can stay perfectly still in a badly bent pose. Check the
    // direction through elbow, wrist and middle knuckle in every frame.
    const FVector Forearm=(Right-Bone(TEXT("lowerarm_r")).GetLocation()).GetSafeNormal();
    const FVector Metacarpal=(Bone(TEXT("middle_01_r")).GetLocation()-Right).GetSafeNormal();
    const double Angle=FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Forearm.Dot(Metacarpal),-1.,1.)));
    WristBend=FMath::Max(WristBend,Angle);
    const FQuat RotorQ=Bone(TEXT("FP_Rotor")).GetRotation();
    if(I)RotorTravel+=PrevRotor.AngularDistance(RotorQ);
    PrevRotor=RotorQ;
    if(I==12)SpoolAtMin=Bone(TEXT("FP_Spool")).GetLocation();
    if(I==36)Stroke=FVector::Distance(SpoolAtMin,Bone(TEXT("FP_Spool")).GetLocation());
    FVector Previous=AuthoredRig->GetSocketTransform(TEXT("FP_Rotor")).TransformPositionNoScale(RollerLocal);
    for(int32 K=0;K<RunningLine.Num();++K){
     const FTransform Thread=RunningLine[K]->GetComponentTransform();
     const FVector End=Guides[K]->GetComponentLocation();
     LineError=FMath::Max3(LineError,FVector::Dist(Previous,Thread.TransformPosition(FVector(0,0,-50))),
      FVector::Dist(End,Thread.TransformPosition(FVector(0,0,50))));
     Previous=End;
    }
    Left[I]=Bone(TEXT("hand_l")).GetLocation();Spindle[I]=Bone(TEXT("FP_Crank"));
    if(!I){Right0=Right;Rod0=Base;}
    else Turn+=Spindle[I].GetRotation().AngularDistance(Spindle[I-1].GetRotation());
    Drift=FMath::Max3(Drift,FVector::Dist(Right,Right0),FVector::Dist(Base,Rod0));
   }
   // The wrist translates with the knob, but the bearing lets the palm
   // retain its own orientation. Recover the offset from opposite samples.
   const FVector Centre=(Left[0]+Left[24])*.5;
   const FVector Radius=Spindle[0].InverseTransformVectorNoScale(Left[0]-Centre);
   for(int32 I=0;I<=48;++I){
    const FVector Predicted=Centre+Spindle[I].TransformVectorNoScale(Radius);
    FollowError=FMath::Max(FollowError,FVector::Dist(Predicted,Left[I]));
   }
   UE_LOG(LogTemp,Display,TEXT("LURE_JOURNEY first_person samples=49 drift_cm=%.3f radius_cm=%.3f turn_rad=%.3f follow_cm=%.3f"),Drift,Radius.Size(),Turn,FollowError);
   UE_LOG(LogTemp,Display,TEXT("LURE_JOURNEY right_wrist max_bend_deg=%.2f samples=49"),WristBend);
   UE_LOG(LogTemp,Display,TEXT("RIVER_DRIVE rotor_turns=%.3f stroke_cm=%.3f line_error_cm=%.4f"),RotorTravel/(2*PI),Stroke,LineError);
   Check(FMath::Abs(RotorTravel-10*PI)<.35 && FMath::Abs(Stroke-.64)<.1,TEXT("reel winds five turns per crank with independent spool travel"));
   Check(RunningLine.Num()==7 && LineError<.025,TEXT("braid follows the spinning roller through seven rod guides"));
   Check(WristBend<8.,TEXT("forearm follows the grip without the old right wrist kink"));
   Check(Drift<.15 && FVector::Dist(Right0,Rod0)<30,TEXT("right hand and rod stay fixed across all 49 reel poses"));
   Check(FMath::Abs(Turn-2*PI)<.12 && FMath::Abs(Radius.Size()-5.45)<.5 &&
    FollowError<.65 && Left[0].Equals(Left[48],.15),TEXT("left wrist follows the actual crank for one closed revolution"));
  }
  UStaticMeshComponent* Spool=nullptr;
  UStaticMeshComponent* Palm=nullptr;
  TArray<UStaticMeshComponent*> Boots;
  for(auto* Part:AnglerParts){
   if(!Part || !Part->GetStaticMesh())continue;
   const FString Name=Part->GetStaticMesh()->GetName();
   if(Name==TEXT("SM_AnglerCrank"))Spool=Part;
   if(Name==TEXT("SM_AnglerReelHand"))Palm=Part;
   if(Name==TEXT("SM_AnglerBoot"))Boots.Add(Part);
  }
  Check(Spool && Palm && Boots.Num()==2,TEXT("third person reel, glove and both boots loaded"));
  if(Spool && Palm && Boots.Num()==2){
   SaveData->bThirdPerson=true;UpdatePerspective();Rig->SetVisibility(false,true);
   double Gap=0,Travel=0;
   FVector First=FVector::ZeroVector;
   for(int32 I=0;I<=48;++I){
    CrankAngle=I*7.5f;UpdateAngler(0,UsingThirdPerson());
    const FVector Knob=Spool->GetComponentTransform().TransformPosition(FVector(5.42,-9.5,0));
    const FVector Centre=Palm->GetComponentLocation();
    Gap=FMath::Max(Gap,FVector::Dist(Knob,Centre));
    if(!I)First=Centre;
    Travel=FMath::Max(Travel,FVector::Dist(First,Centre));
   }
   Check(Palm->IsVisible() && Gap<.15 && Travel>9 && First.Equals(Palm->GetComponentLocation(),.15),
    TEXT("third person glove stays on the rotating handle for all 49 poses"));
   auto Clearance=[](UStaticMeshComponent* Boot,double X){
    const FVector Sole=Boot->GetComponentTransform().TransformPosition(FVector(X,0,-10));
    return Sole.Z-Cove::Height(Sole.X,Sole.Y);
   };
   auto Planted=[&](){
    for(auto* Boot:Boots)if(FMath::Abs(Clearance(Boot,-6))>1 || FMath::Abs(Clearance(Boot,15))>1)return false;
    return true;
   };
   Check(Planted(),TEXT("both heels and toes rest on the bank"));
   Reeling=false;Phase=EFishingPhase::Ready;
   double Lift[2]={};
   for(int32 I=0;I<40;++I){
    MoveForward(1);UpdateAngler(FrameDelta,true);
    for(int32 J=0;J<2;++J)Lift[J]=FMath::Max(Lift[J],Clearance(Boots[J],0));
   }
   Check(Lift[0]>6 && Lift[1]>6 && AnglerWalk>.8f,TEXT("walking alternates airborne feet"));
   const float Y=-1600;
   SetActorLocation(FVector(-420,Y,Cove::Height(-420,Y)));UpdateAngler(FrameDelta,true);
   Check(Planted() && AnglerWalk==0 && AnglerStride.IsNearlyZero(),TEXT("teleport resets stride and replants both boots"));
  }
  SetActorLocation(OriginalPosition);SaveData->bThirdPerson=OriginalView;
  CrankAngle=OriginalAngle;Reeling=OriginalReel;Phase=OriginalPhase;
  UpdateAngler(0,false);AnglerTip=OriginalTip;UpdatePerspective();UpdateRig(0);
 }
 bMenuOpen=true;ToggleTour();
 Check(!bMenuOpen && OnTour() && SaveData->TourCastsLeft==9,TEXT("starting a tour equips the first spot"));
 PressCast();Step(15);ReleaseMouse();MenuAction(TEXT("play"));
 Check(Phase==EFishingPhase::Ready && SaveData->TourCastsLeft==9,TEXT("cancelling a charge spends no cast"));
 PC->SetControlRotation(FRotator(-7,180,0));
 float Low=0,High=0;
 Check(!AimBand(Low,High),TEXT("aim away from habitat has no precision band"));
 PressCast();Step(25);ReleaseCast();Step(120);
 Check(Phase==EFishingPhase::Ready && SaveData->TourCastsLeft==9,TEXT("cast onto dry bank returns without spending a cast"));
 for(int32 Location=0;Location<3;++Location){
  QuickTravel(Location);
  Check(Spot==Location && LureType==Location && AimBand(Low,High) && Low<High,TEXT("each spot offers a reachable target with recommended tackle"));
  PressCast();Step(FMath::RoundToInt(45.f*(Low+High)));
  const FVector Aim=PredictCast(Charge).Landing();
  if(Location==1){TogglePerspective();Check(UsingThirdPerson() && Aim.Equals(PredictCast(Charge).Landing(),.001),TEXT("camera switch preserves launch bearing and range"));}
  ReleaseCast();
  for(int32 I=0;I<180 && Phase==EFishingPhase::Flying;++I)Tick(1.f/30.f);
  Check(Phase==EFishingPhase::Retrieving && Aim.Equals(LurePosition,.1) && LastCastQuality>.8f,TEXT("30 Hz splash matches predicted point in precision band"));
  if(Location==1){
   Check(UsingThirdPerson() && !Camera->bUsePawnControlRotation && FVector::Dist2D(Camera->GetComponentLocation(),GetActorLocation())>200 &&
       !Rig->IsVisible() && !AnglerTip.IsNearlyZero() && RodTip().Equals(AnglerTip),TEXT("third person camera follows the visible external rod"));
   SaveData->bFishingAssist=true;ToggleObserve();
   Check(bObserve && !UsingThirdPerson(),TEXT("underwater inspection supersedes third person"));
   ToggleObserve();SaveData->bFishingAssist=false;
   Check(!bObserve && UsingThirdPerson(),TEXT("underwater exit restores third person"));
  }
  Check(SaveData->TourCastsLeft==8-Location,TEXT("one debit per splash"));
  const int32 OriginalSpot=Spot;
  QuickTravel((Spot+1)%3);Check(Spot==OriginalSpot,TEXT("travel hotkey cannot cancel an active cast"));
  ReleaseMouse();float Before=PhaseTime;const float BeforeDrag=Drag;Step(120);DragUp();
  Check(PhaseTime==Before && BeforeDrag==Drag,TEXT("menu pauses fishing and ignores gameplay inputs"));
  MenuAction(TEXT("play"));
  // Follow the public spot advice. No fish coordinates or artificial strikes.
  if(Location==1)Step(90);
  if(Location==2)Step(155);
  for(int32 I=0;I<1800 && Phase==EFishingPhase::Retrieving;++I){
   const int32 Cycle=I%165;
   if(Cycle<64)ReelStart();else ReelStop();
   if(Cycle==70)Strike();
   Step(1);
  }
  Check(Phase==EFishingPhase::Bite,TEXT("recommended lure and cadence produce a natural bite"));
  if(Phase==EFishingPhase::Bite){
   Step(FMath::RoundToInt(BiteWindow*25.8f));Strike();
   for(int32 I=0;I<7200 && Phase==EFishingPhase::Fighting;++I){
    if(Fight.Move==EFightMove::Recover)ReelStart();else ReelStop();
    const float Pitch=Fight.Move==EFightMove::Dive?25.f:Fight.Move==EFightMove::Jump?-25.f:0.f;
    PC->SetControlRotation(FRotator(HookFacingPitch+Pitch,HookFacingYaw+30*Fight.RequiredSide(),0));Step(1);
   }
   if(Phase==EFishingPhase::Landing)Strike();
   if(Location==1)Check(!UsingThirdPerson() && SaveData->bThirdPerson,TEXT("net presentation preserves preferred camera"));
   Check(Phase==EFishingPhase::Landed && SaveData->TourScores[Location]==CatchScore && CatchScore>0,TEXT("default drag lands a catch and records this spot"));
   UE_LOG(LogTemp,Display,TEXT("LURE_JOURNEY spot=%d power=%.2f lure=%d fish=%s score=%d"),Location,(Low+High)*.5f,LureType,*LastCatch,CatchScore);
   if(Phase==EFishingPhase::Landed){ReleaseOrResetCast();Step(110);}
  }
  ResetCast();
  if(Location==1)Check(UsingThirdPerson(),TEXT("release returns to preferred third person view"));
 }
 Check(TourSpots()==3 && Catches==3 && SaveData->CaughtSpots==7,TEXT("all three real tour catches count toward career"));
 const int32 Total=TourTotal();CatchScore=1;RecordTourCatch();
 Check(TourTotal()==Total,TEXT("lesser score cannot replace a spot best"));
 const FString Slot=TEXT("Wildwater_Journey_")+FGuid::NewGuid().ToString(EGuidFormats::Digits);
 bool Wrote=UGameplayStatics::SaveGameToSlot(SaveData,Slot,0);
 auto* Loaded=Cast<ULureSave>(UGameplayStatics::LoadGameFromSlot(Slot,0));
 Check(Wrote && Loaded && Loaded->bThirdPerson && Loaded->TourCastsLeft==6 && Loaded->TourScores==SaveData->TourScores,TEXT("active tour survives isolated save reload"));
 UGameplayStatics::DeleteGameInSlot(Slot,0);
 if(Loaded)SaveData=Loaded;
 RestoreTour();bMenuOpen=true;ToggleTour();
 Check(!OnTour() && Total>0 && SaveData->TourBest==Total,TEXT("early settlement banks a complete tour"));
 ToggleTour();for(int32 I=0;I<9;++I)RecordTourCast();
 Check(OnTour() && SaveData->TourCastsLeft==0,TEXT("last cast remains live until resolved"));
 ResetCast();Check(!OnTour() && SaveData->TourBest==Total,TEXT("empty final cast ends incomplete run without overwriting record"));
 bMenuOpen=true;ToggleTour();SaveData->TourCastsLeft=1;SaveData->TourScores={Total,100,0};Spot=2;CatchScore=500;
 RecordTourCast();RecordTourCatch();ResetCast();
 Check(!OnTour() && SaveData->TourBest==Total+600,TEXT("fish on final cast counts before settlement"));
 GearDown();GearDown();GearDown();Check(RetrieveSpeed()==100,TEXT("slow speed lower bound"));
 GearUp();GearUp();GearUp();Check(RetrieveSpeed()==270,TEXT("fast speed upper bound"));
 for(int32 Bait=0;Bait<5;++Bait){
  EquipLure(Bait);LurePosition=TargetWater();SetPhase(EFishingPhase::Retrieving);
  for(int32 I=0;I<180;++I)UpdateLure(1.f/60.f);
  float AtRest=Depth;
  if(Bait==0)Check(Depth>.4f && Depth<.5f,TEXT("minnow suspends on pause"));
  if(Bait==3)Check(Depth<.05f,TEXT("popper floats at the surface"));
  if(Bait==4)Check(Depth>2.5f,TEXT("jig reaches deep water on pause"));
  Strike();for(int32 I=0;I<15;++I){Clock+=1.f/60.f;UpdateLure(1.f/60.f);}
  Check(FVector::Dist2D(TargetWater(),LurePosition)>15 && (Bait!=4 || Depth<AtRest-.3f),TEXT("rod snap physically moves the lure"));
  ResetCast();
 }
 UE_LOG(LogTemp,Display,TEXT("LURE_JOURNEY COMPLETE failures=%d"),Failures);
 FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
}

// Isolated, off-screen UI review. Gameplay captures use the regular live AI.
void ALurePawn::RunJourneyCapture(float Dt){
 static float Seconds=0;
 Seconds+=Dt;
 auto Crossed=[&](float At){return Seconds>=At && Seconds-Dt<At;};
 static TSet<FString> Captured;
 auto Shot=[&](const TCHAR* Name){
  if(Captured.Contains(Name) || FScreenshotRequest::IsScreenshotRequested())return;
  Captured.Add(Name);
  const FString Path=FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(),FString::Printf(TEXT("Journey-%s.png"),Name)));
  FScreenshotRequest::RequestScreenshot(Path,true,false);
 };
 if(Seconds<=Dt){bMenuOpen=true;Rig->SetVisibility(false,true);}
 if(Crossed(6))Shot(TEXT("Menu"));
 if(Crossed(7))MenuAction(TEXT("settings"));
 if(Crossed(8))Shot(TEXT("Settings"));
 if(Crossed(9))MenuAction(TEXT("help"));
 if(Crossed(10))Shot(TEXT("Help"));
 if(Crossed(11))MenuPage=5;
 if(Crossed(12))Shot(TEXT("Tour"));
 if(Crossed(13)){MenuAction(TEXT("back"));MenuAction(TEXT("play"));GoReeds();}
 if(Crossed(14.f))bCleanView=true;
 if(Crossed(15))Shot(TEXT("Reeds"));
 if(Crossed(15.6f))bCleanView=false;
 if(Crossed(16)){GoPoint();TogglePerspective();}
 if(Seconds>16 && Seconds<17.25f){OrbitYaw=-55.f*FMath::Exp(Dt*10.f);bCleanView=true;}
 if(Crossed(17.f))Shot(TEXT("Orbit"));
 if(Crossed(17.3f))bCleanView=false;
 if(Crossed(18.6f))Shot(TEXT("Point"));
 if(Crossed(19)){TogglePerspective();ReleaseMouse();ToggleTour();}
 if(Crossed(20.2f))Shot(TEXT("TourReady"));
 if(Crossed(20.5f))bCleanView=true;
 if(Crossed(21.4f))Shot(TEXT("Ready"));
 if(Crossed(21.8f))bCleanView=false;
 if(Crossed(22))TogglePerspective();
 if(Crossed(23.2f))Shot(TEXT("Third"));
 if(Crossed(24))PressCast();
 if(Phase==EFishingPhase::Charging && PhaseTime>=.50f)Shot(TEXT("Cast"));
 if(Phase==EFishingPhase::Charging && PhaseTime>.55f)ReleaseCast();
 if(Phase==EFishingPhase::Retrieving && PhaseTime>.14f)Shot(TEXT("Splash"));
 if(Phase==EFishingPhase::Retrieving){
  float In=FMath::Fmod(PhaseTime,2.75f);
  if(In<1.1f)ReelStart();else ReelStop();
  if(In>=1.2f && In-Dt<1.2f)Strike();
  if(PhaseTime>.44f && !Captured.Contains(TEXT("ThirdReel")))Shot(TEXT("ThirdReel"));
  if(PhaseTime>.78f && UsingThirdPerson())TogglePerspective();
  if(PhaseTime>.94f && !Captured.Contains(TEXT("Retrieve")))Shot(TEXT("Retrieve"));
 }
 // Shot() deduplicates accepted frames. Retry after the threshold when another readback is pending.
 if(Phase==EFishingPhase::Bite){
  if(PhaseTime>=.18f)Shot(TEXT("Bite"));
  if(PhaseTime>BiteWindow*.43f)Strike();
 }
 if(Phase==EFishingPhase::Fighting){
  if(PhaseTime>=1.f)Shot(TEXT("Fight"));
  if(PhaseTime>1.7f && !UsingThirdPerson())TogglePerspective();
  if(PhaseTime>2.4f)Shot(TEXT("ThirdFight"));
  if(PhaseTime>=4.f)SaveData->bFishingAssist=true;
  if(PhaseTime>=5.f)Shot(TEXT("Assist"));
  if(Fight.Move==EFightMove::Recover)ReelStart();else ReelStop();
  const float Pitch=Fight.Move==EFightMove::Dive?25.f:Fight.Move==EFightMove::Jump?-25.f:0.f;
  GetController()->SetControlRotation(FRotator(HookFacingPitch+Pitch,HookFacingYaw+Fight.RequiredSide()*30,0));
 }
 if(Phase==EFishingPhase::Landing){
  GetController()->SetControlRotation(FRotator(HookFacingPitch,HookFacingYaw,0));
  if(PhaseTime>.3f)Shot(TEXT("Net"));
  if(PhaseTime>.8f)Strike();
 }
 static float Review=0;
 // Only start the staged mesh comparison after the scripted natural catch,
 // journal review and release have all finished. No simulated catch is scored.
 static int32 Model=INDEX_NONE;
 static float ModelStart=0,CloseReady=0;
 if(Model==INDEX_NONE && Phase==EFishingPhase::Ready && Review>0 &&
    FParse::Param(FCommandLine::Get(),TEXT("LureModelReview"))){
  Model=0;ModelStart=Seconds;
  UE_LOG(LogTemp,Display,TEXT("LURE_MODEL_REVIEW staged=true natural_catches=%d isolated=true"),Catches);
  // The model card is transient, separate even from the capture's tour.
  SaveData=NewObject<ULureSave>(this);
  SaveData->Journal.AddDefaulted();
  CatchGrade=TEXT("预览");CatchXP=CatchScore=MilestoneXP=CollectionXP=0;
  bPersonalBest=bNewSpecies=bTrophy=false;HookQuality=0;
 }
 if(Model!=INDEX_NONE){
  if(Seconds-ModelStart>35.f || Fish.IsEmpty() || !IsValid(Fish[0]) || !CatchNet || !CatchNet->GetStaticMesh()){
   UE_LOG(LogTemp,Error,TEXT("LURE_MODEL_REVIEW FAIL staged=true species=%d missing actor, net or capture timeout"),Model);
   FPlatformMisc::RequestExitWithStatus(false,1);return;
  }
  if(Phase==EFishingPhase::Ready){
   ActiveFish=Fish[0];
   ActiveFish->SetSpecies(Model);
   // Normalize the visual scale and undo SetSpecies' cubic weight scaling.
   ActiveFish->Weight/=FMath::Pow(ActiveFish->SizeFactor,3.f);
   ActiveFish->SizeFactor=1.f;ActiveFish->SetActorScale3D(FVector::OneVector);
   const UStaticMesh* BodyMesh=ActiveFish->Body->GetStaticMesh();
   const UStaticMesh* TailMesh=ActiveFish->Tail->GetStaticMesh();
   if(!BodyMesh || !TailMesh){
    UE_LOG(LogTemp,Error,TEXT("LURE_MODEL_REVIEW FAIL staged=true missing mesh species=%d"),Model);
    FPlatformMisc::RequestExitWithStatus(false,1);return;
   }
   FCatchRecord& Card=SaveData->Journal[0];
   Card.Species=ActiveFish->SpeciesName();Card.Weight=ActiveFish->Weight;
   Card.Length=ActiveFish->LengthCm();
   Card.Lure=TEXT("模型预览");Card.ControlQuality=0;
   LastCatch=FString::Printf(TEXT("%s  ·  %.2f kg  ·  %.0f cm"),*Card.Species,Card.Weight,Card.Length);
   UE_LOG(LogTemp,Display,TEXT("LURE_MODEL_REVIEW staged=true species=%d weight=%.2f body=%s tail=%s"),
    Model,Card.Weight,*BodyMesh->GetPathName(),*TailMesh->GetPathName());
   LurePosition=CatchWaterPosition;
   SetPhase(EFishingPhase::Landed);StartCatchPresentation();
   return;
  }
  // Allow the lift to finish, then wait for each request to drain before
  // moving either the camera or the fish. No frame-rate-sensitive crossings.
  if(PhaseTime<2.f || FScreenshotRequest::IsScreenshotRequested())return;
  const FString Base=FString::Printf(TEXT("Model-%s-"),ReviewSpecies[Model]);
  const FString Net=Base+TEXT("Net"),Close=Base+TEXT("Close");
  if(!Captured.Contains(Net)){Shot(*Net);return;}
  if(!bObserve){ToggleObserve();CloseReady=Seconds+1.f;return;}
  if(Seconds<CloseReady)return;
  if(!Captured.Contains(Close)){Shot(*Close);return;}
  ToggleObserve();
  if(Model+1<UE_ARRAY_COUNT(ReviewSpecies)){
   ++Model;SetPhase(EFishingPhase::Ready);return;
  }
  UE_LOG(LogTemp,Display,TEXT("LURE_MODEL_REVIEW PASS staged=true species=4 views=8"));
  UE_LOG(LogTemp,Display,TEXT("LURE_JOURNEY_CAPTURE PASS elapsed=%.2f catches=%d scripted_inputs=true"),Seconds,Catches);
  FPlatformMisc::RequestExitWithStatus(false,0);return;
 }
 if(Phase==EFishingPhase::Landed){
  Review+=Dt;
  auto ReviewAt=[&](float T){return Review>T && Review-Dt<=T;};
  if(ReviewAt(2.f))Shot(TEXT("Catch"));
  if(ReviewAt(3.f))ToggleObserve();
  if(ReviewAt(4.f))Shot(TEXT("Close"));
  if(ReviewAt(5.f)){ToggleObserve();OpenCollection();}
  if(ReviewAt(6.f))Shot(TEXT("Collection"));
  if(ReviewAt(7.f))MenuAction(TEXT("journal"));
  if(ReviewAt(8.f))Shot(TEXT("Journal"));
  if(ReviewAt(9.f)){MenuAction(TEXT("play"));ReleaseOrResetCast();}
 }
 if(Phase==EFishingPhase::Ready && Review>0){
  UE_LOG(LogTemp,Display,TEXT("LURE_JOURNEY_CAPTURE PASS elapsed=%.2f catches=%d scripted_inputs=true"),Seconds,Catches);
  FPlatformMisc::RequestExitWithStatus(false,0);
 }else if(Seconds>110.f){
  UE_LOG(LogTemp,Error,TEXT("LURE_JOURNEY_CAPTURE FAIL phase=%d"),int32(Phase));
  FPlatformMisc::RequestExitWithStatus(false,1);
 }
}
