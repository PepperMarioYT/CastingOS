#ifndef CASTING_SETTINGS_MODEL_H
#define CASTING_SETTINGS_MODEL_H
enum home_app { HOME_CAST, HOME_SETTINGS, HOME_STANDBY, HOME_MEDIA, HOME_POWER, HOME_DEBUG, HOME_INSTALL };
enum settings_group { SG_NETWORK,SG_CASTING,SG_DISPLAY,SG_AUDIO,SG_TIME,SG_APPEARANCE,SG_STARTUP,SG_SYSTEM,SG_COUNT };
enum settings_option {
    SO_WIFI,SO_NETWORK,SO_DISCOVERY,SO_CAST,SO_SHARING,SO_PAIRING,SO_STATS,
    SO_DISPLAY,SO_UI_RESOLUTION,SO_SCALING,SO_MIRROR,SO_BRIGHTNESS,SO_PERFORMANCE,
    SO_VOLUME,SO_MUTE,SO_AUDIO_OUTPUT,SO_AUDIO_DEVICES,SO_AUDIO_TEST,SO_SOUNDS,
    SO_CLOCK,SO_ZONE,SO_FORMAT,SO_AUTO_TIME,SO_RTC,SO_SYNC,
    SO_STYLE,SO_WALLPAPER,SO_DOWNLOAD_WALLPAPERS,SO_CLEAR_WALLPAPER,SO_WALL_DIM,SO_WALL_COLOR,SO_WALL_BUILTIN,SO_WALL_NIGHT,SO_WALL_SLIDE,SO_WALL_INTERVAL,SO_WALL_SHUFFLE,SO_AMBIENT_DATE,SO_AMBIENT_DETAILS,SO_AMBIENT_TITLE,SO_AMBIENT_CLOCK,SO_AMBIENT_ADDRESS,SO_AMBIENT_HINTS,SO_AMBIENT_DRIFT,SO_AMBIENT_OPACITY,SO_WALL_PREVIEW,SO_CORNER_CLOCK,SO_STATUS_BATTERY,
    SO_STATUS_NETWORK,SO_STATUS_AUDIO,SO_STATUS_CAST,SO_REDUCED_MOTION,SO_LAUNCHER_MOTION,
    SO_START_PAGE,SO_START_MODE,SO_START_RECEIVER,SO_TIMEOUT,SO_BOOT_ANIMATION,
    SO_UPDATES,SO_AUTO_UPDATE,SO_BATTERY,SO_ABOUT,SO_DIAGNOSTICS
};
typedef struct {enum settings_option id;const char *label;} SettingItem;
typedef struct {const char *label,*summary;const SettingItem *items;int count;} SettingGroup;
static const SettingItem network_items[]={{SO_WIFI,"Wi-Fi"},{SO_NETWORK,"Network and device name"},{SO_DISCOVERY,"Receiver discovery"}};
static const SettingItem casting_items[]={{SO_CAST,"Casting mode"},{SO_SHARING,"Allow media sharing"},{SO_PAIRING,"Standby pairing code"},{SO_STATS,"Show casting statistics"}};
static const SettingItem display_items[]={{SO_DISPLAY,"Display information"},{SO_UI_RESOLUTION,"Interface resolution"},{SO_SCALING,"Video scaling"},{SO_MIRROR,"External display"},{SO_BRIGHTNESS,"Brightness"},{SO_PERFORMANCE,"Performance mode"}};
static const SettingItem audio_items[]={{SO_VOLUME,"Volume"},{SO_MUTE,"Mute"},{SO_AUDIO_OUTPUT,"Audio output"},{SO_AUDIO_DEVICES,"Audio device"},{SO_AUDIO_TEST,"Audio test"},{SO_SOUNDS,"System sounds"}};
static const SettingItem time_items[]={{SO_CLOCK,"Current date and time"},{SO_ZONE,"Time zone"},{SO_FORMAT,"Time format"},{SO_AUTO_TIME,"Automatic network time"},{SO_RTC,"Synchronize hardware clock"},{SO_SYNC,"Sync now"}};
static const SettingItem appearance_items[]={{SO_STYLE,"Standby style"},{SO_WALLPAPER,"Choose wallpaper"},{SO_DOWNLOAD_WALLPAPERS,"Download wallpaper library"},{SO_CLEAR_WALLPAPER,"Remove wallpaper"},{SO_WALL_DIM,"Wallpaper brightness"},{SO_WALL_COLOR,"Wallpaper color"},{SO_WALL_BUILTIN,"Built-in background"},{SO_WALL_NIGHT,"Automatic night dimming"},{SO_WALL_SLIDE,"Wallpaper slideshow"},{SO_WALL_INTERVAL,"Slideshow interval"},{SO_WALL_SHUFFLE,"Shuffle slideshow"},{SO_AMBIENT_DATE,"Ambient date"},{SO_AMBIENT_DETAILS,"Ambient receiver details"},{SO_AMBIENT_TITLE,"Ambient photo title"},{SO_AMBIENT_CLOCK,"Ambient clock"},{SO_AMBIENT_ADDRESS,"Ambient network address"},{SO_AMBIENT_HINTS,"Ambient shortcuts"},{SO_AMBIENT_DRIFT,"Ambient pixel shift"},{SO_AMBIENT_OPACITY,"Ambient overlay opacity"},{SO_WALL_PREVIEW,"Preview standby"},{SO_CORNER_CLOCK,"Corner clock"},{SO_STATUS_BATTERY,"Battery indicator"},{SO_STATUS_NETWORK,"Network indicators"},{SO_STATUS_AUDIO,"Audio indicator"},{SO_STATUS_CAST,"Casting indicator"},{SO_REDUCED_MOTION,"Reduced motion"},{SO_LAUNCHER_MOTION,"Carousel animation"}};
static const SettingItem startup_items[]={{SO_START_PAGE,"Startup screen"},{SO_START_MODE,"Preferred casting mode"},{SO_START_RECEIVER,"Start receiver automatically"},{SO_TIMEOUT,"Standby timeout"},{SO_BOOT_ANIMATION,"Boot animation"}};
static const SettingItem system_items[]={{SO_UPDATES,"System updates"},{SO_AUTO_UPDATE,"Automatic installation"},{SO_BATTERY,"Battery"},{SO_ABOUT,"About Casting OS"},{SO_DIAGNOSTICS,"Hardware diagnostics"}};
#define GROUP(label,summary,items) {label,summary,items,(int)(sizeof(items)/sizeof(items[0]))}
static const SettingGroup setting_groups[]={
    GROUP("Network","Wi-Fi and device name",network_items),
    GROUP("Casting","Modes and sharing",casting_items),
    GROUP("Display","Screen and performance",display_items),
    GROUP("Audio","Volume and devices",audio_items),
    GROUP("Date and time","Time zone and clock",time_items),
    GROUP("Personalization","Standby and appearance",appearance_items),
    GROUP("Startup","Boot and receiver",startup_items),
    GROUP("System","Updates and device info",system_items)
};
#undef GROUP
static const char *slideshow_names[]={"Off","All libraries","Nature","Space","Art","Your pictures"};
static const char *slideshow_times[]={"30 seconds","1 minute","5 minutes","15 minutes","30 minutes"};
static const unsigned slideshow_seconds[]={30,60,300,900,1800};
enum { SLIDESHOW_COUNT=6,SLIDE_INTERVAL_COUNT=5 };
static const char *wall_builtin_names[]={"Black","Midnight","Ocean","Sunset","Forest","Lavender","Graphite"};
enum { WALL_BUILTIN_COUNT=7 };
static const char *standby_names[]={"Classic","Clock","Ambient","Minimal","Receiver","Blank"};
enum { STANDBY_STYLE_COUNT=6,START_PAGE_COUNT=5,START_MODE_COUNT=3,MOTION_COUNT=3 };
static const char *start_page_names[]={"Launcher","Standby","Media Player","Settings","Cast configuration"};
static const char *start_mode_names[]={"Last used","KVMCast","Miracast"};
static const char *motion_names[]={"Slide and fade","Fade only","None"};
static inline int cycle_value(int value,int n,int d){return (value+n+d)%n;}
#endif
