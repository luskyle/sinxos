#include "sinxos-device.h"

sinxos_device_t* sinxos_device_create()
{
    sinxos_device_t* device = (sinxos_device_t*)malloc(sizeof(sinxos_device_t));
    device->timer = sinxos_timer_create_basic();
    return device;
}