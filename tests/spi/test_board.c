/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libfdt.h>
#include "bsp/arm64/raspi4b/src/raspi4b_spi_resources.h"

#define SPI0 "/soc/spi@7e204000"
#define GPIO "/soc/gpio@7e200000"
#define CLOCK "/soc/cprman@7e101000"
#define D0 SPI0 "/device@0"
#define D1 SPI0 "/device@1"
static unsigned char blob[262144] __attribute__((aligned(8))), before[sizeof(blob)];
static void *fixture;
static unsigned int cases;
static const unsigned int buses[] = {0,3,4,5,6};
static const char *paths[] = {SPI0,"/soc/spi@7e204600","/soc/spi@7e204800",
  "/soc/spi@7e204a00","/soc/spi@7e204c00"};

static int node(const char *path)
{ int n=fdt_path_offset(blob,path);assert(n>=0);return n; }
static void reset(void)
{ memset(blob,0,sizeof(blob));assert(!fdt_open_into(fixture,blob,sizeof(blob))); }
static void cells(const char *path,const char *name,const uint32_t *v,unsigned int n)
{
  fdt32_t b[16];assert(n<=16);
  for(unsigned int i=0;i<n;i++) {b[i]=cpu_to_fdt32(v[i]);}
  assert(!fdt_setprop(blob,node(path),name,b,n*4));
}
static void one(const char *p,const char *n,uint32_t v) {cells(p,n,&v,1);}
static void string(const char *p,const char *n,const char *v)
{ assert(!fdt_setprop_string(blob,node(p),n,v)); }
static void flag(const char *p,const char *n) {assert(!fdt_setprop(blob,node(p),n,NULL,0));}
static void del(const char *p,const char *n) {assert(!fdt_delprop(blob,node(p),n));}
static void reference(const char *p,const char *n,const char *target)
{uint32_t h=fdt_get_phandle(blob,node(target));assert(h);one(p,n,h);}

static struct raspi4b_spi_resources_s discover(unsigned int bus,int expected)
{
  struct raspi4b_spi_resources_s r,original;memset(&r,0xaa,sizeof(r));original=r;
  memcpy(before,blob,sizeof(blob));
  int ret=raspi4b_spi_resources(blob,sizeof(blob),bus,&r);
  if(ret!=expected) {fprintf(stderr,"case=%u bus=%u expected=%d got=%d\n",cases,bus,expected,ret);}
  assert(ret==expected && !memcmp(before,blob,sizeof(blob)));
  if(ret<0) {assert(!memcmp(&r,&original,sizeof(r)));}
  cases++;return r;
}

static void normal(void)
{
  const uint8_t expected[5][5]={{9,10,11,8,7},{1,2,3,0,24},{5,6,7,4,25},
    {13,14,15,12,26},{19,20,21,18,27}};
  const uintptr_t addresses[]={0xfe204000,0xfe204600,0xfe204800,0xfe204a00,0xfe204c00};
  for(unsigned int b=0;b<5;b++)
    for(unsigned int mode=0;mode<4;mode++)
      {
        reset();string(SPI0,"status","disabled");string(paths[b],"status","okay");
        char device[96];snprintf(device,sizeof(device),"%s/device@0",paths[b]);
        if(mode&1) {flag(device,"spi-cpha");}
        if(mode&2) {flag(device,"spi-cpol");}
        struct raspi4b_spi_resources_s r=discover(buses[b],0);
        assert(r.bus==buses[b] && r.base==addresses[b] && r.size==0x200 &&
               r.irq==150 && r.clock_id==20 && r.num_cs==2 && r.device_mask==3 &&
               r.signal_mask==31 && r.gpio_base==0xfe200000 && r.gpio_size==0xb4 &&
               r.gpio_node==node(GPIO) && r.clock_node==node(CLOCK));
        assert(r.devices[0].node==node(device) && r.devices[0].mode==mode &&
               r.devices[0].maximum_frequency==1000000 &&
               r.devices[1].maximum_frequency==5000000);
        for(unsigned int i=0;i<5;i++)
          {assert(r.signals[i].pin==expected[b][i] &&
                  r.signals[i].function==(b==0?4:i==4?2:7));}
        if(b==0) {assert(r.signals[1].pull==2 && r.signals[3].pull==1);}
        if(b==1) {assert(r.signals[4].pull_present && r.signals[4].pull==1);}
        if(b==2) {assert(!r.signals[0].pull_present);}
      }
  reset();cells(SPI0,"cs-gpios",(uint32_t[]){0,0},2);discover(0,0);
  one(SPI0,"num-cs",2);discover(0,0);
  one(D0,"spi-rx-bus-width",1);one(D0,"spi-tx-bus-width",1);discover(0,0);
  reset();string(SPI0,"compatible","brcm,bcm2711-spi");discover(0,0);
  flag(SPI0,"spi-controller");discover(0,0);
  /* Exact alternate routes and a mixed legal mux, not only header pins. */
  const uint8_t routes[][5]={{37,38,39,36,35},{40,41,42,43,44},{37,41,11,36,35}};
  const uint8_t functions[][5]={{4,4,4,4,4},{3,3,3,3,3},{4,3,4,4,4}};
  for(unsigned int n=0;n<3;n++)
    {
      reset();uint32_t pins[5],mux[5];
      for(unsigned int i=0;i<5;i++) {pins[i]=routes[n][i];mux[i]=functions[n][i];}
      cells(GPIO "/spi0","brcm,pins",pins,5);cells(GPIO "/spi0","brcm,function",mux,5);
      struct raspi4b_spi_resources_s r=discover(0,0);
      for(unsigned int i=0;i<5;i++) {assert(r.signals[i].pin==pins[i]);}
    }
  reset();string(D1,"status","disabled");one(SPI0,"num-cs",1);
  cells(GPIO "/spi0","brcm,pins",(uint32_t[]){9,10,11,8},4);
  one(GPIO "/spi0","brcm,pull",2);
  struct raspi4b_spi_resources_s r=discover(0,0);
  assert(r.num_cs==1 && r.device_mask==1 && r.signal_mask==15 && r.devices[1].node==-1);
  reset();string(D0,"status","disabled");
  cells(GPIO "/spi0","brcm,pins",(uint32_t[]){9,10,11,7},4);
  one(GPIO "/spi0","brcm,pull",0);
  r=discover(0,0);assert(r.device_mask==2 && r.signal_mask==23 && r.devices[0].node==-1);
}

static void invalid(void)
{
  struct raspi4b_spi_resources_s r;reset();
  assert(raspi4b_spi_resources(NULL,sizeof(blob),0,&r)==-EINVAL);
  assert(raspi4b_spi_resources(blob,8,0,&r)==-EINVAL);
  assert(raspi4b_spi_resources(blob,sizeof(blob),0,NULL)==-EINVAL);
  discover(1,-ENOTSUP);discover(2,-ENOTSUP);discover(7,-ENOTSUP);
  for(unsigned int i=0;i<58;i++)
    {
      reset();int error=-EINVAL;
      switch(i)
        {
          case 0:string("/","compatible","raspberrypi,400");error=-ENODEV;break;
          case 1:string("/soc","status","disabled");error=-ENODEV;break;
          case 2:string(SPI0,"status","disabled");error=-ENODEV;break;
          case 3:string(SPI0,"compatible","brcm,bcm2835-aux-spi");error=-ENODEV;break;
          case 4:cells(SPI0,"reg",(uint32_t[]){0x7e204004,0x200},2);break;
          case 5:cells(SPI0,"reg",(uint32_t[]){0x7e204000,0x17},2);break;
          case 6:cells(SPI0,"reg",(uint32_t[]){0x7e204000,0x201},2);break;
          case 7:cells(SPI0,"reg",(uint32_t[]){0x7e204000,0x200,0x7e208000,0x20},4);break;
          case 8:cells(SPI0,"interrupts",(uint32_t[]){0,117,4},3);break;
          case 9:cells(SPI0,"interrupts",(uint32_t[]){0,118,1},3);break;
          case 10:cells(SPI0,"interrupts",(uint32_t[]){0,118,4,0,118,4},6);break;
          case 11:one(SPI0,"#address-cells",2);break;
          case 12:one(SPI0,"#size-cells",1);break;
          case 13:cells(SPI0,"clocks",(uint32_t[]){fdt_get_phandle(blob,node(CLOCK)),19},2);break;
          case 14:one(CLOCK,"#clock-cells",0);break;
          case 15:string(CLOCK,"status","disabled");error=-ENODEV;break;
          case 16:one(GPIO,"#gpio-cells",3);break;
          case 17:del(GPIO,"gpio-controller");break;
          case 18:one(SPI0,"num-cs",3);error=-ENOTSUP;break;
          case 19:one(SPI0,"num-cs",0);error=-ENOTSUP;break;
          case 20:cells(SPI0,"cs-gpios",(uint32_t[]){fdt_get_phandle(blob,node(GPIO)),8,1},3);error=-ENOTSUP;break;
          case 21:flag(SPI0,"spi-slave");error=-ENOTSUP;break;
          case 22:one(D0,"spi-max-frequency",0);break;
          case 23:del(D0,"spi-max-frequency");break;
          case 24:one(D1,"reg",0);break;
          case 25:one(D1,"reg",2);break;
          case 26:del(D0,"compatible");break;
          case 27:flag(D0,"compatible");error=-ENODEV;break;
          case 28:one(D0,"spi-cpha",1);break;
          case 29:flag(D0,"spi-cs-high");error=-ENOTSUP;break;
          case 30:flag(D0,"spi-lsb-first");error=-ENOTSUP;break;
          case 31:flag(D0,"spi-3wire");error=-ENOTSUP;break;
          case 32:one(D0,"spi-rx-bus-width",4);error=-ENOTSUP;break;
          case 33:one(D0,"spi-tx-bus-width",2);error=-ENOTSUP;break;
          case 34:one(D0,"spi-cs-setup-delay-ns",100);error=-ENOTSUP;break;
          case 35:string(D0,"status","disabled");string(D1,"status","disabled");error=-ENODEV;break;
          case 36:reference(SPI0,"pinctrl-1",GPIO "/spi0");error=-ENOTSUP;break;
          case 37:one(GPIO "/spi0","drive-strength",8);error=-ENOTSUP;break;
          case 38:one(GPIO "/spi0","brcm,function",1);error=-ENOTSUP;break;
          case 39:cells(GPIO "/spi0","brcm,pins",(uint32_t[]){9,10,11,8,8},5);break;
          case 40:cells(GPIO "/spi0","brcm,pins",(uint32_t[]){9,10,11,8,37},5);break;
          case 41:flag(SPI0,"spi-cpha");error=-ENOTSUP;break;
          case 42:one(SPI0,"spi-controller",1);break;
          case 43:string(SPI0,"compatible","brcm,bcm7211-spi");error=-ENODEV;break;
          case 44:flag(SPI0,"cs-gpios");error=-ENOTSUP;break;
          case 45:cells(SPI0,"cs-gpios",(uint32_t[]){0,0,0},3);error=-ENOTSUP;break;
          case 46:one(SPI0,"num-cs",1);break; /* CS1 child exceeds controller limit. */
          case 47:flag(SPI0,"num-cs");break;
          case 48:one(D0,"spi-tx-bus-width",0);error=-ENOTSUP;break;
          case 49:flag(D0,"spi-rx-bus-width");break;
          case 50:flag(D0,"spi-cpol");one(D0,"spi-cpha",0);break;
          case 51:flag(D0,"spi-unknown-feature");error=-ENOTSUP;break;
          case 52:flag(SPI0,"spi-unknown-feature");error=-ENOTSUP;break;
          case 53:string("/","status","disabled");error=-ENODEV;break;
          case 54:cells(GPIO "/spi0","brcm,pins",(uint32_t[]){10,11,8,7},4);
                  one(GPIO "/spi0","brcm,pull",0);break; /* Missing MISO. */
          case 55:cells(GPIO "/spi0","brcm,pins",(uint32_t[]){9,10,11},3);
                  one(GPIO "/spi0","brcm,pull",0);break;
          case 56:one(GPIO "/spi0","brcm,pull",3);break;
          case 57:reference(SPI0,"cs-gpios",GPIO);error=-ENOTSUP;break;
        }
      discover(0,error);
    }
  for(unsigned int b=1;b<5;b++)
    {
      reset();string(SPI0,"status","disabled");string(paths[b],"status","okay");
      const char *group[]={"",GPIO "/spi3/cs1",GPIO "/spi4",GPIO "/spi5/cs1",GPIO "/spi6"};
      if(b==1 || b==3) {string(group[b],"function","alt3");}
      else {cells(group[b],"brcm,function",(uint32_t[]){7,7,7,7,7},5);}
      discover(buses[b],-ENOTSUP);
    }
}

static void conflicts(void)
{
  reset();reference("/test-owner","pinctrl-1",GPIO "/spi0");discover(0,-EBUSY);
  string("/test-owner","status","disabled");discover(0,0);
  reset();cells("/test-owner","reset-gpios",
    (uint32_t[]){fdt_get_phandle(blob,node(GPIO)),10,0},3);discover(0,-EBUSY);
  reset();assert(fdt_add_subnode(blob,node(GPIO),"hog")>=0);flag(GPIO "/hog","gpio-hog");
  cells(GPIO "/hog","gpios",(uint32_t[]){7,0},2);discover(0,-EBUSY);
  string(GPIO "/hog","status","disabled");discover(0,0);
  reset();assert(fdt_add_subnode(blob,node("/soc"),"alias@7e204008")>=0);
  cells("/soc/alias@7e204008","reg",(uint32_t[]){0x7e204008,0x20},2);
  discover(0,-EBUSY);string("/soc/alias@7e204008","status","disabled");discover(0,0);
  reset();assert(fdt_add_subnode(blob,node("/soc"),"duplicate-clock")>=0);
  string("/soc/duplicate-clock","compatible","brcm,bcm2711-cprman");discover(0,-ENODEV);
  /* The inclusive last byte may fit the FDT's 64-bit bus, but an interval
   * whose exclusive end wraps cannot be used by the MMIO overlap check.
   */
  reset();cells("/soc","ranges",(uint32_t[]){0x7e000000,0,0xfe000000,0x01800000,
    0x60000000,0xffffffff,0xfffffff0,0x10},8);
  assert(fdt_add_subnode(blob,node("/soc"),"top@60000000")>=0);
  cells("/soc/top@60000000","reg",(uint32_t[]){0x60000000,8},2);discover(0,0);
  cells("/soc/top@60000000","reg",(uint32_t[]){0x60000000,16},2);discover(0,-EINVAL);
}

static void *load(const char *path)
{
  FILE *f=fopen(path,"rb");assert(f && !fseek(f,0,SEEK_END));long n=ftell(f);
  assert(n>0 && (size_t)n<sizeof(blob));rewind(f);void *p=malloc(n);assert(p);
  assert(fread(p,1,n,f)==(size_t)n && !fclose(f) && !fdt_check_full(p,n));return p;
}

static void baseline(const char *path)
{
  void *saved=fixture;fixture=load(path);
  for(unsigned int b=0;b<5;b++)
    {
      reset();discover(buses[b],-ENODEV);
      string(paths[b],"status","okay");
      if(b==0)
        {
          discover(buses[b],-ENOTSUP); /* SPI0 describes real GPIO CS. */
          del(paths[b],"cs-gpios");
        }
      else
        {
          discover(buses[b],-ENODEV); /* SPI3..6 have no described peripheral. */
          for(unsigned int cs=0;cs<2;cs++)
            {
              char name[16],path[96];snprintf(name,sizeof(name),"test@%u",cs);
              assert(fdt_add_subnode(blob,node(paths[b]),name)>=0);
              snprintf(path,sizeof(path),"%s/%s",paths[b],name);
              string(path,"compatible","test,spi");one(path,"reg",cs);
              one(path,"spi-max-frequency",1000000);
            }
        }
      discover(buses[b],-ENOTSUP); /* Real CS FSEL is GPIO output. */
      char group[96];snprintf(group,sizeof(group),GPIO "/spi%u_cs_pins",buses[b]);
      cells(group,"brcm,function",(uint32_t[]){b==0?4:7,b==0?4:2},2);
      discover(buses[b],-EINVAL); /* Actual base UART has unresolved pinctrl placeholder. */
      /* Host-memory-only variants; never saved/applied or used as board
       * images. Real admission needs the firmware's final DTB and live UART.
       */
      string("/soc/serial@7e201000","status","disabled");
      struct raspi4b_spi_resources_s r=discover(buses[b],0);
      assert(r.signal_mask==31 && r.device_mask==3 && r.gpio_size==0xb4);
    }
  free(fixture);fixture=saved;
}

int main(int argc,char **argv)
{
  assert(argc==2 || argc==3);fixture=load(argv[1]);
  normal();invalid();conflicts();if(argc==3) {baseline(argv[2]);}
  free(fixture);
  printf("SPI board DTB resources passed: %u read-only cases, five normal controllers, "
    "native signal mux/CS, explicit peripherals, clock/IRQ/MMIO and shared "
    "pin/GPIO conflict checks; DTB and failed outputs unchanged.\n",cases);
  return 0;
}
