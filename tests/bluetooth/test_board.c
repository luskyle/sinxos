/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libfdt.h>
#include "bsp/arm64/raspi4b/src/raspi4b_bt_resources.h"

#define UART "/soc/serial@7e215040"
#define BT UART "/bluetooth"
#define AUX "/soc/aux@7e215000"
#define CLOCK "/soc/cprman@7e101000"
#define GPIO "/soc/gpio@7e200000"
#define FWGPIO "/soc/firmware/firmware-gpio"
#define PINS GPIO "/uart1-bt"

static unsigned char blob[262144] __attribute__((aligned(8))), before[sizeof(blob)];
static void *fixture; static unsigned int cases;
static int node(const char *p){int n=fdt_path_offset(blob,p);assert(n>=0);return n;}
static void reset(void){memset(blob,0,sizeof(blob));assert(!fdt_open_into(fixture,blob,sizeof(blob)));}
static void cells(const char *p,const char *n,const uint32_t *v,unsigned int c)
{fdt32_t b[8];assert(c<=8);for(unsigned i=0;i<c;i++)b[i]=cpu_to_fdt32(v[i]);assert(!fdt_setprop(blob,node(p),n,b,c*4));}
static void one(const char *p,const char *n,uint32_t v){cells(p,n,&v,1);}
static void string(const char *p,const char *n,const char *v){assert(!fdt_setprop_string(blob,node(p),n,v));}
static void raw(const char *p,const char *n,const void *v,int l){assert(!fdt_setprop(blob,node(p),n,v,l));}
static void del(const char *p,const char *n){assert(!fdt_delprop(blob,node(p),n));}
static uint32_t phandle_of(const char *p){uint32_t h=fdt_get_phandle(blob,node(p));if(!h){h=fdt_get_max_phandle(blob)+1;one(p,"phandle",h);}assert(h);return h;}

static struct raspi4b_bt_resources_s discover(int expected)
{
  struct raspi4b_bt_resources_s r, original;
  memset(&r,0xaa,sizeof(r)); original=r; memcpy(before,blob,sizeof(blob));
  int ret=raspi4b_bt_resources(blob,sizeof(blob),&r);
  if(ret!=expected)fprintf(stderr,"case=%u expected=%d got=%d\n",cases,expected,ret);
  assert(ret==expected&&!memcmp(before,blob,sizeof(blob)));
  if(ret<0)assert(!memcmp(&r,&original,sizeof(r)));
  cases++;return r;
}

static void normal(void)
{
  reset();struct raspi4b_bt_resources_s r=discover(0);
  assert(r.base==0xfe215040&&r.size==0x40&&r.aux_base==0xfe215000&&
         r.aux_size==8&&r.gpio_base==0xfe200000&&r.gpio_size==0xb4&&
         r.irq==93&&r.max_speed==230400&&r.shutdown_gpio==0&&
         r.pin_mask==(UINT64_C(15)<<30)&&r.node==node(UART)&&r.child==node(BT)&&
         r.clock_node==node(CLOCK)&&r.aux_node==node(AUX)&&
         r.gpio_node==node(GPIO)&&r.firmware_gpio_node==node(FWGPIO)&&
         r.console_node==node("/soc/serial@7e201000")&&
         r.console_pin_mask==(UINT64_C(3)<<14));
  for(unsigned i=0;i<4;i++)assert(r.pins[i].function==2);
}

static void invalid(void)
{
  struct raspi4b_bt_resources_s r;reset();
  assert(raspi4b_bt_resources(NULL,sizeof(blob),&r)==-EINVAL);
  assert(raspi4b_bt_resources(blob,8,&r)==-EINVAL);
  assert(raspi4b_bt_resources(blob,sizeof(blob),NULL)==-EINVAL);
  for(unsigned i=0;i<31;i++){
    reset();int e=-EINVAL;
    switch(i){
      case 0:string("/","compatible","raspberrypi,400");e=-ENODEV;break;
      case 1:string(UART,"status","disabled");e=-ENODEV;break;
      case 2:string(UART,"compatible","x");e=-ENODEV;break;
      case 3:cells(UART,"reg",(uint32_t[]){0x7e215044,0x40},2);break;
      case 4:cells(UART,"reg",(uint32_t[]){0x7e215040,0x3f},2);break;
      case 5:one(UART,"interrupts",93);break;
      case 6:string(AUX,"status","disabled");e=-ENODEV;break;
      case 7:cells(AUX,"reg",(uint32_t[]){0x7e215004,8},2);break;
      case 8:one(AUX,"#clock-cells",0);break;
      case 9:cells(AUX,"clocks",(uint32_t[]){phandle_of(CLOCK),19},2);break;
      case 10:cells(UART,"clocks",(uint32_t[]){phandle_of(AUX),1},2);break;
      case 11:string(BT,"status","disabled");e=-ENODEV;break;
      case 12:string(BT,"compatible","x");e=-ENODEV;break;
      case 13:one(BT,"max-speed",2000000);break;
      case 14:cells(BT,"shutdown-gpios",(uint32_t[]){phandle_of(GPIO),0,0},3);break;
      case 15:cells(BT,"shutdown-gpios",(uint32_t[]){phandle_of(FWGPIO),1,0},3);break;
      case 16:cells(BT,"shutdown-gpios",(uint32_t[]){phandle_of(FWGPIO),0,1},3);break;
      case 17:string(FWGPIO,"status","disabled");e=-ENODEV;break;
      case 18:one(FWGPIO,"#gpio-cells",3);break;
      case 19:del(FWGPIO,"gpio-controller");break;
      case 20:raw(PINS,"brcm,pins","gpio30\0gpio31\0gpio32",16);break;
      case 21:one(PINS,"brcm,function",1);e=-ENOTSUP;break;
      case 22:del(UART,"pinctrl-0");break;
      case 23:one(UART,"pinctrl-0",phandle_of(GPIO));e=-ENOTSUP;break;
      case 24:cells("/test-owner","pinctrl-0",(uint32_t[]){phandle_of(PINS)},1);e=-EBUSY;break;
      case 25:cells("/test-owner","reset-gpios",(uint32_t[]){phandle_of(GPIO),30,1},3);e=-EBUSY;break;
      case 26:assert(fdt_add_subnode(blob,node("/soc"),"alias@7e215044")>=0);cells("/soc/alias@7e215044","reg",(uint32_t[]){0x7e215044,0x20},2);e=-EBUSY;break;
      case 27:del(UART,"clocks");break;
      case 28:string("/soc/serial@7e201000","status","disabled");e=-ENODEV;break;
      case 29:cells(GPIO "/console-route","brcm,pins",(uint32_t[]){32,33},2);e=-EBUSY;break;
      case 30:one(GPIO "/console-route","brcm,function",2);e=-ENOTSUP;break;
    }
    discover(e);
  }
}

static void *load(const char *p)
{FILE*f=fopen(p,"rb");assert(f&&!fseek(f,0,SEEK_END));long n=ftell(f);assert(n>0&&(size_t)n<sizeof(blob));rewind(f);void*b=malloc(n);assert(b);assert(fread(b,1,n,f)==(size_t)n&&!fclose(f)&&!fdt_check_full(b,n));return b;}

static void baseline(const char *p)
{
  void *saved=fixture;fixture=load(p);reset();discover(-ENODEV);
  string(BT,"status","okay");discover(-EBUSY);/* Stock console owns GPIO32/33. */
  one(UART,"pinctrl-0",phandle_of(GPIO "/uart1_bt_pins"));
  discover(-EBUSY); /* Stock PL011 console still owns GPIO32/33. */
  one("/soc/serial@7e201000","pinctrl-0",phandle_of(GPIO "/uart0-gpio14"));
  struct raspi4b_bt_resources_s r=discover(0);
  assert(r.irq==93&&r.max_speed==230400&&r.pin_mask==(UINT64_C(15)<<30));
  free(fixture);fixture=saved;
}

int main(int argc,char **argv)
{assert(argc>=2);fixture=load(argv[1]);normal();invalid();if(argc>2)baseline(argv[2]);free(fixture);printf("Bluetooth board resources passed: %u read-only cases.\n",cases);return 0;}
