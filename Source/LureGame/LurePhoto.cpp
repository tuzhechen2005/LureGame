#include "LureWorld.h"
#include "LureSave.h"
#include "FishingVisuals.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/Archive.h"
#include "UnrealClient.h"

namespace CatchPhoto {
bool Recorded(const ALurePawn& Pawn,const ALureFish* Fish){
 if(Pawn.bMenuOpen || Pawn.Phase!=EFishingPhase::Landed || !IsValid(Fish) ||
    !Pawn.SaveData || Pawn.Catches<=0 || Pawn.SaveData->TotalCatches!=Pawn.Catches ||
    Pawn.SaveData->Journal.IsEmpty())return false;
 const FCatchRecord& Entry=Pawn.SaveData->Journal[0];
 return Entry.Score>0 && Entry.SpotId==Pawn.Spot && Entry.Species==Fish->SpeciesName() &&
   Entry.LegendId==Fish->LegendId && Entry.Weight==Fish->Weight;
}

FString NextFile(const FCatchRecord& Catch){
 // Rendered regression shots stay separate from the player's album.
 const TCHAR* Subdir=FParse::Param(FCommandLine::Get(),TEXT("LurePhotoCapture"))?
    TEXT("Trails/CameraTest"):TEXT("Photos");
 const FString Folder=FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(),Subdir));
 auto& Files=IFileManager::Get();
 if(!Files.DirectoryExists(*Folder) && !Files.MakeDirectory(*Folder,true))return {};
 FString Name=Catch.Species;
 if(Catch.LegendId>=0)Name+=TEXT("_")+ALurePawn::LegendName(Catch.LegendId);
 const FString Prefix=FString::Printf(TEXT("%s_%s_%s_%.2fkg"),
  *FDateTime::Now().ToString(TEXT("%Y-%m-%d_%H%M%S")),*ALurePawn::SpotLabel(Catch.SpotId),*Name,Catch.Weight);
 // The camera can be used more than once on the same second and even
 // from two game instances sharing the same local profile.
 const FString Stem=FPaths::MakeValidFileName(Prefix);
 FString Path;
 do{
  Path=FPaths::Combine(Folder,Stem+TEXT("_")+FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(12)+TEXT(".png"));
 }while(Files.FileExists(*Path));
 return Path;
}

bool Complete(const FString& Path){
 // UE clears the global screenshot request even when a disk write fails.
 // Check the PNG signature and final chunk before reporting a saved photo.
 if(Path.IsEmpty())return false;
 TUniquePtr<FArchive> Read(IFileManager::Get().CreateFileReader(*Path,FILEREAD_Silent));
 if(!Read || Read->TotalSize()<45)return false;
 const uint8 Header[]={137,80,78,71,13,10,26,10};
 const uint8 Footer[]={73,69,78,68,174,66,96,130};
 uint8 Bytes[8]={};
 Read->Serialize(Bytes,sizeof(Bytes));
 if(Read->IsError() || FMemory::Memcmp(Bytes,Header,sizeof(Bytes)))return false;
 Read->Seek(Read->TotalSize()-sizeof(Bytes));
 Read->Serialize(Bytes,sizeof(Bytes));
 return !Read->IsError() && !FMemory::Memcmp(Bytes,Footer,sizeof(Bytes));
}

void Rotate(float& Angle,float Input,float Dt){
 Angle=FMath::Clamp(Angle+Input*Dt*48.f,-48.f,48.f);
}
}

void ALurePawn::TakeCatchPhoto(){
 if(bTakingPhoto || bPhotoQueued || !CatchPhoto::Recorded(*this,ActiveFish))return;
 bPhotoQueued=true;
 if(PhaseTime<1.5f){
  PhotoNotice=TEXT("等抄网提稳后自动拍摄");
  PhotoLife=1.5f-PhaseTime;
 }
}

void ALurePawn::TickPhoto(float Dt){
 if(!bMenuOpen)PhotoLife=FMath::Max(0.f,PhotoLife-Dt);
 if(bTakingPhoto){
  const bool Ours=FScreenshotRequest::IsScreenshotRequested() && FScreenshotRequest::GetFilename()==PendingPhoto;
  if(Ours && (bMenuOpen || Phase!=EFishingPhase::Landed || FPlatformTime::Seconds()-PhotoRequestedAt>5.)){
   // Cancel only our own request. The renderer normally restores this flag
   // after a completed readback, which won't run on an interrupted frame.
   FScreenshotRequest::Reset();GAreScreenMessagesEnabled=GScreenMessagesRestoreState;
  }else if(Ours)return;
  bTakingPhoto=false;
  const bool Saved=CatchPhoto::Complete(PendingPhoto);
  if(Saved)LastPhotoFile=PendingPhoto;
  PhotoNotice=Saved?TEXT("留影已保存 · Saved/Photos"):TEXT("留影未保存，请检查磁盘空间后按 P 重试");
  PhotoLife=3.f;
  UE_LOG(LogTemp,Display,TEXT("LURE_PHOTO saved=%d angle=%.1f close=%d path=%s"),Saved,PhotoAngle,bObserve,*PendingPhoto);
  PendingPhoto.Empty();
 }
 if(FParse::Param(FCommandLine::Get(),TEXT("LurePhotoCapture")))RunPhotoCapture(Dt);
 if(bMenuOpen || Phase!=EFishingPhase::Landed || !ActiveFish){
  if(bPhotoQueued){bPhotoQueued=false;PhotoLife=0;}
  return;
 }
 if(auto* PC=Cast<APlayerController>(GetController())){
  const float Input=float(PC->IsInputKeyDown(EKeys::Right))-float(PC->IsInputKeyDown(EKeys::Left));
  CatchPhoto::Rotate(PhotoAngle,Input!=0?Input:float(Pad.Look.X),Dt);
 }
 if(!bPhotoQueued || PhaseTime<1.5f)return;
 bPhotoQueued=false;
 if(!CatchPhoto::Recorded(*this,ActiveFish))return;
 if(FScreenshotRequest::IsScreenshotRequested()){
  PhotoNotice=TEXT("截图正在处理中，稍后按 P 重试");PhotoLife=2.f;return;
 }
 PendingPhoto=CatchPhoto::NextFile(SaveData->Journal[0]);
 if(PendingPhoto.IsEmpty()){
  PhotoNotice=TEXT("无法创建照片目录 · 请检查 Saved 写入权限");PhotoLife=3.f;return;
 }
 bTakingPhoto=true;
 PhotoLife=0;
 PhotoRequestedAt=FPlatformTime::Seconds();
 // Suppress Slate here. The pawn's bTakingPhoto also suppresses canvas
 // elements, including the warning drawn independently of clean-view mode.
 FScreenshotRequest::RequestScreenshot(PendingPhoto,false,false);
}

void ALurePawn::RunPhotoCapture(float Dt){
 // Rendered check. Only discovery is pre-established. The actual catch
 // must pass selection, pursuit, hook timing, fighting and manual netting.
 struct FPhotoTrial {
  TWeakObjectPtr<ALurePawn> Pawn;
  TSet<FString> Paths;
  float Power=0,PreviousTime=0,LastShot=0;
  int32 Id=0,Shots=0;
  bool Started=false,Finished=false,MenuCheck=false,Awaiting=false;
  EFishingPhase Previous=EFishingPhase::Ready;
 };
 static FPhotoTrial State;
 if(State.Pawn.Get()!=this || Clock<State.PreviousTime){State=FPhotoTrial();State.Pawn=this;}
 State.PreviousTime=Clock;
 if(State.Finished || Clock<1.f)return;
 auto Finish=[&](bool Good,const TCHAR* Reason){
  State.Finished=true;
  UE_LOG(LogTemp,Display,TEXT("LURE_PHOTO_CAPTURE %s elapsed=%.2f catches=%d photos=%d reason=%s"),
         Good?TEXT("PASS"):TEXT("FAIL"),Clock,Catches,State.Paths.Num(),Reason);
  FPlatformMisc::RequestExitWithStatus(false,Good?0:1);
 };
 auto* PC=Cast<APlayerController>(GetController());
 if(!PC || !SaveData || Clock>130.f){Finish(false,TEXT("no player or timeout"));return;}
 if(!State.Started){
  State.Started=true;SaveData->DiscoveredPonds|=3;MenuAction(TEXT("play"));
  TakeCatchPhoto();
  if(bPhotoQueued || bTakingPhoto){Finish(false,TEXT("photo allowed before netting"));return;}
 }
 if(bMenuOpen){
  if(!State.MenuCheck || bPhotoQueued || bTakingPhoto){Finish(false,TEXT("menu failed to cancel pending shot"));return;}
  MenuAction(TEXT("play"));
 }
 const EFishingPhase Before=State.Previous;State.Previous=Phase;
 switch(Phase){
 case EFishingPhase::Ready:{
  if(Before==EFishingPhase::Releasing){
   if(bObserve || bCleanView || PhotoAngle!=0 || ActiveFish || Catches!=State.Id+1 || UsingThirdPerson()!=(State.Id==1)){
    Finish(false,TEXT("release did not restore the preferred camera"));return;
   }
   if(++State.Id==2){
    bool Intact=State.Paths.Num()==4;
    for(const FString& Path:State.Paths)Intact&=CatchPhoto::Complete(Path);
    Finish(Intact,TEXT("natural catches, two angles, unique PNGs and both release cameras"));return;
   }
   State.Shots=0;TogglePerspective();
  }else if(Before!=EFishingPhase::Ready){Finish(false,TEXT("cast or fight lost"));return;}
  MenuAction(State.Id==0?TEXT("spot3"):TEXT("spot4"));
  for(int32 I=0;I<4 && TimeOfDay!=(State.Id==0?2:0);++I)MenuAction(TEXT("time"));
  for(int32 I=0;I<4 && State.Id==1 && Weather!=2;++I)MenuAction(TEXT("weather"));
  AlignCast();float Low=0,High=0;
  if(!AimBand(Low,High)){Finish(false,TEXT("no aim band"));return;}
  State.Power=(Low+High)*.5f;PressCast();break;
 }
 case EFishingPhase::Charging:if(Charge>=State.Power-Dt/3.f)ReleaseCast();break;
 case EFishingPhase::Flying:break;
 case EFishingPhase::Retrieving:
  if(State.Id==0){
   if(TwitchAge()>=1.f)Strike();
  }else if(PhaseTime>=2.27f){
   if(FMath::Fmod(PhaseTime-2.27f,2.f)<1.17f)ReelStart();else ReelStop();
  }
  break;
 case EFishingPhase::Bite:
  if(BiteProgress()>=.42f)Strike();
  break;
 case EFishingPhase::Fighting:{
  if(Fight.Move==EFightMove::Recover)ReelStart();else ReelStop();
  const float Goal=Fight.IsSurging()?.40f:.55f;
  if(Drag>Goal+.02f)DragDown();else if(Drag<Goal-.02f)DragUp();
  const float Lift=Fight.Move==EFightMove::Dive?22.f:Fight.Move==EFightMove::Jump?-22.f:0.f;
  const float Side=Fight.Move==EFightMove::HeadShake?1.f:Fight.RequiredSide();
  PC->SetControlRotation(FRotator(HookFacingPitch+Lift,HookFacingYaw+Side*26.f,0));
  break;
 }
 case EFishingPhase::Landing:
  PC->SetControlRotation(FRotator(HookFacingPitch,HookFacingYaw,0));
  if(PhaseTime>.4f)Strike();
  break;
 case EFishingPhase::Landed:{
  if(!State.MenuCheck){
   State.MenuCheck=true;TakeCatchPhoto();ReleaseMouse();return;
  }
  if(State.Awaiting){
   const FCatchRecord& Entry=SaveData->Journal[0];
   if(Entry.LegendId!=State.Id || State.Paths.Contains(LastPhotoFile) || !CatchPhoto::Complete(LastPhotoFile) ||
      !LastPhotoFile.Contains(SpotName()) || !LastPhotoFile.Contains(Entry.Species) ||
      !LastPhotoFile.Contains(FString::Printf(TEXT("%.2fkg"),Entry.Weight))){
    Finish(false,TEXT("missing, incomplete or duplicate photo"));return;
   }
   State.Paths.Add(LastPhotoFile);State.Awaiting=false;State.LastShot=Clock;
   ++State.Shots;
   if(State.Shots==1)ToggleObserve();
  }
  if(State.Shots==2){
   if(Clock-State.LastShot>.55f)ReleaseOrResetCast();
   return;
  }
  if(Before!=Phase && State.Id==1)ToggleObserve();
  if(State.Shots==1 && FMath::Abs(PhotoAngle)<22.f)CatchPhoto::Rotate(PhotoAngle,State.Id==0?1.f:-1.f,Dt);
  if(PhaseTime>2.15f && Clock-State.LastShot>1.f){
   TakeCatchPhoto();
   if(!bPhotoQueued){Finish(false,TEXT("photo not queued for recorded catch"));return;}
   State.Awaiting=true;
  }
  break;
 }
 case EFishingPhase::Releasing:break;
 }
}
