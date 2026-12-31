#include "ray-tbm-player.wh.cpp"
#include <cassert>
#include <cstdio>
int main() {
    scale=1; height=28;
    assert(hit(224,14)==0 && hit(261,14)==1 && hit(300,14)==2);
    assert(hit(100,26)==3 && hit(100,6)==1);
    scale=1.5; height=48;
    assert(hit(392,20)==1 && hit(150,46)==3);
    assert(MulDiv(92,180000,185)==89514);
    puts("Controls and seek math OK");
}
