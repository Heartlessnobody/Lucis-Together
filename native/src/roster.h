// Who plays whom, for the lobby's party row. Characters are numbered as in
// characterName(): 0 Noctis, 1 Gladiolus, 2 Ignis, 3 Prompto.
// Character swapping replaces these. Today the role decides: host 0, joiner 1.
#pragma once
#include "ui_status.h"

namespace lt {
inline int myCharacter() { const View v = status.get(); return v.gladio || v.join; } // -1: unknown
inline int friendCharacter() { return status.get().friendCharacter; }
// Returns false and says why when this character cannot be chosen now.
inline bool canPick(int, char* why, int size) { snprintf(why, size_t(size), "The host is Noctis and the guest is Gladiolus."); return false; }
inline void pickCharacter(int) {}
} // namespace lt
