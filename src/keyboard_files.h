// SPDX-License-Identifier: GPL-2.0-or-later
// The keyboard layouts of the installation: the keys of
// HKLM\System\CurrentControlSet\Control\Keyboard Layouts, one for each
// layout with the name of its file ("layout file") and, for a second layout
// of a language, the number of the variant ("layout id"), and the files
// themselves in C:\WINDOWS\SYSTEM. docs/KEYBOARD-MAP.md.
#pragma once
#include "win98_keyboard_layouts.h"
#include <string>
#include <vector>
namespace KeyboardFiles
{
// From now on Win98KeyboardTranslate::FindLayout knows the layouts of the
// files too. To be called where the registry and the drives are ready.
void Install();
// The layout with this number (0000041Dh, 00020409h): one of the runtime
// itself or the one of its file; null without the file.
const Win98KeyboardTranslate::Layout *Find(unsigned number);
// Every number of the registry whose layout can be used now.
std::vector<unsigned> Numbers();
// "KBDSW.KBD", empty when the registry has none.
std::string FileName(unsigned number);
// The variant of a layout number in the registry, 0 without one.
unsigned Variant(unsigned number);
// The number of a variant for a language (F005h and 0405h: 00010405h), 0
// when the registry has none.
unsigned NumberOfVariant(unsigned variant, unsigned language);
// The handle USER gives a layout for a language, as LoadKeyboardLayout makes
// it.
unsigned Handle(unsigned language, unsigned number);
// The characters of a language: its ANSI code page, the bit of its script in
// a FONTSIGNATURE and the character set of WM_INPUTLANGCHANGE.
struct Script { unsigned page, signature, charset; };
Script ScriptOf(unsigned language);
// A layout file may have come to the drive or the registry may name another:
// the next question looks again.
void Refresh();
} // namespace KeyboardFiles
