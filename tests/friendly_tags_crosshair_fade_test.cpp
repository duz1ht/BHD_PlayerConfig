#include "friendly_tags_crosshair_fade.h"
using namespace friendly_tags_crosshair_fade;
int main() {
    if(AimAlpha(255,0,0,1080)!=77||AimAlpha(255,32,0,1080)!=77||
       AimAlpha(255,64,0,1080)!=166||AimAlpha(255,96,0,1080)!=255||
       AimAlpha(63,0,0,1080)!=63||AimAlpha(255,16,0,540)!=77||
       AimAlpha(255,48,0,540)!=255||FadeColor(0xFF123456,0,0,1080)!=0x4D123456||
       AimAlpha(255,0,0,0)!=255) return 1;
    return 0;
}
