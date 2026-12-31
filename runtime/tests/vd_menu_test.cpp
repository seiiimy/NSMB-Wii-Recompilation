#include "netplay/vd_menu.h"
#include <cassert>
#include <iostream>
int main() {
    for (int n=1;n<=3;++n) {
        int p=0;
        for(int i=0;i<n;++i) {
            assert(p==i);
            p=VDMenu::MoveHost(p,n,1,0);
        }
        assert(p==0);
        p=VDMenu::MoveHost(p,n,0,1);
        assert(p==n);
        p=VDMenu::MoveHost(p,n,0,1);
        assert(p==n+1);
        p=VDMenu::MoveHost(p,n,1,0);
        assert(p==n+2);
        assert(VDMenu::MoveHost(p,n,0,1)==0);
        for(int c=0;c<n+3;c++) for(int x=-1;x<=1;x++) for(int y=-1;y<=1;y++) {
            int next=VDMenu::MoveHost(c,n,x,y);
            assert(next>=0 && next<=n+2);
        }
    }
    assert(VDMenu::MoveEntry(0,1,0)==1);
    assert(VDMenu::MoveEntry(1,0,1)==2);
    assert(VDMenu::MoveEntry(2,0,-1)==0);
    std::cout<<"OK: controller navigation for 2, 3 and 4 players\n";
}
