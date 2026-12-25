#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>
#include "o2n/config.h"
#include "o2n/gfx.h"
#include "o2n/modeprof.h"
#include "o2n/upscale.h"
static u64 now; static int charger; static uint32_t nskip, fog=99; static int skips;
u64 armGetSystemTick(void){return now;} u64 armTicksToNs(u64 t){return t;}
AppletOperationMode appletGetOperationMode(void){return 0;} Result psmInitialize(void){return 0;} Result psmGetChargerType(PsmChargerType*c){*c=charger;return 0;}
int o2n_ipc_real_operation_mode(void){return 0;} void o2n_ipc_seed_real_operation_mode(int m){(void)m;}
void o2n_nvn_set_skip(const uint64_t*k,uint32_t n){(void)k;nskip=n;skips++;} static uint32_t wind=999; void o2n_nvn_set_wind(bool s,uint32_t p){wind=s?p:1000;} void o2n_nvn_set_fog_light_half(uint32_t e){fog=e;} void o2n_nvn_live_retarget(uint32_t a,uint32_t b,uint32_t c,uint32_t d,bool e){(void)a;(void)b;(void)c;(void)d;(void)e;}
O2nGfxRuntime g_o2n_gfx;
static int bad;
#define CHECK(c) do{if(!(c)){printf("FAIL %d %s\n",__LINE__,#c);bad++;}}while(0)
static const char*ini; static char base[65536];
static void put(const char*t){FILE*f=fopen(ini,"wb");fputs(t,f);fclose(f);}
static char*with(const char*a,const char*b){static char o[70000];char*p=strstr(base,a);if(!p){printf("no %s\n",a);exit(1);}sprintf(o,"%.*s%s%s",(int)(p-base),base,b,p+strlen(a));return o;}
static void run(int ms){for(int i=0;i<ms;i+=50){now+=50000000ull;o2n_modeprof_charger_tick();o2n_modeprof_settings_tick();o2n_modeprof_poll();}}
int main(int c,char**v){(void)c;static O2nGameInfo gi;static O2nConfig b,m;ini=v[2];FILE*f=fopen(v[3],"rb");base[fread(base,1,sizeof base-1,f)]=0;fclose(f);put(base);
 CHECK(o2n_game_info_load(&gi,v[1]));o2n_config_load(&b,ini);o2n_config_game_defaults(&b,&gi);now=1;charger=v[4][0]-'0';uint32_t md=o2n_modeprof_boot(&b,&m);g_o2n_gfx.upscale=o2n_present_upscale(&gi,&m);g_o2n_gfx.fps_limit=m.fps_limit;o2n_modeprof_init(&gi,&b,&m,md);o2n_modeprof_watch(ini);
 run(5000);CHECK(skips==0&&fog==99);uint32_t up=g_o2n_gfx.upscale;
 put(with("upscaling = fsr1","upscaling = fsr1_soft"));run(2000);CHECK(g_o2n_gfx.upscale==O2N_UP_FSR1_SOFT);
 put(with("upscaling = fsr1","upscaling = none"));run(2000);CHECK(g_o2n_gfx.upscale==0);
 put(with("upscaling = fsr1","upscaling = sharp"));run(2000);CHECK(g_o2n_gfx.upscale==up);
 put(with("fps_limit = 30","fps_limit = 20"));run(2000);CHECK(g_o2n_gfx.fps_limit==20);
 remove(ini);run(3000);CHECK(g_o2n_gfx.fps_limit==20); /* gone for a moment: nothing */
 put("");run(3000);CHECK(g_o2n_gfx.fps_limit==20);
 put(base);run(2000);CHECK(g_o2n_gfx.fps_limit==30);
 int s0=skips;char*x=with("draw_dump_sticks = on","draw_dump_sticks = on\noption = mist:off off\noption = mist:game on");put(x);run(2000);CHECK(skips==s0+1);uint32_t n1=nskip;put(base);run(2000);CHECK(nskip==n1+2);
 put(with("draw_dump_sticks = on","draw_dump_sticks = on\noption = fogstep:game off\noption = fogstep:half on"));run(2000);CHECK(charger==2?1:fog==2);
 put(with("draw_dump_sticks = on","draw_dump_sticks = on\noption = wind:game off\noption = wind:calm on"));run(2000);CHECK(wind==30);put(with("draw_dump_sticks = on","draw_dump_sticks = on\noption = wind:game off\noption = wind:still on"));run(2000);CHECK(wind==0);put(base);run(2000);CHECK(wind==100);
 put(base);run(2000);int s1=skips;run(20000);CHECK(skips==s1);
 printf("live settings test: %d bad (mode %s)\n",bad,o2n_mode_name(md));return bad;}
