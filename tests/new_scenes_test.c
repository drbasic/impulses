#include <assert.h>
#include <stdio.h>
#include "new_scenes.h"
int main(void)
{
    const char *modes="lbczrh";
    for(unsigned m=0;m<6;++m) {
        unsigned seen=0;
        for(unsigned t=0;t<3000;t+=71) for(unsigned p=0;p<=1024;p+=31) {
            uint32_t c=new_scene(modes[m],true,p*255/1024,90,p,p/4,p/4,t);
            uint32_t d=new_scene(modes[m],false,p*255/1024,90,p,p/4,p/4,t);
            if(c || d) ++seen;
            for(unsigned shift=0;shift<24;shift+=8) {
                assert(((c>>shift)&255)<=36);
                assert(((d>>shift)&255)<=36);
            }
        }
        assert(seen);
    }
    puts("Scenes: PASS (six effects produce light, all colour channels bounded)");
}
