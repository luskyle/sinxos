/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libfdt.h>
#include "bsp/arm64/raspi4b/src/raspi4b_pwm_resources.h"

#define PWM0 "/soc/pwm@7e20c000"
#define PWM1 "/soc/pwm@7e20c800"
#define GPIO "/soc/gpio@7e200000"
#define CLOCK "/soc/cprman@7e101000"
#define P0 GPIO "/pwm0-route"
#define P0ALT GPIO "/pwm0-alt"
#define P0ONE GPIO "/pwm0-one"
#define P0DUP GPIO "/pwm0-dup"
#define P1 GPIO "/pwm1-route"

static unsigned char blob[262144] __attribute__((aligned(8))), before[sizeof(blob)];
static void *fixture;
static unsigned int cases;

static int node(const char *p) { int n=fdt_path_offset(blob,p);assert(n>=0);return n; }
static void reset(void)
{ memset(blob,0,sizeof(blob));assert(!fdt_open_into(fixture,blob,sizeof(blob))); }
static void cells(const char *p,const char *n,const uint32_t *v,unsigned int count)
{
  fdt32_t b[8];assert(count<=8);
  for(unsigned int i=0;i<count;i++)b[i]=cpu_to_fdt32(v[i]);
  assert(!fdt_setprop(blob,node(p),n,b,count*4));
}
static void one(const char *p,const char *n,uint32_t v){cells(p,n,&v,1);}
static void string(const char *p,const char *n,const char *v)
{assert(!fdt_setprop_string(blob,node(p),n,v));}
static void raw(const char *p,const char *n,const void *v,int l)
{assert(!fdt_setprop(blob,node(p),n,v,l));}
static void flag(const char *p,const char *n){assert(!fdt_setprop(blob,node(p),n,NULL,0));}
static void del(const char *p,const char *n){assert(!fdt_delprop(blob,node(p),n));}
static uint32_t phandle_of(const char *p)
{
  uint32_t h=fdt_get_phandle(blob,node(p));
  if(!h) { h=fdt_get_max_phandle(blob)+1;one(p,"phandle",h); }
  assert(h);
  return h;
}
static void ref(const char *p,const char *n,const char *t)
{
  one(p,n,phandle_of(t));
}

static struct raspi4b_pwm_resources_s discover(unsigned int instance,int expected)
{
  struct raspi4b_pwm_resources_s r,original;memset(&r,0xaa,sizeof(r));original=r;
  memcpy(before,blob,sizeof(blob));
  int ret=raspi4b_pwm_resources(blob,sizeof(blob),instance,&r);
  if(ret!=expected)fprintf(stderr,"case=%u instance=%u expected=%d got=%d\n",cases,instance,expected,ret);
  assert(ret==expected&&!memcmp(before,blob,sizeof(blob)));
  if(ret<0)
    assert(!memcmp(&r,&original,sizeof(r)));
  cases++;
  return r;
}

static void normal(void)
{
  reset();struct raspi4b_pwm_resources_s r=discover(0,0);
  assert(r.instance==0&&r.node==node(PWM0)&&r.clock_node==node(CLOCK)&&
         r.gpio_node==node(GPIO)&&r.base==0xfe20c000&&r.size==0x28&&
         r.gpio_base==0xfe200000&&r.gpio_size==0xb4&&r.clock_id==30&&
         r.assigned_rate_hz==50000000&&r.channel_mask==3);
  assert(r.pins[0].pin==12&&r.pins[1].pin==13&&r.pins[0].function==4&&
         r.pins[1].function==4&&r.pins[0].pull_present&&r.pins[0].pull==0);

  reset();string(PWM0,"status","disabled");string(PWM1,"status","okay");
  r=discover(1,0);
  assert(r.instance==1&&r.base==0xfe20c800&&r.size==0x28&&r.channel_mask==3&&
         r.pins[0].pin==40&&r.pins[1].pin==41&&
         r.pins[0].function==4&&r.pins[1].function==4);

  reset();ref(PWM0,"pinctrl-0",P0ALT);r=discover(0,0);
  assert(r.pins[0].pin==18&&r.pins[1].pin==19&&r.pins[0].function==2&&
         r.pins[1].function==2);
  reset();ref(PWM0,"pinctrl-0",P0ONE);r=discover(0,0);
  assert(r.channel_mask==2&&r.pins[1].pin==45&&r.pins[1].function==4);
  reset();del(PWM0,"assigned-clocks");del(PWM0,"assigned-clock-rates");
  r=discover(0,0);assert(r.assigned_rate_hz==0);
}

static void invalid(void)
{
  struct raspi4b_pwm_resources_s r;reset();
  assert(raspi4b_pwm_resources(NULL,sizeof(blob),0,&r)==-EINVAL);
  assert(raspi4b_pwm_resources(blob,8,0,&r)==-EINVAL);
  assert(raspi4b_pwm_resources(blob,sizeof(blob),0,NULL)==-EINVAL);
  discover(2,-ENOTSUP);discover(3,-ENOTSUP);
  for(unsigned int i=0;i<56;i++)
    {
      reset();int error=-EINVAL;
      switch(i)
        {
          case 0:string("/","compatible","raspberrypi,400");error=-ENODEV;break;
          case 1:string("/soc","status","disabled");error=-ENODEV;break;
          case 2:string(PWM0,"status","disabled");error=-ENODEV;break;
          case 3:string(PWM0,"compatible","test,pwm");error=-ENODEV;break;
          case 4:cells(PWM0,"reg",(uint32_t[]){0x7e20c004,0x28},2);break;
          case 5:cells(PWM0,"reg",(uint32_t[]){0x7e20c000,0x27},2);break;
          case 6:cells(PWM0,"reg",(uint32_t[]){0x7e20c000,0x28,0x7e20d000,4},4);break;
          case 7:one(PWM0,"#pwm-cells",2);break;
          case 8:string(CLOCK,"status","disabled");error=-ENODEV;break;
          case 9:one(CLOCK,"#clock-cells",0);break;
          case 10:cells(PWM0,"clocks",(uint32_t[]){fdt_get_phandle(blob,node(CLOCK)),29},2);break;
          case 11:cells(PWM0,"clocks",(uint32_t[]){fdt_get_phandle(blob,node(PWM0)),30},2);break;
          case 12:cells(PWM0,"clocks",(uint32_t[]){fdt_get_phandle(blob,node(CLOCK))},1);break;
          case 13:cells(PWM0,"clocks",(uint32_t[]){fdt_get_phandle(blob,node(CLOCK)),30,0,0},4);break;
          case 14:cells(PWM0,"assigned-clocks",(uint32_t[]){fdt_get_phandle(blob,node(CLOCK)),29},2);break;
          case 15:cells(PWM0,"assigned-clocks",(uint32_t[]){fdt_get_phandle(blob,node(PWM0)),30},2);break;
          case 16:one(PWM0,"assigned-clock-rates",0);break;
          case 17:del(PWM0,"assigned-clocks");break;
          case 18:del(PWM0,"assigned-clock-rates");break;
          case 19:cells(PWM0,"assigned-clock-rates",(uint32_t[]){1,2},2);break;
          case 20:flag(PWM0,"dmas");error=-ENOTSUP;break;
          case 21:cells(PWM0,"dmas",(uint32_t[]){1,2,3,4,5,6},6);error=-ENOTSUP;break;
          case 22:del(PWM0,"pinctrl-0");error=-EINVAL;break;
          case 23:string(PWM0,"pinctrl-names","sleep");error=-ENOTSUP;break;
          case 24:ref(PWM0,"pinctrl-1",P0);error=-ENOTSUP;break;
          case 25:raw(P0"/pins-pwm","pins","gpio52\0gpio53",14);error=-ENOTSUP;break;
          case 26:ref(PWM0,"pinctrl-0",P0DUP);break;
          case 27:raw(P0"/pins-pwm","pins","gpio12\0gpio13\0gpio45",21);error=-ENOTSUP;break;
          case 28:raw(P0"/pins-pwm","pins","gpio12\0gpio12",14);break;
          case 29:string(P0"/pins-pwm","function","alt1");error=-ENOTSUP;break;
          case 30:raw(P0"/pins-pwm","pins","gpio40\0gpio41",14);error=-ENOTSUP;break;
          case 31:raw(P0"/pins-pwm","pins","gpio12",7);error=0;break;
          case 32:string(P0"/pins-pwm","function","bad");error=-ENOTSUP;break;
          case 33:del(P0"/pins-pwm","bias-disable");error=0;break;
          case 34:one(P0"/pins-pwm","drive-strength",8);error=-ENOTSUP;break;
          case 35:del(GPIO,"gpio-controller");break;
          case 36:one(GPIO,"#gpio-cells",3);break;
          case 37:cells(GPIO,"reg",(uint32_t[]){0x7e200004,0xb4},2);break;
          case 38:string(GPIO,"status","disabled");error=-ENODEV;break;
          case 39:ref("/test-owner","pinctrl-1",P0);error=-EBUSY;break;
          case 40:cells("/test-owner","reset-gpios",
                         (uint32_t[]){phandle_of(GPIO),12,1},3);error=-EBUSY;break;
          case 41:assert(fdt_add_subnode(blob,node("/soc"),"alias@7e20c008")>=0);
                  cells("/soc/alias@7e20c008","reg",(uint32_t[]){0x7e20c008,0x20},2);
                  error=-EBUSY;break;
          case 42:assert(fdt_add_subnode(blob,node("/soc"),"dup-clock")>=0);
                  string("/soc/dup-clock","compatible","brcm,bcm2711-cprman");
                  error=-ENODEV;break;
          case 43:ref(PWM0,"pinctrl-0",PWM1);error=-ENOTSUP;break;
          case 44:cells(P0"/pins-pwm","pins",(uint32_t[]){1},1);break;
          case 45:flag(P0,"pinctrl-names");error=-ENOTSUP;break;
          case 46:del(PWM0,"clocks");break;
          case 47:raw(P0"/pins-pwm","pins","gpio18\0gpio19",14);error=-ENOTSUP;break;
          case 48:raw(P0"/pins-pwm","pins","gpio13\0gpio45",14);break;
          case 49:raw(P0"/pins-pwm","pins","gpio12\0gpio19",14);error=-ENOTSUP;break;
          case 50:raw(P0"/pins-pwm","pins","gpio45\0gpio13",14);break;
          case 51:raw(P0"/pins-pwm","pins","gpio18\0gpio12",14);error=-ENOTSUP;break;
          case 52:raw(P0"/pins-pwm","pins","gpio19\0gpio18",14);error=-ENOTSUP;break;
          case 53:one(PWM0,"#pwm-cells",4);break;
          case 54:cells(PWM0,"reg",(uint32_t[]){0x7e20c800,0x28},2);break;
          case 55:string("/","status","disabled");error=-ENODEV;break;
        }
      discover(0,error);
    }
}

static void *load(const char *p)
{
  FILE*f=fopen(p,"rb");assert(f&&!fseek(f,0,SEEK_END));long n=ftell(f);
  assert(n>0&&(size_t)n<sizeof(blob));rewind(f);void*b=malloc(n);assert(b);
  assert(fread(b,1,n,f)==(size_t)n&&!fclose(f)&&!fdt_check_full(b,n));return b;
}

static void baseline(const char *p)
{
  void *saved=fixture;fixture=load(p);
  reset();discover(0,-ENODEV);discover(1,-ENODEV);
  string(PWM0,"status","okay");discover(0,-ENOTSUP);
  reset();string(PWM1,"status","okay");discover(1,-EINVAL);
  string("/soc/serial@7e201000","status","disabled");
  /* Removing the unresolved PL011 placeholder still leaves a declared
   * pin/GPIO/MMIO conflict on the real blob; never override it in memory.
   */
  discover(1,-EBUSY);
  free(fixture);fixture=saved;
}

int main(int argc,char **argv)
{
  assert(argc>=2);fixture=load(argv[1]);normal();invalid();
  if(argc>2)baseline(argv[2]);
  free(fixture);
  printf("PWM board resources passed: %u read-only cases, routes, clock30, assigned-rate hints and shared conflicts.\n",cases);
  return 0;
}
