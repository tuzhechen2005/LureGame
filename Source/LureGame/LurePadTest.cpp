#include "LureWorld.h"
#include "LureSave.h"
#include "FishingVisuals.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "InputKeyEventArgs.h"
#include "HAL/PlatformMisc.h"
#include "UnrealClient.h"

void ALurePawn::RunPadTest(){
 int32 Errors=0;
 auto Check=[&](bool Success,const TCHAR* Label){
  UE_LOG(LogTemp,Display,TEXT("LURE_PAD %s: %s"),Success?TEXT("PASS"):TEXT("FAIL"),Label);
  Errors+=!Success;
 };
 auto* PC=Cast<APlayerController>(GetController());
 if(!PC || !PC->PlayerInput || !InputComponent){FPlatformMisc::RequestExitWithStatus(false,1);return;}
 const auto& A=EKeys::Gamepad_FaceButton_Bottom;
 const auto& B=EKeys::Gamepad_FaceButton_Right;
 const auto& X=EKeys::Gamepad_FaceButton_Left;
 const auto& Y=EKeys::Gamepad_FaceButton_Top;
 const auto& RT=EKeys::Gamepad_RightTriggerAxis;
 const auto& LT=EKeys::Gamepad_LeftTriggerAxis;
 const auto& Menu=EKeys::Gamepad_Special_Right;
 const auto& View=EKeys::Gamepad_Special_Left;
 const auto& Down=EKeys::Gamepad_DPad_Down;
 const auto& Right=EKeys::Gamepad_DPad_Right;
 auto Input=[&](FKey K,EInputEvent Event,float Value){
  PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Event,Value,Event==IE_Axis?1:-1));
  PC->PlayerInput->Tick(FrameDelta);
  PC->PlayerInput->ProcessInputStack({InputComponent},FrameDelta,false);
  TickPad(FrameDelta);
 };
 auto Axis=[&](FKey K,float V){Input(K,IE_Axis,V);};
 auto Tap=[&](FKey K){Input(K,IE_Pressed,1);Input(K,IE_Released,0);};
 FrameDelta=1.f/60.f;
 Pad.bSimulated=true;bMenuOpen=true;MenuPage=0;
 TickPad(FrameDelta);
 Check(!bUsingPad && SaveData->bFramePacing && SaveData->bPadVibration,TEXT("default desktop prompts, pacing and vibration"));
 Axis(EKeys::Gamepad_LeftX,.13f);Axis(EKeys::Gamepad_RightY,.1f);
 Check(!bUsingPad && Pad.Move.IsNearlyZero() && Pad.Look.IsNearlyZero(),TEXT("idle stick noise ignored"));
 Axis(EKeys::Gamepad_LeftX,0);Axis(EKeys::Gamepad_RightY,0);
 Axis(EKeys::Gamepad_LeftY,-.85f);
 Check(bUsingPad && PadFocus==1,TEXT("left stick takes focus and moves one item"));
 Axis(EKeys::Gamepad_LeftY,0);Tap(EKeys::Gamepad_DPad_Up);
 Check(PadFocus==0 && bMenuOpen,TEXT("d-pad returns to first action"));
 Tap(A);
 Check(!bMenuOpen && bStarted && Phase==EFishingPhase::Ready,TEXT("A enters free play"));
 Tap(View);Check(bMenuOpen && MenuPage==7,TEXT("View opens the trail map"));
 Tap(Right);Tap(A);
 Check(!bMenuOpen && Tracking==4,TEXT("route selected via d-pad and A"));
 Tap(B);Tap(View);Tap(B);Check(!bMenuOpen && !Tracking,TEXT("cancel navigation and return from map"));
 Tap(Menu);for(int32 I=0;I<3;++I)Tap(Down);Tap(A);
 Check(MenuPage==6 && bMenuOpen,TEXT("open workshop without a pointer"));
 SaveData->WorkshopPoints=10;
 Tap(Right);Tap(X);Tap(A);
 Check(SaveData->EquippedRod==1 && SaveData->WorkshopPoints==7,TEXT("X upgrades, A applies a rod"));
 Tap(B);Tap(Down);Tap(A);Tap(A);
 Check(MenuPage==8 && SaveData->PinnedNote==0,TEXT("pin a note with A"));
 Tap(B);for(int32 I=0;I<3;++I)Tap(Down);Tap(A);Tap(Right);Tap(Down);
 Check(FString(PadMenuAction())==TEXT("pacing"),TEXT("navigate to adaptive resolution"));
 Tap(A);Check(!SaveData->bFramePacing,TEXT("turn adaptive resolution off"));Tap(A);
 Tap(EKeys::Gamepad_DPad_Left);for(int32 I=0;I<3;++I)Tap(Down);Tap(A);
 Check(!SaveData->bPadVibration,TEXT("toggle vibration from settings"));
 Tap(Menu);Check(!bMenuOpen,TEXT("Menu resumes directly from settings"));
 Axis(EKeys::Gamepad_LeftY,.65f);
 Check(Pad.Move.Y>.4 && Pad.Move.Y<.8,TEXT("partial stick travel preserves analog walking speed"));
 Tap(EKeys::Gamepad_LeftThumbstick);
 Check(Pad.bSprint,TEXT("LS toggles sprint"));
 Axis(EKeys::Gamepad_LeftY,0);
 const FRotator Before=PC->GetControlRotation();
 Axis(EKeys::Gamepad_RightX,.75f);Axis(EKeys::Gamepad_RightX,0);
 const float Fast=FMath::Abs(FMath::FindDeltaAngleDegrees(PC->GetControlRotation().Yaw,Before.Yaw));
 PC->SetControlRotation(Before);Axis(LT,1);Axis(EKeys::Gamepad_RightX,.75f);Axis(EKeys::Gamepad_RightX,0);
 const float Slow=FMath::Abs(FMath::FindDeltaAngleDegrees(PC->GetControlRotation().Yaw,Before.Yaw));
 Check(Fast>.4f && Slow>.1f && Slow<Fast*.45f,TEXT("LT fine aim has lower sensitivity"));
 Axis(LT,0);
 Input(Y,IE_Pressed,1);TickPad(.56f);Input(Y,IE_Released,0);
 Check(bCleanView && !UsingThirdPerson(),TEXT("hold Y hides HUD without toggling perspective"));
 Input(Y,IE_Pressed,1);TickPad(.56f);Input(Y,IE_Released,0);
 Check(!bCleanView && !UsingThirdPerson(),TEXT("hold Y again restores HUD"));
 Tap(Y);
 const float Zoom=OrbitRange,BeforeZoomDrag=Drag;
 PC->InputKey(FInputKeyEventArgs::CreateSimulated(LT,IE_Axis,1,1));
 Tap(EKeys::Gamepad_RightShoulder);
 Check(OrbitRange<Zoom && Drag==BeforeZoomDrag,TEXT("simultaneous LT and RB zoom without changing drag"));
 Axis(EKeys::Gamepad_RightX,.8f);
 Check(UsingThirdPerson() && FreeLook() && OrbitRange<Zoom && OrbitYaw>0,TEXT("third-person LT orbit and RB zoom"));
 Axis(EKeys::Gamepad_RightX,0);Axis(LT,0);Tap(Y);
 Tap(Right);Tap(Down);
 Check(LureType==1 && RetrieveGear==0,TEXT("change lure and retrieve speed"));
 Tap(EKeys::Gamepad_DPad_Left);Tap(EKeys::Gamepad_DPad_Up);Tap(X);
 Axis(RT,.09f);Check(Phase==EFishingPhase::Ready,TEXT("trigger noise cannot start a cast"));
 Axis(RT,.84f);Axis(RT,.18f);
 Check(Phase==EFishingPhase::Charging,TEXT("trigger hysteresis holds the charge"));
 Charge=.53f;Axis(RT,0);
 Check(Phase==EFishingPhase::Flying && CastPath.Duration>0,TEXT("release RT launches a real cast"));
 Axis(RT,.7f);SetPhase(EFishingPhase::Retrieving);TickPad(FrameDelta);
 Check(IsReeling(),TEXT("press RT in flight to start winding at splash"));
 Axis(RT,0);Tap(A);
 Check(!IsReeling() && TwitchAge()<.01f,TEXT("release stops reel and A twitches"));
 Tap(B);Axis(RT,.6f);Tap(Menu);Tap(Menu);
 Check(!bMenuOpen && Phase==EFishingPhase::Ready,TEXT("pause cancels charge, held RT stays disarmed on return"));
 Axis(RT,0);Axis(RT,.85f);Pad.bLost=true;TickPad(FrameDelta);
 Check(bMenuOpen && Phase==EFishingPhase::Ready && !Reeling,TEXT("device disconnect never launches a cast"));
 Axis(RT,0);Tap(Menu);Tap(X);
 ActiveFish=Fish[0];LurePosition=TargetWater();SetPhase(EFishingPhase::Bite);
 PhaseTime=.43f*BiteWindow;Tap(A);
 Check(Phase==EFishingPhase::Fighting && HookQuality>.9f,TEXT("A sets hook at the second tap"));
 Tap(B);Check(Phase==EFishingPhase::Fighting && !Pad.bAbandonArmed,TEXT("short B cannot abandon a hooked fish"));
 SaveData->bFishingAssist=true;
 Tap(EKeys::Gamepad_RightThumbstick);
 Input(B,IE_Pressed,1);
 Check(!bObserve && !Pad.bAbandonArmed,TEXT("B to leave observation cannot arm abandonment"));
 Input(B,IE_Released,0);Tap(Menu);Input(B,IE_Pressed,1);
 Check(!bMenuOpen && !Pad.bAbandonArmed,TEXT("B to resume cannot arm abandonment"));
 Input(B,IE_Released,0);Input(B,IE_Pressed,1);
 Check(Pad.bAbandonArmed,TEXT("a fresh fight press arms abandonment until release"));
 Input(B,IE_Released,0);
 const float StartDrag=Drag;Tap(EKeys::Gamepad_LeftShoulder);
 Check(Drag<StartDrag,TEXT("LB loosens drag"));Tap(EKeys::Gamepad_RightShoulder);
 Check(FMath::IsNearlyEqual(Drag,StartDrag),TEXT("RB tightens drag"));
 Axis(EKeys::Gamepad_LeftX,-1);Axis(EKeys::Gamepad_LeftY,.97f);TickEncounter(FrameDelta);
 Check(RodSideInput<-.6f && RodLiftInput>.6f,TEXT("left stick controls both rod axes while fighting"));
 Axis(EKeys::Gamepad_LeftX,0);Axis(EKeys::Gamepad_LeftY,0);
 Fight.Move=EFightMove::Recover;Fight.MoveTime=Fight.PumpOpenTime()+.1f;Fight.Tension=.55f;
 Axis(RT,.85f);Tap(A);
 Check(Fight.PumpCount==1 && Fight.PumpRemaining>0,TEXT("RT with A pumps during a clean recovery"));
 Tap(A);Check(Fight.PumpCount==1,TEXT("a second press cannot double the same recovery"));Axis(RT,0);
 SetPhase(EFishingPhase::Landing);Tap(A);
 Check(Phase==EFishingPhase::Landed && Catches==1,TEXT("A nets the fish"));
 Tap(EKeys::Gamepad_RightThumbstick);Axis(EKeys::Gamepad_RightX,.8f);TickPhoto(FrameDelta);
 Check(bObserve && PhotoAngle>0,TEXT("inspect and rotate the catch"));
 Axis(EKeys::Gamepad_RightX,0);Tap(X);
 Check(bPhotoQueued,TEXT("X queues a photo without taking a real player photo"));
 Tap(B);Tap(B);Check(Phase==EFishingPhase::Releasing && !bPhotoQueued,TEXT("exit inspection and release with B"));
 Tap(EKeys::H);Check(!bUsingPad,TEXT("keyboard restores desktop prompts"));
 UE_LOG(LogTemp,Display,TEXT("LURE_PAD COMPLETE failures=%d"),Errors);
 FPlatformMisc::RequestExitWithStatus(false,Errors?1:0);
}

void ALurePawn::RunPadCapture(float Dt){
 static int32 Index=0;
 static float Seconds=0;
 Seconds+=Dt;
 if(Seconds<2.5f)return;
 Seconds=0;
 Pad.bSimulated=true;PadActive(true);
 if(Index==0){bMenuOpen=true;MenuPage=0;SyncPadMenu();}
 if(Index==1){MenuAction(TEXT("help"));SyncPadMenu();}
 if(Index==2){MenuAction(TEXT("settings"));SyncPadMenu();PadFocus=5;}
 if(Index==3){MenuAction(TEXT("workshop"));SyncPadMenu();}
 if(Index==4){MenuAction(TEXT("play"));AlignCast();}
 if(Index==5){PressCast();Charge=.55f;}
 if(Index==6){ResetCast();TogglePerspective();}
 if(Index==7){ToggleMap();SyncPadMenu();}
 if(Index==8){MenuAction(TEXT("notes"));SyncPadMenu();}
 if(Index>=9){FPlatformMisc::RequestExit(false);return;}
 const TCHAR* Names[]={TEXT("Home"),TEXT("Guide"),TEXT("Settings"),TEXT("Workshop"),TEXT("Ready"),TEXT("Cast"),TEXT("Third"),TEXT("Map"),TEXT("Notes")};
 const FString File=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("PadFrames")/(FString(Names[Index])+TEXT(".png")));
 FScreenshotRequest::RequestScreenshot(File,true,false);
 UE_LOG(LogTemp,Display,TEXT("PAD_FRAME %s"),Names[Index]);++Index;
}
