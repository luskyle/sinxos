/****************************************************************************
 * tests/usb/test_raspi4b_hid_runtime_boot.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Actual board shell entry. Model console/DTB only, and fail if any PCIe or
 * USB hardware diagnostic is called before the explicit runtime command.
 ****************************************************************************/
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#define CONFIG_DEVICE_TREE 1
#define CONFIG_RASPI4B_PCIE_SELFTEST 1
#define CONFIG_RASPI4B_PCIE_BRINGUP_SELFTEST 1
#define CONFIG_RASPI4B_XHCI_SELFTEST 1
#define CONFIG_RASPI4B_USB_HID_SESSION 1
#define CONFIG_RASPI4B_USB_HID_RUNTIME 1
#include "bsp/arm64/raspi4b/src/raspi4b_shell.c"

static char output[8192];
static size_t used;
static unsigned int resources,shells,closes,commands;
static int resource_error,open_error,shell_error,close_error;
const char *fdt_get(void){return "model";}
uint32_t fdt_get_size(void){return 6;}
int raspi4b_reset(void){return -ENOSYS;}
void raspi4b_console_error(const char *text,int error)
{assert(text && error<0);}
int file_open(struct file *file,const char *path,int flags,...)
{
  assert(!strcmp(path,"/dev/console") && flags==O_RDWR);
  if(open_error)return open_error;
  file->opened=1;return 0;
}
int file_close(struct file *file)
{assert(file->opened);closes++;file->opened=0;return close_error;}
ssize_t file_read(struct file *file,void *data,size_t size)
{assert(file->opened && size==1);*(char *)data='x';return 1;}
ssize_t file_write(struct file *file,const void *data,size_t size)
{
  assert(file->opened && used+size<sizeof(output));
  memcpy(output+used,data,size);used+=size;output[used]=0;return size;
}
int raspi4b_pcie_resources(const void *fdt,unsigned int size,
                         struct raspi4b_pcie_resources_s *result)
{
  assert(fdt && size==6);resources++;memset(result,0,sizeof(*result));return resource_error;
}
int raspi4b_pcie_bringup_selftest(struct raspi4b_pcie_bringup_result_s *r)
{(void)r;assert(0);return -EIO;}
int raspi4b_pcie_xhci_selftest(struct raspi4b_pcie_bringup_result_s *r)
{(void)r;assert(0);return -EIO;}
int raspi4b_xhci_selftest(struct raspi4b_xhci_result_s *r)
{(void)r;assert(0);return -EIO;}
static int dispatch(const struct sinxos_shell_io_s *io,int argc,char *argv[])
{
  assert(io->arg && argc==2 && !strcmp(argv[0],"usbhid") && !strcmp(argv[1],"status"));
  commands++;return -ENODEV;
}
const struct sinxos_shell_command_s g_raspi4b_hid_command=
  {"usbhid","runtime","usbhid status","explicit",dispatch};
int sinxos_shell_run(const struct sinxos_shell_io_s *io)
{
  bool found = false;
  shells++;
  assert(io->read_char && io->write && io->reboot && io->command_count > 0u &&
         !strcmp(io->prompt,"sinxos-rpi4b> "));
  for (size_t i = 0; i < io->command_count; i++)
    {
      if (io->commands[i].handler == g_raspi4b_hid_command.handler)
        {
          found = true;
        }
    }
  assert(found);
  assert(!strstr(output,"PCIEBRINGUP BEGIN") && !strstr(output,"PCIEXHCI BEGIN") &&
         !strstr(output,"XHCITEST BEGIN") && !strstr(output,"USBHIDTEST"));
  char ch;assert(!io->read_char(io->arg,&ch) && ch=='x');
  char *args[]={"usbhid","status"};
  assert(g_raspi4b_hid_command.handler(io,2,args)==-ENODEV);
  return shell_error;
}
int main(void)
{
  for(unsigned int i=0;i<5;i++)
    {
      used=resources=shells=closes=commands=0;output[0]=0;
      resource_error=i==1?-ENODEV:0;open_error=i==2?-EACCES:0;
      shell_error=i==3?-EINTR:0;close_error=i==4?-EIO:0;
      int expected=open_error?open_error:shell_error?shell_error:close_error;
      assert(sinxos_shell_main(0,NULL)==expected);
      assert(shells==(open_error?0u:1u) && commands==shells && closes==shells && resources==shells);
      if(!open_error)assert(strstr(output,"DTB: registered (6 bytes)"));
    }
  puts("Pi 4B actual HID runtime boot passed: 5 console/resource/exit cases, exposed command table and zero automatic PCIe/xHCI/USB hardware diagnostics.");
  return 0;
}
