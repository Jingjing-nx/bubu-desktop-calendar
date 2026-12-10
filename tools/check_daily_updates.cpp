// The scheduler runs on the Windows UI thread. Use a deterministic clock for
// failures spanning login, sleep and midnight without changing the host clock.
#include "../windows/daily_updates.h"
#include <cassert>
#include <cstdio>

int main() {
    const int both=DesktopContent|LockContent;
    DailyUpdates state;
    state.enterDay(8,both);
    assert(state.pending(both,false,0)==both);
    state.finish(both,DesktopContent,0);
    assert(state.pending(both,false,14999)==0);
    assert(state.pending(both,false,15000)==LockContent);
    state.finish(LockContent,0,15000);
    assert(state.pending(both,false,44999)==0);
    state.enterDay(9,both);
    assert(state.pending(both,false,20000)==both);
    state.finish(both,both,20000);
    assert(state.pending(both,false,999999)==0);
    state.invalidate(LockContent);
    assert(state.pending(both,false,20001)==LockContent);
    assert(state.pending(both,LockContent,20001)==0);
    state.enterDay(13,both);
    assert(state.pending(both,LockContent,20002)==DesktopContent);
    assert(state.pending(both,DesktopContent,20002)==LockContent);
    state.enterDay(0,both);
    assert(state.pending(both,false,999999)==0);
    state.enterDay(31,both);
    assert(state.pending(both,false,999999)==both);
    state.invalidate(AllContent);
    int all=state.pending(LockContent|CalendarContent,false,999999);
    assert(all==AllContent);
    state.finish(all,DesktopContent|CalendarContent,999999);
    assert(state.pending(LockContent|CalendarContent,false,1014999)==LockContent);
    std::puts("Windows: startup, partial success, backoff, midnight, sleep, December boundaries and independent channels passed.");
}
