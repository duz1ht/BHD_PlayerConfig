#include "../src/audio_volume_fix.h"
#include <cstdlib>
#include <initializer_list>
using audio_volume_fix::Compute;
void Check(bool condition) { if (!condition) std::abort(); }
int main() {
    for (unsigned ref : {254u,255u}) {
        for (unsigned gain : {0u,32u,64u,128u,192u}) {
            for (unsigned distance : {0u,1u<<16,15u<<16,30u<<16,100u<<16}) {
                for (unsigned cap : {90u,255u}) {
                    for (unsigned base : {120u,250u,255u}) {
                        const auto full=Compute(base,cap,200,0,distance,ref,ref);
                        const auto scaled=Compute(base,cap,200,0,distance,gain,ref);
                        Check(scaled.volume == full.volume*gain/ref);
                        Check(scaled.volume<=cap);
                        Check(scaled.volume ? scaled.auxiliary==full.auxiliary : scaled.auxiliary==0);
                    }
                }
            }
        }
        Check(Compute(255,90,800,0,0,128,ref).volume==45);
        Check(Compute(255,90,800,0,0,0,ref).volume==0);
        Check(Compute(255,90,800,0,800u<<16,128,ref).volume==0);
        Check(Compute(255,90,0,0,0,128,ref).volume==128);
        Check(Compute(255,90,800,200,0,128,ref).volume==0);
        const auto full=Compute(255,90,800,200,50u<<16,ref,ref);
        Check(Compute(255,90,800,200,50u<<16,128,ref).volume==full.volume*128/ref);
    }
}
