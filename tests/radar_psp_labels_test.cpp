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
    auto edge=LimitToCircle(b,{150,50});
    Check(edge.x==100 && edge.y==50);
    auto inside=LimitToCircle(b,{55,60});
    Check(inside.x==55 && inside.y==60);
    auto diag=LimitToCircle(b,{150,150});
    Check(std::fabs(std::hypot(diag.x-50,diag.y-50)-50)<0.001f);
    Check(ExtendedColor(0xff6060ffu,true)==0xff6060ffu);
    Check(ExtendedColor(0xff6060ffu,false)==0xb36060ffu);
    Check(LabelColor(1,2,32,false)==0xff6060ffu);
    Check(LabelColor(2,1,32,false)==0xffff6060u);
    Check(LabelColor(0,1,32,false)==0xff60ff60u);
    Check(LabelColor(1,1,32,false)==0xffffffffu);
    Check(LabelColor(1,1,32,true)==0xff6060ffu);
}
