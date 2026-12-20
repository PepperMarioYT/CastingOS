#ifndef CASTING_AUTO_UPDATE_H
#define CASTING_AUTO_UPDATE_H
#include <stdbool.h>

/* Monotonic milliseconds. The receiver stays available during the warning.
 * Eligibility must be recomputed after processing local and network events. */
enum { AUTO_IDLE_MS=60000, AUTO_WARNING_MS=30000, AUTO_DEFER_MS=1800000,
       UPDATE_CHECK_MS=21600000, UPDATE_RETRY_MS=900000 };
typedef struct {
    long long deadline, deferred_until;
} AutoUpdatePolicy;
typedef struct {
    bool enabled, installed, boot_ok, verified, standby, foreground,
         idle, online, power_ok, worker_free, unblocked;
} AutoUpdateConditions;

static inline bool auto_update_eligible(AutoUpdateConditions c){
    return c.enabled&&c.installed&&c.boot_ok&&c.verified&&c.standby&&
           c.foreground&&c.idle&&c.online&&c.power_ok&&c.worker_free&&c.unblocked;
}

/* Positive: remaining warning seconds. Zero: waiting. -1: commit to install.
 * Losing any condition cancels the countdown and defers the next attempt. */
static inline int auto_update_poll(AutoUpdatePolicy *p, AutoUpdateConditions c,
                                  long long now, long long last_input){
    if(!auto_update_eligible(c)||now-last_input<AUTO_IDLE_MS){
        if(p->deadline){p->deadline=0;p->deferred_until=now+AUTO_DEFER_MS;}
        return 0;
    }
    if(now<p->deferred_until)return 0;
    if(!p->deadline)p->deadline=now+AUTO_WARNING_MS;
    if(now>=p->deadline){p->deadline=0;p->deferred_until=now+AUTO_DEFER_MS;return -1;}
    return (int)((p->deadline-now+999)/1000);
}
#endif
