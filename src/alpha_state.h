/* Alpha setup/persistence/status helpers. The UI does not perform disk writes
 * directly; installation requires the separate guarded helper. */
#define STATE_DIR "/run/casting-state/settings"
#define PREF_FILE STATE_DIR "/preferences"
#define INSTALL_DIR "/run/casting-install"
typedef struct {char code[3],name[72];} Region;
typedef struct {char country[3],tz[72],city[72];} Zone;
static Region regions[280];static Zone zones[500];
static int region_count,zone_count;
static const char *lang_names[]={"English","Español","Français","Deutsch","Italiano","Português"};
static const char *hello[]={"Hello","Hola","Bonjour","Hallo","Ciao","Olá"};
static const char *begin_text[]={"Press Enter to get started","Pulsa Enter para comenzar","Appuyez sur Entrée pour commencer","Drücke Enter, um zu beginnen","Premi Invio per iniziare","Prima Enter para começar"};
#define LANG_COUNT ((int)(sizeof lang_names/sizeof lang_names[0]))
static const char *oobe_titles[][5]={
 {"Select language","Select region","Select time zone","Name your device","You're ready to cast"},
 {"Elige tu idioma","Elige tu región","Elige tu zona horaria","Nombra tu dispositivo","Todo listo"},
 {"Choisir la langue","Choisir la région","Choisir le fuseau horaire","Nom de l'appareil","Tout est prêt"},
 {"Sprache auswählen","Region auswählen","Zeitzone auswählen","Gerätename","Bereit zum Streamen"},
 {"Scegli la lingua","Scegli la regione","Scegli il fuso orario","Nome del dispositivo","Tutto pronto"},
 {"Selecionar idioma","Selecionar região","Selecionar fuso horário","Nome do dispositivo","Tudo pronto"}
};
static bool read_line(const char *path,char *out,size_t n){
    FILE *f=fopen(path,"r");if(!f)return false;
    bool ok=fgets(out,(int)n,f)!=NULL;fclose(f);if(ok)out[strcspn(out,"\r\n")]=0;return ok;
}
static void setup_tables(void){
    FILE *f=fopen("/usr/share/zoneinfo/iso3166.tab","r");char b[256];
    if(f){while(fgets(b,sizeof b,f)&&region_count<280){
        if(b[0]=='#'||b[2]!='\t')continue;
        b[strcspn(b,"\r\n")]=0;
        snprintf(regions[region_count].code,3,"%.2s",b);snprintf(regions[region_count].name,72,"%.71s",b+3);region_count++;
    }fclose(f);}
    f=fopen("/usr/share/zoneinfo/zone.tab","r");
    if(f){while(fgets(b,sizeof b,f)&&zone_count<500){
        if(b[0]=='#'||b[2]!='\t')continue;
        char *p=strchr(b+3,'\t');if(!p)continue;p++;p[strcspn(p,"\t\r\n")]=0;
        snprintf(zones[zone_count].country,3,"%.2s",b);snprintf(zones[zone_count].tz,72,"%.71s",p);
        char *name=strrchr(p,'/');name=name?name+1:p;snprintf(zones[zone_count].city,72,"%.71s",name);
        for(char *c=zones[zone_count].city;*c;c++)if(*c=='_')*c=' ';
        zone_count++;
    }fclose(f);}
    if(!region_count){regions[0]=(Region){"US","United States"};region_count=1;}
    if(!zone_count){zones[0]=(Zone){"US","America/New_York","New York"};zone_count=1;}
}
static int region_find(const char *code){for(int i=0;i<region_count;i++)if(!strcmp(regions[i].code,code))return i;return 0;}
static int zone_for(int region,int choice){
    int n=0;for(int i=0;i<zone_count;i++)if(!strcmp(zones[i].country,regions[region].code)){if(n++==choice)return i;}
    return -1;
}
static int region_zones(int region){int n=0;for(int i=0;i<zone_count;i++)if(!strcmp(zones[i].country,regions[region].code))n++;return n;}
static bool safe_timezone(const char *s){
    if(!strcmp(s,"UTC"))return true;
    for(int i=0;i<zone_count;i++)if(!strcmp(s,zones[i].tz))return true;
    return false;
}
static void apply_timezone(State *s){
    if(!safe_timezone(s->tz_name))strcpy(s->tz_name,"UTC");
    setenv("TZ",s->tz_name,1);tzset();
}
static void preference_text(const State *s,char *b,size_t n){
    snprintf(b,n,"version=1\nsetup=%d\nlang=%d\nregion=%s\nzone=%s\nname=%s\nmode=%d\nvolume=%d\nmuted=%d\nclock=%d\nclock24=%d\nscale=%d\nmirror=%d\nsound=%d\nreduced=%d\nauto_time=%d\nauto_update=%d\naudio=%d\nperformance=%d\nstandby=%d\nstyle=%d\nwallpaper=%s\naudio_id=%s\nrtc_sync=%d\nboot_animation=%d\nstart_receiver=%d\nstartup_page=%d\nstartup_mode=%d\nlauncher_motion=%d\nwallpaper_brightness=%d\nstatus_battery=%d\nstatus_network=%d\nstatus_audio=%d\nstatus_cast=%d\nallow_sharing=%d\nstandby_pairing=%d\ndiscovery=%d\nstats=%d\nui_resolution=%d\nwall_library=%d\nwall_mono=%d\nwall_slide=%d\nwall_interval=%d\nwall_shuffle=%d\nambient_date=%d\nambient_details=%d\nambient_title=%d\nambient_opacity=%d\nwall_builtin=%d\nwall_night=%d\nambient_clock=%d\nambient_address=%d\nambient_hints=%d\nambient_drift=%d\n",
        s->setup_done,s->language,s->region_code,s->tz_name,s->receiver_name,s->mode,s->volume,s->muted,s->clock_visible,s->clock_24,s->scale_mode,s->mirror,s->system_sounds,s->reduced_motion,s->auto_time,s->auto_update,s->audio_output,s->performance,s->standby_seconds,s->standby_style,s->wallpaper_name,s->audio_id,s->rtc_sync,s->boot_animation,s->start_receiver,s->startup_page,s->startup_mode,s->launcher_motion,s->wallpaper_brightness,s->status_battery,s->status_network,s->status_audio,s->status_cast,s->allow_sharing,s->standby_pairing,s->discovery_on,s->stats_show,s->ui_resolution,s->wall_library,s->wall_mono,s->wall_slideshow,s->wall_interval,s->wall_shuffle,s->ambient_date,s->ambient_details,s->ambient_title,s->ambient_opacity,s->wall_builtin,s->wall_night,s->ambient_clock,s->ambient_address,s->ambient_hints,s->ambient_drift);
}
static bool settings_store(const State *s){
    if(s->live||!s->state_available)return false;
    char b[1536];preference_text(s,b,sizeof b);
    int fd=open(PREF_FILE ".tmp",O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW|O_CLOEXEC,0600);if(fd<0)return false;
    size_t n=strlen(b);bool ok=write(fd,b,n)==(ssize_t)n&&fsync(fd)==0;
    if(close(fd)!=0)ok=false;
    if(ok)ok=rename(PREF_FILE ".tmp",PREF_FILE)==0;
    if(!ok)unlink(PREF_FILE ".tmp");
    else {int dir=open(STATE_DIR,O_DIRECTORY|O_RDONLY|O_CLOEXEC);if(dir>=0){ok=fsync(dir)==0;close(dir);}}
    return ok;
}
static int bounded_num(const char *v,int lo,int hi,int old){char *end;long num=strtol(v,&end,10);return *v&&!*end&&num>=lo&&num<=hi?(int)num:old;}
static void settings_parse(State *s,FILE *f){
    char b[256];
    while(fgets(b,sizeof b,f)){b[strcspn(b,"\r\n")]=0;char *v=strchr(b,'=');if(!v)continue;*v++=0;
#define INT(N,F,L,H) if(!strcmp(b,N)) s->F=bounded_num(v,L,H,s->F)
        INT("setup",setup_done,0,1);else INT("lang",language,0,LANG_COUNT-1);
        else INT("mode",mode,0,1);else INT("volume",volume,0,100);else INT("muted",muted,0,1);
        else INT("clock",clock_visible,0,1);else INT("clock24",clock_24,0,1);else INT("scale",scale_mode,0,2);
        else INT("mirror",mirror,0,1);else INT("sound",system_sounds,0,1);else INT("reduced",reduced_motion,0,1);
        else INT("auto_time",auto_time,0,1);else INT("auto_update",auto_update,0,1);else INT("audio",audio_output,0,2);else INT("performance",performance,0,1);
        else INT("standby",standby_seconds,0,3600);else INT("style",standby_style,0,STANDBY_STYLE_COUNT-1);
        else INT("rtc_sync",rtc_sync,0,1);else INT("boot_animation",boot_animation,0,1);else INT("start_receiver",start_receiver,0,1);
        else INT("startup_page",startup_page,0,START_PAGE_COUNT-1);else INT("startup_mode",startup_mode,0,START_MODE_COUNT-1);else INT("launcher_motion",launcher_motion,0,MOTION_COUNT-1);
        else INT("wall_mono",wall_mono,0,1);else INT("wall_slide",wall_slideshow,0,SLIDESHOW_COUNT-1);else INT("wall_interval",wall_interval,0,SLIDE_INTERVAL_COUNT-1);
        else INT("wall_shuffle",wall_shuffle,0,1);else INT("ambient_date",ambient_date,0,1);else INT("ambient_details",ambient_details,0,1);else INT("ambient_title",ambient_title,0,1);else INT("ambient_opacity",ambient_opacity,30,90);
        else INT("wall_builtin",wall_builtin,0,WALL_BUILTIN_COUNT-1);else INT("wall_night",wall_night,0,1);
        else INT("ambient_clock",ambient_clock,0,1);else INT("ambient_address",ambient_address,0,1);else INT("ambient_hints",ambient_hints,0,1);else INT("ambient_drift",ambient_drift,0,1);
        else INT("wall_library",wall_library,0,1);else INT("wallpaper_brightness",wallpaper_brightness,0,100);else INT("status_battery",status_battery,0,1);else INT("status_network",status_network,0,1);
        else INT("status_audio",status_audio,0,1);else INT("status_cast",status_cast,0,1);else INT("allow_sharing",allow_sharing,0,1);
        else INT("ui_resolution",ui_resolution,0,1);else INT("standby_pairing",standby_pairing,0,1);else INT("discovery",discovery_on,0,1);else INT("stats",stats_show,0,1);
#undef INT
        else if(!strcmp(b,"wallpaper")&&share_name_valid(v))snprintf(s->wallpaper_name,sizeof s->wallpaper_name,"%.96s",v);
        else if(!strcmp(b,"audio_id")&&strlen(v)<64&&strspn(v,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_,-")==strlen(v))snprintf(s->audio_id,sizeof s->audio_id,"%.63s",v);
        else if(!strcmp(b,"zone")&&safe_timezone(v))snprintf(s->tz_name,sizeof s->tz_name,"%s",v);
        else if(!strcmp(b,"region")&&strlen(v)==2&&v[0]>='A'&&v[0]<='Z'&&v[1]>='A'&&v[1]<='Z')snprintf(s->region_code,3,"%.2s",v);
        else if(!strcmp(b,"name")&&*v&&strlen(v)<25&&strspn(v,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -")==strlen(v))snprintf(s->receiver_name,sizeof s->receiver_name,"%.24s",v);
    }
}
static void settings_load(State *s){FILE *f=fopen(PREF_FILE,"r");if(f){settings_parse(s,f);fclose(f);}}
static int signal_bars(int dbm){return dbm>=-50?4:dbm>=-65?3:dbm>=-75?2:dbm>=-90?1:0;}
static bool status_refresh(State *s){
    int old_wifi=s->wifi_bars,old_battery=s->battery,old_ether=s->ethernet,old_charge=s->charging,old_present=s->battery_present,old_power=s->external_power,old_health=s->battery_health;
    s->wifi_bars=-1;s->battery=-1;s->battery_health=-1;s->ethernet=false;s->charging=false;s->battery_present=false;s->external_power=false;
    glob_t g={0};char path[256],b[80];
    if(glob("/sys/class/net/*",0,NULL,&g)==0)for(size_t i=0;i<g.gl_pathc;i++){
        const char *p=g.gl_pathv[i],*name=strrchr(p,'/');if(!name||!strcmp(name+1,"lo"))continue;
        snprintf(path,sizeof path,"%s/phy80211",p);bool wifi=access(path,F_OK)==0;
        snprintf(path,sizeof path,"%s/carrier",p);bool connected=read_line(path,b,sizeof b)&&!strcmp(b,"1");
        if(wifi){if(s->wifi_bars<0)s->wifi_bars=0;}
        else if(connected)s->ethernet=true;
    }globfree(&g);
    FILE *f=fopen("/proc/net/wireless","r");
    if(f){char l[256];while(fgets(l,sizeof l,f)){char *p=strchr(l,':');unsigned st;float quality,level;
        if(p&&sscanf(p+1," %x %f %f",&st,&quality,&level)==3&&level<0&&level>=-120){int bars=signal_bars((int)level);if(bars>s->wifi_bars)s->wifi_bars=bars;}
    }fclose(f);}
    if(glob("/sys/class/power_supply/*",0,NULL,&g)==0)for(size_t i=0;i<g.gl_pathc;i++){
        snprintf(path,sizeof path,"%s/type",g.gl_pathv[i]);if(!read_line(path,b,sizeof b))continue;
        if(strcmp(b,"Battery")){
            snprintf(path,sizeof path,"%s/online",g.gl_pathv[i]);
            if(read_line(path,b,sizeof b)&&!strcmp(b,"1"))s->external_power=true;
            continue;
        }
        if(s->battery_present)continue;
        s->battery_present=true;s->battery_health=battery_health_at(g.gl_pathv[i]);
        snprintf(path,sizeof path,"%s/capacity",g.gl_pathv[i]);if(read_line(path,b,sizeof b))s->battery=bounded_num(b,0,100,-1);
        snprintf(path,sizeof path,"%s/status",g.gl_pathv[i]);if(read_line(path,b,sizeof b))s->charging=!strcmp(b,"Charging")||!strcmp(b,"Full");
    }globfree(&g);
    return old_wifi!=s->wifi_bars||old_battery!=s->battery||old_ether!=s->ethernet||old_charge!=s->charging||old_present!=s->battery_present||old_power!=s->external_power||old_health!=s->battery_health;
}
static void installer_load(State *s){
    FILE *f=fopen(INSTALL_DIR "/disks","r");char b[180];s->disk_count=0;s->disk_choice=0;
    if(f){while(fgets(b,sizeof b,f)&&s->disk_count<8){
        char *a=strtok(b,"|"),*mb=strtok(NULL,"|"),*model=strtok(NULL,"|"),*tok=strtok(NULL,"\r\n");
        if(!a||!mb||!model||!tok||strlen(a)>=16||strlen(tok)!=64)continue;
        DiskChoice *d=&s->disks[s->disk_count++];snprintf(d->dev,sizeof d->dev,"%s",a);snprintf(d->model,sizeof d->model,"%.42s",model);snprintf(d->token,sizeof d->token,"%s",tok);d->mib=strtoul(mb,NULL,10);
    }fclose(f);}
}
