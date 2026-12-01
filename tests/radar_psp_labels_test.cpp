#include "../src/radar_psp_labels.h"
#include <cstdlib>
using namespace radar_psp_labels;
void Check(bool x) { if(!x) std::abort(); }
int main() {
    float q[]={10,5,20,15,10,25,0,15};
    auto c=QuadCenter(q);
    Check(c.x==10 && c.y==15);
    Bounds b{0,0,100,100};
    Check(Fits(b,{45,45,55,55}));
    Check(!Fits(b,{0,0,10,10}));
    Check(!Fits(b,{95,45,105,55}));
    Check(Fits({100,200,200,300},{145,245,155,255}));
    Check(!Fits({0,0,0,0},{0,0,0,0}));
    Check(LabelColor(1,2,32,false)==0xff6060ffu);
    Check(LabelColor(2,1,32,false)==0xffff6060u);
    Check(LabelColor(0,1,32,false)==0xff60ff60u);
    Check(LabelColor(1,1,32,false)==0xffffffffu);
    Check(LabelColor(1,1,32,true)==0xff6060ffu);
}
