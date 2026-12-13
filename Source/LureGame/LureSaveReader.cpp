#include "LureSaveReader.h"
#include "LureSave.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Serialization/CustomVersion.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "UObject/UnrealType.h"

namespace LureSaveReader {
// Journey and Trails both use UE5's GVAS v3 envelope. The engine's header
// reader assumes a valid custom-version format. Check all variable lengths
// and the declared class before passing the bytes to it.
constexpr int32 MaxBytes=16*1024*1024;
constexpr uint32 Magic=0x53415647;
constexpr int32 FormatVersion=3;
constexpr int32 VersionBytes=20; // GUID plus int32
constexpr ANSICHAR SaveClass[]="/Script/LureGame.LureSave";
// The final tagged-property NAME_None and the absent UObject lazy GUID.
constexpr uint8 EndTag[]={5,0,0,0,'N','o','n','e',0,0,0,0,0};

int32 PayloadOffset(const TArray<uint8>& Bytes){
 if(Bytes.Num()<64 || Bytes.Num()>MaxBytes)return INDEX_NONE;
 const int32 End=Bytes.Num()-int32(sizeof(EndTag));
 if(FMemory::Memcmp(Bytes.GetData()+End,EndTag,sizeof(EndTag))!=0)return INDEX_NONE;
 FMemoryReader Probe(Bytes,true);
 uint32 Tag=0;
 int32 Version=0;
 Probe<<Tag<<Version;
 if(Tag!=Magic || Version!=FormatVersion)return INDEX_NONE;
 // FPackageFileVersion (two int32) and FEngineVersion up to its branch
 // (three uint16 and one uint32). Never assume a fixed branch or GUID count.
 Probe.Seek(Probe.Tell()+int64(2*sizeof(int32)+3*sizeof(uint16)+sizeof(uint32)));
 int32 Branch=0;
 Probe<<Branch;
 const int64 BranchBytes=Branch<0?-int64(Branch)*2:int64(Branch);
 if(Probe.IsError() || Probe.Tell()+BranchBytes+8>End)return INDEX_NONE;
 Probe.Seek(Probe.Tell()+BranchBytes);
 int32 Format=0,Count=0;
 Probe<<Format<<Count;
 if(Probe.IsError() || Format!=int32(ECustomVersionSerializationFormat::Optimized) || Count<0)return INDEX_NONE;
 const int64 CustomBytes=int64(Count)*VersionBytes;
 if(Probe.Tell()+CustomBytes+4+int32(sizeof(SaveClass))>End)return INDEX_NONE;
 Probe.Seek(Probe.Tell()+CustomBytes);
 int32 ClassBytes=0;
 Probe<<ClassBytes;
 if(Probe.IsError() || ClassBytes!=int32(sizeof(SaveClass)) ||
    FMemory::Memcmp(Bytes.GetData()+Probe.Tell(),SaveClass,sizeof(SaveClass))!=0)return INDEX_NONE;
 return int32(Probe.Tell())+ClassBytes;
}

ULureSave* Decode(const TArray<uint8>& Bytes){
 const int32 Offset=PayloadOffset(Bytes);
 if(Offset==INDEX_NONE)return nullptr;
 // LoadGameFromMemory may return a non-null, partially populated object
 // after an archive error. Retain both archives until the final checks.
 FMemoryReader Reader=UGameplayStatics::StripSaveGameHeader(Bytes);
 if(Reader.IsError() || Reader.Tell()!=Offset)return nullptr;
 ULureSave* Save=NewObject<ULureSave>();
 FObjectAndNameAsStringProxyArchive Archive(Reader,false);
 Save->Serialize(Archive);
 if(Archive.IsError() || Reader.IsError() || Reader.Tell()!=Bytes.Num())return nullptr;
 return Save;
}

// Never open a player slot for a test. Only an explicit fixture path is
// read from disk, with no write, slot redirection, or log of its contents.
bool ReadFixture(const FString& Path,TArray<uint8>& Bytes){
 TUniquePtr<FArchive> File(IFileManager::Get().CreateFileReader(*Path,FILEREAD_Silent));
 if(!File || File->TotalSize()<=0 || File->TotalSize()>MaxBytes)return false;
 Bytes.SetNumUninitialized(int32(File->TotalSize()));
 File->Serialize(Bytes.GetData(),Bytes.Num());
 return !File->IsError() && File->Tell()==Bytes.Num();
}

bool RoundTrip(ULureSave* Source){
 TArray<uint8> Bytes;
 if(!Source || !UGameplayStatics::SaveGameToMemory(Source,Bytes))return false;
 const ULureSave* Copy=Decode(Bytes);
 if(!Copy)return false;
 for(TFieldIterator<FProperty> Field(ULureSave::StaticClass());Field;++Field)
  if(!Field->Identical_InContainer(Source,Copy))return false;
 return true;
}
}

ULureSave* ReadLureSave(const FString& Slot){
 TArray<uint8> Bytes;
 return UGameplayStatics::LoadDataFromSlot(Bytes,Slot,0)?LureSaveReader::Decode(Bytes):nullptr;
}

int32 TestLureSaveReader(){
 using namespace LureSaveReader;
 int32 Failures=0;
 auto Check=[&](bool Success,const TCHAR* Label){
  UE_LOG(LogTemp,Display,TEXT("LURE_SAVE_READER %s: %s"),Success?TEXT("PASS"):TEXT("FAIL"),Label);
  Failures+=!Success;
 };
 ULureSave* Sample=NewObject<ULureSave>();
 Sample->TotalCatches=1;
 FCatchRecord& Catch=Sample->Journal.AddDefaulted_GetRef();
 Catch.Species=TEXT("河鲈");Catch.Weight=.6f;Catch.Lure=TEXT("软虫");Catch.SpotId=1;
 Sample->SpeciesBests.Add(Catch.Species,Catch.Weight);
 Sample->TourCastsLeft=6;Sample->TourScores={120,0,80};
 TArray<uint8> Bytes;
 ULureSave* Legacy=UGameplayStatics::SaveGameToMemory(Sample,Bytes)?Decode(Bytes):nullptr;
 Check(Legacy && Legacy->Journal.Num()==1 && Legacy->Journal[0].LegendId==-1 &&
  Legacy->TourScores==Sample->TourScores && Legacy->WorkshopPoints==-1 && !Legacy->bNaturalCycle &&
  Legacy->PinnedNote==-1 && Legacy->CompletedNotes==0,TEXT("journal and active tour retain missing-field defaults"));
 Check(Legacy && Legacy->Quality==2 && Legacy->bFramePacing && Legacy->bPadVibration,
  TEXT("new save defaults to high quality with pacing and vibration enabled"));
 // Exercise independent opt-outs on a synthetic save only. A supplied
 // read-only fixture can come from any version and have any preferences.
 bool SettingsPreserved=true;
 for(int32 Mask=0;Mask<4;++Mask){
  Sample->Quality=Mask%3;
  Sample->bFramePacing=(Mask&1)!=0;
  Sample->bPadVibration=(Mask&2)!=0;
  SettingsPreserved&=RoundTrip(Sample);
 }
 Check(SettingsPreserved,TEXT("quality and independent pacing and vibration choices survive all four combinations"));
 Sample->WorkshopPoints=0;Sample->TackleLevels={1,2,3,1,1,0,2,1,0};
 Sample->EquippedRod=2;Sample->EquippedBait=4;Sample->CompletedNotes=5;
 Sample->bNaturalCycle=true;Sample->CycleSeconds=162.5f;Sample->Volume=0;
 Check(RoundTrip(Sample),TEXT("upgraded save preserves all reflected fields including zero balances and mute"));
 Check(!Decode(TArray<uint8>()),TEXT("empty data is rejected"));
 const int32 Offset=PayloadOffset(Bytes);
 if(Offset!=INDEX_NONE){
  bool Truncated=true;
  for(int32 Cut:{3,Offset-1,Offset,Bytes.Num()-13,Bytes.Num()-1}){
   TArray<uint8> Short=Bytes;
   Short.SetNum(Cut);
   Truncated&=Decode(Short)==nullptr;
  }
  Check(Truncated,TEXT("truncated headers, payloads and final bytes are rejected"));
  TArray<uint8> Altered=Bytes;
  Altered[0]^=1;
  Check(!Decode(Altered),TEXT("non-GVAS data is rejected"));
  Altered=Bytes;Altered[4]=0xff;
  Check(!Decode(Altered),TEXT("an unsupported header version is rejected"));
  Altered=Bytes;
  const int32 ImpossibleLength=MAX_int32;
  FMemory::Memcpy(Altered.GetData()+26,&ImpossibleLength,sizeof(ImpossibleLength));
  Check(!Decode(Altered),TEXT("an invalid header length is rejected before engine allocation"));
  Altered=Bytes;Altered[Offset-2]='X';
  Check(!Decode(Altered),TEXT("a foreign save class is rejected without loading it"));
  Altered=Bytes;Altered.Append(EndTag,UE_ARRAY_COUNT(EndTag));
  Check(!Decode(Altered),TEXT("a valid prefix with trailing bytes is rejected"));
 }
 FString Fixture;
 if(FParse::Value(FCommandLine::Get(),TEXT("-LureReadFixture="),Fixture,false)){
  TArray<uint8> OldBytes;
  ULureSave* Original=ReadFixture(Fixture,OldBytes)?Decode(OldBytes):nullptr;
  Check(RoundTrip(Original),TEXT("explicit read-only fixture survives a full in-memory round trip"));
 }
 UE_LOG(LogTemp,Display,TEXT("LURE_SAVE_READER COMPLETE failures=%d"),Failures);
 return Failures;
}
