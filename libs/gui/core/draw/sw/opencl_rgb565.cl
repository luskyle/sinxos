__kernel void process_image_row(
    __local ushort* dest_buf_u16,
    ushort w,
    ushort h,
    ushort color16,
    ushort dest_stride
) {
    // 获取当前工作项的行索引
    ushort y = get_global_id(0);

    // 如果当前行的索引超出了图像高度，则返回
    if (y >= h) return;

    __local ushort* dest_end_final = dest_buf_u16 + w;
    __local ushort* dest_end_mid = dest_buf_u16 + ((w - 1) & ~(0xF));
    if(dest_buf_u16[0] & 0x3)
    {
        dest_buf_u16[0] = color16;
        dest_buf_u16++;
    }

    // 计算 32 位颜色值
    uint c32 = (uint)color16 + ((uint)color16 << 16);

    // 对齐后的内存处理：处理每行的 32 位块
    __local uint* dest32 = (__local uint*)dest_buf_u16;

    while (dest32 < (__local uint*)dest_end_mid) {
        dest32[0] = c32;
        dest32[1] = c32;
        dest32[2] = c32;
        dest32[3] = c32;
        dest32[4] = c32;
        dest32[5] = c32;
        dest32[6] = c32;
        dest32[7] = c32;
        dest32 += 8; 
    }

    dest_buf_u16 = (__local ushort *)dest32;

    while (dest_buf_u16 < dest_end_final) { 
        *dest_buf_u16 = color16; 
        dest_buf_u16++; 
    } 

    dest_buf_u16 = dest_buf_u16 + dest_stride; 
    dest_buf_u16 -= w;
}

inline ushort color_16_16_mix(ushort c1, ushort c2, uchar mix)
{
    if(mix == 255) return c1;
    if(mix == 0) return c2;

    ushort ret;

    /* Source: https://stackoverflow.com/a/50012418/1999969*/
    mix = (uint)((uint)mix + 4) >> 3;

    /*0x7E0F81F = 0b00000111111000001111100000011111*/
    uint bg = (uint)(c2 | ((uint)c2 << 16)) & 0x7E0F81F;
    uint fg = (uint)(c1 | ((uint)c1 << 16)) & 0x7E0F81F;
    uint result = ((((fg - bg) * mix) >> 5) + bg) & 0x7E0F81F;
    ret = (ushort)(result >> 16) | result;

    // printf("-----------------%d---------------\n", ret);

    return ret;
}

inline uintptr_t next_row(uintptr_t buf, uint stride)
{
    return (uintptr_t)((uchar *)buf + stride);
}

__kernel void process_image_row_with_mask(
    __local ushort* dest_buf_u16,
    __local uchar* mask_buf,
    uint mask_stride,
    uint c32,
    uint x,
    uint w,
    uint h,
    ushort color16,
    uint dest_stride,
    __local uint* x_output
){

    // uint c32 = (uint)color16 + ((uint)color16 << 16);
    // printf("------color16:%u-----------(%lu\n", color16, c32);
    // uint x = 0;
    // printf("x=%d-----------------\n", color16);

    // 获取当前工作项的行索引
    ushort y = get_global_id(0);

    // printf("------------y=%d------------%d\n", y);

    // 如果当前行的索引超出了图像高度，则返回
    if (y >= h) return;

    __local uchar* mask = mask_buf;

    for(x = 0; x < w && ((uintptr_t)(mask) & 0x3); x++) {
        // printf("x=%d-----------------\n", x);
        dest_buf_u16[x] = color_16_16_mix(color16, dest_buf_u16[x], mask[x]);
    }

    for(x=0; x <= w - 4; x += 4) {
        __local uint* mask_uint = (__local uint*)mask;


        uintptr_t mask32 = mask_uint;
        // uint mask32 = (__local uint*)(&mask[x]);
        if(mask32 == 268435464)
        {

            if(1) {

        printf("x=%d-----mask32=%d------------\n", x, mask32);
                dest_buf_u16[x] = color16;
                __local uint* d32 = (__local uint*)(&dest_buf_u16[x + 1]);
                *d32 = c32;
                // dest_buf_u16[x + 1] = c32;
                // dest_buf_u16[x + 2] = c32;
                dest_buf_u16[x + 3] = color16;
        // printf("mask32=%d---------color16=%d------------\n", mask32, color16);

            }
            // else {
            //     __local uint * dest32 = (__local uint *)&dest_buf_u16[x];
            //     dest32[0] = c32;
            //     dest32[1] = c32;

            //     // dest_buf_u16[x] = c32;
            // }
        }
        else if(mask32)
        {
            dest_buf_u16[x + 0] = color_16_16_mix(color16, dest_buf_u16[x + 0], mask[x + 0]);
            dest_buf_u16[x + 1] = color_16_16_mix(color16, dest_buf_u16[x + 1], mask[x + 1]);
            dest_buf_u16[x + 2] = color_16_16_mix(color16, dest_buf_u16[x + 2], mask[x + 2]);
            dest_buf_u16[x + 3] = color_16_16_mix(color16, dest_buf_u16[x + 3], mask[x + 3]);
            // printf("mask32=%d----%d-----%d-----%d-------\n", mask[x + 0], mask[x + 1], mask[x + 2], mask[x + 3]);
        }
    }

    for(; x < w ; x++) {
        ushort color = color_16_16_mix(color16, dest_buf_u16[x], mask[x]);
        dest_buf_u16[x] = color;
    }

    // dest_buf_u16 = (__local ushort*)(next_row(dest_buf_u16, dest_stride));
    dest_buf_u16 = dest_buf_u16 + dest_stride; 
    mask_buf = mask_buf + mask_stride;
    x_output[0] = x;
    // printf("x_output=%d-------------------------\n", x_output[0]);
}

__kernel void process_image_row_with_mask_opa(
    __local ushort* dest_buf_u16,
    __local uchar* mask_buf,
    uint mask_stride,
    uchar opa,
    uint w,
    uint h,
    ushort color16,
    uint dest_stride,
    uint x
)
{
    // 获取当前工作项的行索引
    ushort y = get_global_id(0);

    // 如果当前行的索引超出了图像高度，则返回
    if (y >= h) return;

    __local uchar* mask = mask_buf;

    // uint x = 0;

    for(x = 0; x < w; x++) {
        dest_buf_u16[x] = color_16_16_mix(color16, dest_buf_u16[x], (mask[x] * opa) >> 8);
    }

    dest_buf_u16 = dest_buf_u16 + dest_stride;
    mask_buf = mask_buf + mask_stride;
}