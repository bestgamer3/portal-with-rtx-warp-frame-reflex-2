#pragma once
// Focus grace affects only the mouse helper; never injects or synthesizes motion.
#include <cstdint>
struct Alpha25Focus {
  bool active=false;
  uint64_t cursorVisibleSince=0;
  uint64_t recoveredBlips=0;
  bool update(bool foreground,bool cursorHidden,uint64_t nowUs,uint64_t graceUs) noexcept {
    if(!foreground || !nowUs){active=false;cursorVisibleSince=0;return false;}
    if(cursorHidden){
      if(cursorVisibleSince && active && nowUs>=cursorVisibleSince &&
         nowUs-cursorVisibleSince<graceUs)++recoveredBlips;
      cursorVisibleSince=0;active=true;return true;
    }
    if(!cursorVisibleSince)cursorVisibleSince=nowUs;
    if(!active || nowUs<cursorVisibleSince || nowUs-cursorVisibleSince>=graceUs){
      active=false;return false;
    }
    return true;  // Remain in same epoch temporarily, but DO NOT record mouse movement.
  }
};
