// SPDX-License-Identifier: GPL-2.0-or-later
// The driver of truetype_machine.h on FreeType. src/truetype_machine.cpp hands
// its calls over here when the drive has Windows NT 4.0.
#pragma once
#include "truetype_machine.h"
namespace TrueTypeFree
{
using U = unsigned;
void SetReader(TrueTypeMachine::Reader);
void SetQuery(TrueTypeMachine::Query);
bool Start();
bool Started();
const char *Failure();
U Call(U entry, const U *arguments, U count, bool &ok);
U Allocate(U bytes);
void Release(U address);
bool Read(U address, void *out, U bytes);
bool Write(U address, const void *in, U bytes);
U Read32(U address);
U String(const char *text);
} // namespace TrueTypeFree
