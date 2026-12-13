#pragma once

#include "CoreMinimal.h"

class ULureSave;

// A failed read returns null so the session can preserve the original slot.
ULureSave* ReadLureSave(const FString& Slot);
int32 TestLureSaveReader();
