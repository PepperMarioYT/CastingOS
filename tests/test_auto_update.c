#include <assert.h>
#include <stdio.h>
#include "../src/auto_update.h"

static AutoUpdateConditions good(void){
    return (AutoUpdateConditions){.enabled=true,.installed=true,.boot_ok=true,
        .verified=true,.standby=true,.foreground=true,.idle=true,
        .online=true,.power_ok=true,.worker_free=true,.unblocked=true};
}

int main(void){
    AutoUpdatePolicy policy={0};
    AutoUpdateConditions c=good();
    long long now=100000;
    assert(auto_update_poll(&policy,c,now,now-59999)==0);
    assert(auto_update_poll(&policy,c,now,now-60000)==30);
    assert(auto_update_poll(&policy,c,now+29001,0)==1);
    assert(auto_update_poll(&policy,c,now+30000,0)==-1);
    assert(auto_update_poll(&policy,c,now+30001,0)==0);

    /* A local key wins even on the exact deadline. */
    policy=(AutoUpdatePolicy){0};
    assert(auto_update_poll(&policy,c,now,0)==30);
    assert(auto_update_poll(&policy,c,now+30000,now+30000)==0);
    assert(policy.deadline==0);
    assert(auto_update_poll(&policy,c,now+30000+AUTO_DEFER_MS-1,0)==0);
    assert(auto_update_poll(&policy,c,now+30000+AUTO_DEFER_MS,0)==30);

    /* Every individual prerequisite blocks starting, and cancels a warning
       at its last moment (active connections, live session, battery, etc.). */
#define BLOCK(field) do { \
        AutoUpdateConditions blocked=good();blocked.field=false; \
        policy=(AutoUpdatePolicy){0}; \
        assert(auto_update_poll(&policy,blocked,now,0)==0); \
        assert(auto_update_poll(&policy,c,now,0)==30); \
        assert(auto_update_poll(&policy,blocked,now+30000,0)==0); \
        assert(auto_update_poll(&policy,c,now+30001,0)==0); \
    } while(0)
    BLOCK(enabled);
    BLOCK(installed);
    BLOCK(boot_ok);
    BLOCK(verified);
    BLOCK(standby);
    BLOCK(foreground);
    BLOCK(idle);
    BLOCK(online);
    BLOCK(power_ok);
    BLOCK(worker_free);
    BLOCK(unblocked);
#undef BLOCK
    puts("Auto-update idle, warning, cancel, deferral and all safety prerequisites passed.");
    return 0;
}
