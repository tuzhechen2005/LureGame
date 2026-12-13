#include "LureWorld.h"
#include "LureSave.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"

namespace FieldNotes {
// Append-only order. The completion bits live longer than the 100-catch log.
struct FGoal {
 const TCHAR* Name;
 const TCHAR* Condition;
 const TCHAR* Hint;
 int32 Reward;
};
constexpr FGoal Goals[]={
 {TEXT("三湾准刺"),TEXT("主湖三处标点各钓获一尾，刺鱼均达 80%"),TEXT("主湖各点刺鱼 80%"),3},
 {TEXT("林间水花"),TEXT("林隐塘用水面波爬钓获普通鱼，控鱼达 80%"),TEXT("林隐塘波爬控鱼 80%"),3},
 {TEXT("雾里银光"),TEXT("白雾潭用旋转亮片钓获普通鱼，线况达 90%"),TEXT("白雾潭亮片线况 90%"),3},
 {TEXT("夜雨听口"),TEXT("夜晚小雨中抄鱼上岸，刺鱼达 85%"),TEXT("夜雨刺鱼 85%"),4},
 {TEXT("化险为夷"),TEXT("成功解挂后，同一竿继续作钓并上鱼"),TEXT("解挂后同一竿上鱼"),4},
 {TEXT("双潭传奇"),TEXT("分别钓获断尾之王和白色幽灵"),TEXT("双潭各钓获一条传说鱼"),6}
};
constexpr int32 Total=UE_ARRAY_COUNT(Goals);
constexpr int32 Mask=(1<<Total)-1;
int32 Bits(int32 Value){return FMath::CountBits(uint32(Value));}
bool Available(const ULureSave& Save,int32 Id){
 return Id>=0 && Id<Total && !(Save.CompletedNotes&(1<<Id));
}
void Pin(ULureSave& Save,int32 Id){
 if(Available(Save,Id))Save.PinnedNote=Save.PinnedNote==Id?INDEX_NONE:Id;
}

// Live-only context is supplied at landing. Earlier journal entries do not
// contain weather or a history of snags, so these two goals never backfill.
int32 Evidence(ULureSave& Save,const FCatchRecord& Entry,bool NightRain=false,bool Freed=false){
 if(Entry.Species.IsEmpty() || !(Entry.Weight>0.f))return 0;
 int32 Proven=0;
 if(Entry.SpotId>=0 && Entry.SpotId<3 && Entry.HookQuality>=.80f)
  Save.MainLakeTargets|=1<<Entry.SpotId;
 if(Entry.LegendId<0 && Entry.SpotId==3 && Entry.Lure==ALurePawn::LureLabel(3) && Entry.ControlQuality>=.80f-1.e-6f)
  Proven|=1<<1;
 if(Entry.LegendId<0 && Entry.SpotId==4 && Entry.Lure==ALurePawn::LureLabel(2) && Entry.LineCondition>=.90f)
  Proven|=1<<2;
 if(NightRain && Entry.HookQuality>=.85f)Proven|=1<<3;
 if(Freed)Proven|=1<<4;
 return Proven;
}
int32 Award(ULureSave& Save,int32 Proven){
 if((Save.MainLakeTargets&7)==7)Proven|=1;
 if((Save.LegendsCaught&3)==3)Proven|=1<<5;
 const int32 Fresh=Proven&Mask&~Save.CompletedNotes;
 Save.CompletedNotes|=Fresh;
 if(!Available(Save,Save.PinnedNote))Save.PinnedNote=INDEX_NONE;
 int32 Bonus=0;
 for(int32 Id=0;Id<Total;++Id)if(Fresh&(1<<Id))Bonus+=Goals[Id].Reward;
 if(Bonus)Save.WorkshopPoints=int32(FMath::Clamp<int64>(int64(Save.WorkshopPoints)+Bonus,0,MAX_int32));
 return Fresh;
}
FString Progress(const ULureSave& Save,int32 Id,bool Pad){
 if(Id==0){
  FString Missing;
  for(int32 Spot=0;Spot<3;++Spot)if(!(Save.MainLakeTargets&(1<<Spot))){
   if(!Missing.IsEmpty())Missing+=TEXT("、");
   Missing+=ALurePawn::SpotLabel(Spot);
  }
  return FString::Printf(TEXT("%d/3    还差%s"),Bits(Save.MainLakeTargets&7),*Missing);
 }
 if(Id==5){
  if((Save.LegendsCaught&3)==0)return Pad?TEXT("0/2    View 查看传说鱼线索"):TEXT("0/2    M 查看传说鱼线索");
  return (Save.LegendsCaught&1)?TEXT("1/2    还差白色幽灵"):TEXT("1/2    还差断尾之王");
 }
 if(Id==1 && !(Save.DiscoveredPonds&1))return TEXT("沿橙色路桩寻找林隐塘");
 if(Id==2 && !(Save.DiscoveredPonds&2))return TEXT("沿蓝色路桩寻找白雾潭");
 if(Id==3)return TEXT("可在环境设置选择夜晚和小雨");
 if(Id==4)return Pad?TEXT("挂底后松开 RT 半秒，再按 A 解挂"):TEXT("挂底后先松线，再按空格解挂");
 return Id==1?TEXT("回气时收线，急冲时反压"):TEXT("留意石岸磨线，避免强拉");
}
} // namespace FieldNotes

void ALurePawn::RestoreFieldNotes(){
 if(!SaveData)return;
 SaveData->CompletedNotes=FMath::Max(0,SaveData->CompletedNotes)&FieldNotes::Mask;
 SaveData->MainLakeTargets=FMath::Max(0,SaveData->MainLakeTargets)&7;
 int32 Proven=0;
 for(const FCatchRecord& Entry:SaveData->Journal)Proven|=FieldNotes::Evidence(*SaveData,Entry);
 FieldNotes::Award(*SaveData,Proven);
}

void ALurePawn::RecordFieldNotes(){
 NoteReward.Empty();
 if(!SaveData || SaveData->Journal.IsEmpty())return;
 const int32 Proven=FieldNotes::Evidence(*SaveData,SaveData->Journal[0],TimeOfDay==3 && Weather==3,bFreedThisCast);
 const int32 Fresh=FieldNotes::Award(*SaveData,Proven);
 if(!Fresh)return;
 int32 Points=0;
 FString Title;
 for(int32 Id=0;Id<FieldNotes::Total;++Id)if(Fresh&(1<<Id)){
  Points+=FieldNotes::Goals[Id].Reward;
  Title=FieldNotes::Goals[Id].Name;
 }
 if(FieldNotes::Bits(Fresh)>1)Title=FString::Printf(TEXT("完成 %d 项"),FieldNotes::Bits(Fresh));
 NoteReward=FString::Printf(TEXT("手记    %s    工坊点 +%d"),*Title,Points);
}

FString ALurePawn::NoteHint() const {
 if(!SaveData || !FieldNotes::Available(*SaveData,SaveData->PinnedNote))return {};
 return FString(bUsingPad?TEXT("手记   "):TEXT("N   "))+FieldNotes::Goals[SaveData->PinnedNote].Hint;
}

void ALurePawn::ToggleNotePin(int32 Id){
 if(!bMenuOpen || MenuPage!=8 || !SaveData || !FieldNotes::Available(*SaveData,Id))return;
 FieldNotes::Pin(*SaveData,Id);
 SaveSession();
}

void ALurePawn::OpenFieldNotes(){
 if(!SaveData)return;
 if(bMenuOpen && MenuPage==8){
  MenuPage=0;
  if(bStarted)MenuAction(TEXT("play"));
  return;
 }
 if(!bMenuOpen)ReleaseMouse();
 MenuPage=8;
}

void ALureHUD::DrawFieldNotes(ALurePawn& Pawn){
 using namespace FieldNotes;
 ULureSave& Save=*Pawn.SaveData;
 auto* PC=GetOwningPlayerController();
 using Color=FLinearColor;
 const Color Ink(.005f,.017f,.024f),Paper(.95f,.958f,.87f),Mist(.55f,.68f,.69f);
 const Color Mint(.23f,.88f,.69f),Gold(1.f,.64f,.20f),Wash(.022f,.065f,.074f),Edge(.16f,.32f,.33f,.48f);
 const float Ratio=FMath::Min(Canvas->SizeX/1280.f,Canvas->SizeY/720.f);
 const float X0=(Canvas->SizeX-1280*Ratio)*.5f,Y0=(Canvas->SizeY-720*Ratio)*.5f;
 float MX=0,MY=0;
 const bool Cursor=PC->GetMousePosition(MX,MY),Click=Cursor && PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
 const bool Pad=Pawn.bUsingPad && !Click;
 MX=(MX-X0)/Ratio;MY=(MY-Y0)/Ratio;
 auto Hit=[&](float X,float Y,float W,float H){return !Pad && Cursor && MX>=X && MX<X+W && MY>=Y && MY<Y+H;};
 auto Box=[&](float X,float Y,float W,float H,Color C){
  DrawRect(C,X0+X*Ratio,Y0+Y*Ratio,W*Ratio,H*Ratio);
 };
 auto FocusFrame=[&](float X,float Y,float W,float H){
  Box(X-3,Y-3,W+6,2,Gold);Box(X-3,Y+H+1,W+6,2,Gold);
  Box(X-3,Y-1,2,H+2,Gold);Box(X+W+1,Y-1,2,H+2,Gold);
 };
 auto Label=[&](const FString& Text,float X,float Y,float Size,Color C){
  const FSlateFontInfo Font(ChineseFont,FMath::Max(1,FMath::RoundToInt(Size*Ratio*.75f)));
  FCanvasTextItem Item(FVector2D(X0+X*Ratio,Y0+Y*Ratio),FText::FromString(Text),Font,C);
  Canvas->DrawItem(Item);
 };
 DrawRect(Color(.005f,.017f,.024f,.5f),0,0,Canvas->SizeX,Canvas->SizeY);
 Box(60,42,1160,636,Color(.005f,.017f,.024f,.965f));
 Label(TEXT("野水手记"),104,74,38,Paper);
 Label(TEXT("W I L D W A T E R     /     F I E L D   N O T E S"),302,97,14,Mint);
 const int32 Finished=Bits(Save.CompletedNotes&Mask);
 Label(FString::Printf(TEXT("已完成   %d / %d"),Finished,Total),856,87,20,Gold);
 for(int32 I=0;I<Total;++I)Box(1023+I*23,101,18,5,I<Finished?Gold:Edge);
 Box(106,150,1054,1,Edge);
 Label(Pad?TEXT("十字键或左摇杆选择，按 A 追踪或取消。所有目标同时记录，每项仅奖励一次。"):
  TEXT("单击或按数字 1–6 追踪一项，再选一次取消。所有目标同时记录，每项仅奖励一次。"),106,163,16,Mist);
 const FKey Keys[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six};
 int32 Pick=INDEX_NONE;
 for(int32 I=0;I<Total;++I){
  const float X=106+(I%2)*536,Y=206+(I/2)*119;
  const bool Done=(Save.CompletedNotes&(1<<I))!=0,Tracked=Save.PinnedNote==I;
  const bool Hover=!Done && (Pad?Pawn.PadFocus==I:Hit(X,Y,518,108));
  const Color Accent=Done?Gold:Tracked||Hover?Mint:Mist;
  Box(X,Y,518,108,Tracked||Hover?Color(.034f,.119f,.128f):Wash);
  if(Pad && Hover)FocusFrame(X,Y,518,108);
  Box(X,Y,3,108,Done?Gold:Tracked||Hover?Mint:Edge);
  Label(FString::Printf(TEXT("0%d"),I+1),X+18,Y+14,16,Accent);
  Label(Goals[I].Name,X+56,Y+9,22,Paper);
  Label(Done?TEXT("已完成"):Tracked?TEXT("追踪中"):Hover?(Pad?TEXT("A 追踪"):TEXT("点击追踪")):TEXT("未完成"),X+419,Y+14,15,Accent);
  Label(Goals[I].Condition,X+19,Y+44,17,Paper);
  Label(Done?TEXT("奖励已计入工坊"):Progress(Save,I,Pad),X+19,Y+76,15,Done?Gold:Mist);
  Label(FString::Printf(TEXT("工坊点 +%d"),Goals[I].Reward),X+408,Y+75,15,Gold);
  if(!Done && ((Hover && Click) || PC->WasInputKeyJustPressed(Keys[I])))Pick=I;
 }
 const bool Back=Pad?Pawn.PadFocus==Total:Hit(106,592,189,48),Play=Hit(932,592,228,48);
 Box(106,592,189,48,Back?Edge:Wash);
 if(Pad && Back)FocusFrame(106,592,189,48);
 Label(Pad?TEXT("B    返回"):TEXT("Esc    返回"),124,603,18,Back?Mint:Paper);
 const FString Hint=Pawn.NoteHint();
 Label(Finished==Total?TEXT("六项完成，手记已集齐"):Hint.IsEmpty()?TEXT("选择目标后，岸边会显示追踪提示"):Hint,336,604,17,Mint);
 Box(932,592,228,48,Play?Paper:Mint);
 Label(Pad?(Pawn.bStarted?TEXT("Menu    继续钓鱼"):TEXT("Menu    开始钓鱼")):
  (Pawn.bStarted?TEXT("继续钓鱼"):TEXT("开始钓鱼")),Pad?970:994,603,18,Ink);
 if(Pick!=INDEX_NONE)Pawn.ToggleNotePin(Pick);
 else if(Back && Click)Pawn.MenuAction(TEXT("back"));
 else if(Play && Click)Pawn.MenuAction(TEXT("play"));
}

int32 ALurePawn::RunFieldNotesTest(){
 int32 Errors=0;
 auto Check=[&](bool Pass,const TCHAR* Label){
  UE_LOG(LogTemp,Display,TEXT("LURE_FIELD_NOTES %s: %s"),Pass?TEXT("PASS"):TEXT("FAIL"),Label);
  Errors+=!Pass;
 };
 TGuardValue<ULureSave*> Session(SaveData,NewObject<ULureSave>(this));
 TGuardValue<int32> Hour(TimeOfDay,0),Sky(Weather,0),Page(MenuPage,0);
 TGuardValue<bool> Menu(bMenuOpen,true),Started(bStarted,false),Freed(bFreedThisCast,false);
 TGuardValue<FString> Feedback(NoteReward,FString());
 ULureSave& Save=*SaveData;
 Save.WorkshopPoints=0;
 RestoreFieldNotes();
 MenuAction(TEXT("notes"));
 Check(MenuPage==8 && Save.CompletedNotes==0 && NoteHint().IsEmpty(),TEXT("fresh notebook opens without pinning a task"));
 FieldNotes::Pin(Save,0);
 Check(!NoteHint().IsEmpty() && Save.PinnedNote==0,TEXT("selecting a goal gives a short shore hint"));
 FieldNotes::Pin(Save,0);
 Check(NoteHint().IsEmpty(),TEXT("selecting the same task again clears tracking"));
 FieldNotes::Pin(Save,0);
 OpenFieldNotes();
 Check(MenuPage==0 && bMenuOpen,TEXT("N returns to the main menu before the first cast"));

 auto Entry=[](int32 SpotId,int32 LureId,float Hook){
  FCatchRecord Result;
  Result.SpotId=SpotId;Result.Species=ALurePawn::SpeciesLabel(0);Result.Weight=1.5f;
  Result.Lure=ALurePawn::LureLabel(LureId);Result.HookQuality=Hook;
  return Result;
 };
 auto Record=[&](FCatchRecord Catch){
  Save.Journal.Insert(Catch,0);
  RecordFieldNotes();
 };
 Record(Entry(0,0,.88f));
 Record(Entry(0,0,.95f));
 Record(Entry(1,1,.80f));
 Record(Entry(2,2,.799f));
 Check(Save.MainLakeTargets==3 && !Save.CompletedNotes && Save.WorkshopPoints==0 && NoteReward.IsEmpty(),
  TEXT("repeat locations and weak hooks cannot complete the main lake goal"));
 Weather=3;TimeOfDay=3;bFreedThisCast=true;
 Record(Entry(2,2,.85f));
 Check(Save.MainLakeTargets==7 && Save.CompletedNotes==25 && Save.WorkshopPoints==11 && NoteHint().IsEmpty() &&
  NoteReward.Contains(TEXT("+11")),TEXT("one fish can complete three distinct tasks and close its tracked goal"));
 RecordFieldNotes();
 Check(Save.WorkshopPoints==11 && NoteReward.IsEmpty(),TEXT("replaying one catch never repeats its bonuses"));

 Weather=0;TimeOfDay=0;bFreedThisCast=false;
 FCatchRecord Timber=Entry(3,3,.74f);
 Timber.LegendId=0;Timber.ControlQuality=.95f;Save.LegendsCaught=1;
 Record(Timber);
 Check(Save.WorkshopPoints==11,TEXT("the first legend cannot satisfy either ordinary-fish task"));
 Timber.LegendId=-1;Timber.ControlQuality=.79f;Record(Timber);
 FCatchRecord Mist=Entry(4,2,.75f);Mist.LineCondition=.89f;Record(Mist);
 Check(Save.CompletedNotes==25,TEXT("control and line-condition thresholds are enforced"));
 Timber.ControlQuality=.80f;Record(Timber);
 Mist.LineCondition=.90f;Record(Mist);
 Check(Save.WorkshopPoints==17 && Save.CompletedNotes==31,TEXT("both pond skills award their own points"));
 FieldNotes::Pin(Save,5);
 TArray<uint8> Bytes;
 auto* Read=UGameplayStatics::SaveGameToMemory(SaveData,Bytes)?
  Cast<ULureSave>(UGameplayStatics::LoadGameFromMemory(Bytes)):nullptr;
 Check(Read && Read->PinnedNote==5 && Read->CompletedNotes==31 && Read->MainLakeTargets==7 &&
  Read->WorkshopPoints==17,TEXT("pinned task, progress and points survive a tagged save"));
 Save.LegendsCaught=3;Mist.LegendId=1;Record(Mist);
 Save.Journal.Reset();RestoreFieldNotes();
 Check(Save.CompletedNotes==63 && Save.WorkshopPoints==23 && Save.PinnedNote==-1 && !Save.Experience && Save.PairBests.IsEmpty(),
  TEXT("second legend completes all goals beyond journal retention without touching XP or collection"));

 // Only journal fields documented by earlier versions count. Neither current
 // weather nor the transient snag flag can prove an old landing condition.
 Save.CompletedNotes=0;Save.MainLakeTargets=0;Save.LegendsCaught=0;
 Save.PinnedNote=99;Save.WorkshopPoints=5;
 Save.Journal.Add(Entry(-1,0,1.f));Save.Journal.Add(Entry(0,0,.91f));
 Save.Journal.Add(Entry(4,2,1.f));Save.Journal.Add(Timber);
 Weather=3;TimeOfDay=3;bFreedThisCast=true;
 RestoreFieldNotes();RestoreFieldNotes();
 Check(Save.CompletedNotes==2 && Save.MainLakeTargets==1 && Save.WorkshopPoints==8 && Save.PinnedNote==-1,
  TEXT("old evidence backfills once without inventing weather, snag, missing spot or line condition"));
 UE_LOG(LogTemp,Display,TEXT("LURE_FIELD_NOTES COMPLETE failures=%d"),Errors);
 return Errors;
}
