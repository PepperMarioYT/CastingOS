#ifndef CASTING_WIFI_UI_H
#define CASTING_WIFI_UI_H
#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>
enum { WIFI_ADAPTER_MAX=8, WIFI_NETWORK_MAX=48, WIFI_ROWS=5 };
enum WifiSecurity { WSEC_OPEN, WSEC_PSK, WSEC_SAE, WSEC_TRANSITION, WSEC_UNSUPPORTED };
enum WifiView { WV_ADAPTER, WV_SCANNING, WV_NETWORKS, WV_HIDDEN, WV_SECURITY, WV_PASSWORD, WV_CONNECTING, WV_CONNECTED, WV_MESSAGE, WV_DISCONNECTING };
enum WifiJob { WJ_NONE, WJ_SCAN, WJ_CONNECT, WJ_RESCAN, WJ_DISCONNECT };
typedef struct {
    char ssid[33];
    enum WifiSecurity security;
    int signal;
} WifiNetwork;
typedef struct {
    enum WifiView view;
    enum WifiJob job;
    enum WifiSecurity security;
    pid_t pid;
    char iface[32], adapters[WIFI_ADAPTER_MAX][32], ssid[33], input[65];
    char message[160], address[16], result[128];
    int adapter_count, network_count, selected, scroll, security_index;
    size_t input_len;
    bool hidden, configured;
    WifiNetwork nets[WIFI_NETWORK_MAX];
} WifiUI;
const char *wifi_security(enum WifiSecurity security);
void wifi_ui_open(WifiUI *w);
void wifi_ui_leave(WifiUI *w);
/* Returns 1 for redraw, -1 for leave page, 0 for no action. */
int wifi_ui_key(WifiUI *w,unsigned key,bool shifted,bool caps);
bool wifi_ui_tick(WifiUI *w,bool on_page);
int wifi_ui_test(void);
#endif
