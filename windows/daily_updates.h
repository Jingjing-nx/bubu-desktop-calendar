// The December edition has a single local day number (1..31). The two
// wallpaper channels also track restoring a deselected background.
#pragma once
#include "../shared/display_selection.h"

struct DailyUpdates {
    int day=0, completed=0;
    unsigned retrySeconds=0;
    unsigned long long retryAt=0;

    void invalidate(int channels) {
        completed &= ~channels;
        retryAt=0; retrySeconds=0;
    }
    void enterDay(int next,int selection) {
        if (day==next) return;
        day=next;
        invalidate(selection);
    }
    int pending(int selection,int unavailable,unsigned long long now) const {
        if (!day || now<retryAt) return 0;
        int wanted=DesktopContent | LockContent | (selection & CalendarContent);
        wanted &= ~(unavailable & selection);
        return wanted & ~completed;
    }
    void finish(int attempted,int succeeded,unsigned long long now) {
        completed |= succeeded;
        if (attempted==succeeded) { retrySeconds=0; retryAt=0; return; }
        retrySeconds=retrySeconds==0 ? 15 : (retrySeconds<120 ? retrySeconds*2 : 120);
        retryAt=now+1000ULL*retrySeconds;
    }
};
