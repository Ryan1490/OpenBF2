// [CHOSEN, not recovered] Ryan1490/OpenBF2#11.
#include "../BF2/Game/Main/VisualTurn.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace dice::hfe;
static Mat4 compose(const Mat4& a,const Mat4& b)
{
    Mat4 m{};
    for (int i=0;i<4;i++) for (int j=0;j<4;j++) {
        m.m[i*4+j]=0;
        for(int k=0;k<4;k++) m.m[i*4+j]+=a.m[i*4+k]*b.m[k*4+j];
    }
    return m;
}
int main()
{
    for (int rate : {30,60,144,165}) {
        for (int frame=0;frame<rate;++frame) {
            Mat4 body{},eye{};
            for (int i=0;i<16;++i) body.m[i]=eye.m[i]=(i%5==0);
            body.m[12]=411; body.m[13]=18; body.m[14]=-658;
            body.m[0]=body.m[10]=0; body.m[2]=-1; body.m[8]=1;
            eye.m[5]=eye.m[10]=.8f; eye.m[6]=.6f; eye.m[9]=-.6f;
            eye.m[12]=.24f; eye.m[13]=.73f; eye.m[14]=-3.f;
            const auto before=compose(eye,body);
            const float angle=55.f*std::sin(12.56637f*frame/rate);
            const float r=angle*.01745329252f;
            visualturn::rotate(body,eye,std::cos(r),std::sin(r));
            const auto after=compose(eye,body);
            for(int i=0;i<16;i++) assert(std::fabs(before.m[i]-after.m[i])<.0001f);
            assert(std::fabs(body.m[8]-std::cos(r))<1e-5f);
            assert(std::fabs(body.m[10]+std::sin(r))<1e-5f);
        }
    }
    std::puts("3P yaw and camera world pose 30/60/144/165 OK");
}
