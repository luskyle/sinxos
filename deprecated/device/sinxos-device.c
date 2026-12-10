#include "ltd-device.h"

ltd_device_t* ltd_device_create()
{
    ltd_device_t* device = (ltd_device_t*)malloc(sizeof(ltd_device_t));
    device->timer = ltd_timer_create_basic();
    return device;
}