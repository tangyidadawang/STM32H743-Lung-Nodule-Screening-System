/**
 * @file lv_port_disp_templ.c
 *
 */

 /*Copy this file as "lv_port_disp.c" and set this value to "1" to enable content*/
#if 1

/*********************
 *      INCLUDES
 *********************/
#include "lv_port_disp_template.h"
#include "../../lvgl.h"
#include <string.h>
/* 导入lcd驱动头文件 */
#include "./BSP/LCD/lcd.h"
#include "./BSP/LCD/ltdc.h"
#include "./SYSTEM/delay/delay.h"
#include "app_verify.h"

/*********************
 *      DEFINES
 *********************/
#define USE_SRAM        0       /* 使用外部sram为1，否则为0 */
#ifdef USE_SRAM
//#include "./MALLOC/malloc.h"
#endif

#define MY_DISP_HOR_RES (800)   /* 屏幕宽度 */
#define MY_DISP_VER_RES (480)   /* 屏幕高度 */
#define MY_DISP_BUF_LINES   (20)

/*
 * LTDC root fix for animation ghosting/tearing.
 *
 * The old port rendered small dirty rectangles and copied them into the same
 * framebuffer that LTDC was scanning. Semi-transparent widgets and animations
 * can leave trails in that mode. For LTDC panels we now use two full-screen
 * RGB565 framebuffers in SDRAM: LVGL draws a complete frame into the back
 * buffer, then the LTDC layer address is switched during vertical blanking.
 */
#define MY_DISP_MAX_FB_PIXELS       (1280U * 800U)
#define MY_DISP_LVGL_FRONT_FB_ADDR  ((uint32_t)LTDC_FRAME_BUF_ADDR)
#define MY_DISP_LVGL_BACK_FB_ADDR   ((uint32_t)(LTDC_FRAME_BUF_ADDR + (MY_DISP_MAX_FB_PIXELS * sizeof(lv_color_t))))
#define MY_DISP_VBLANK_TIMEOUT      (0x1FFFFFU)

/*
 * LVGL 显示移植层的本质：
 *
 * LVGL 自己不会知道你的 LCD 接在哪个总线、怎么写寄存器、怎么开窗、怎么写显存。
 * 本文件通过 lv_disp_drv_t 把“硬件显示能力”包装成 LVGL 能理解的接口。
 *
 * 数据流如下：
 *   LVGL 控件树/样式/动画
 *        -> LVGL 软件渲染到 draw_buf
 *        -> 调用 disp_flush(area, color_p)
 *        -> 本文件调用 BSP 的 lcd_color_fill()
 *        -> 像素最终写入 LCD GRAM 或 LTDC framebuffer
 *
 * 这里使用 RGB565，所以 lv_conf.h 中 LV_COLOR_DEPTH 必须保持 16，
 * 否则 color_p 的像素格式会和 lcd_color_fill() 期望的 uint16_t 颜色不匹配。
 */

/**********************
 *      TYPEDEFS
 **********************/

/**********************
 *  STATIC PROTOTYPES
 **********************/
/* 显示设备初始化函数 */
static void disp_init(void);

/* 显示设备刷新函数 */
static void disp_flush(lv_disp_drv_t * disp_drv, const lv_area_t * area, lv_color_t * color_p);
static void disp_clean_cache(const void *addr, uint32_t bytes);
static void disp_ltdc_present_frame(lv_color_t *color_p, uint32_t screen_bytes);
/* GPU 填充函数(使用GPU时，需要实现) */
//static void gpu_fill(lv_disp_drv_t * disp_drv, lv_color_t * dest_buf, lv_coord_t dest_width,
//        const lv_area_t * fill_area, lv_color_t color);

/**********************
 *  STATIC VARIABLES
 **********************/

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/
/**
 * @brief       LCD加速绘制函数
 * @param       (sx,sy),(ex,ey):填充矩形对角坐标,区域大小为:(ex - sx + 1) * (ey - sy + 1)
 * @param       color:要填充的颜色
 * @retval      无
 */
void lcd_draw_fast_rgb_color(int16_t sx, int16_t sy,int16_t ex, int16_t ey, uint16_t *color)
{
    uint16_t w = ex-sx+1;
    uint16_t h = ey-sy+1;

    /*
     * 这是一种更直接的写屏方式：
     * 先设置 LCD 的写入窗口，再连续写入 w*h 个 RGB565 像素。
     * 对 MCU 并口屏来说，这比逐点设置坐标快很多。
     */
    lcd_set_window(sx, sy, w, h);
    uint32_t draw_size = w * h;
    lcd_write_ram_prepare();

    for(uint32_t i = 0; i < draw_size; i++)
    {
        lcd_wr_data(color[i]);
    }
}

/**
 * @brief       初始化并注册显示设备
 * @param       无
 * @retval      无
 */
void lv_port_disp_init(void)
{
    /*-------------------------
     * 初始化显示设备
     * -----------------------*/
    disp_init();

    /*-----------------------------
     * 创建一个绘图缓冲区
     *----------------------------*/

    /**
     * LVGL 需要一个缓冲区用来绘制小部件
     * 随后，这个缓冲区的内容会通过显示设备的 `flush_cb`(显示设备刷新函数) 复制到显示设备上
     * 这个缓冲区的大小需要大于显示设备一行的大小
     *
     * 这里有3中缓冲配置:
     * 1. 单缓冲区:
     *      LVGL 会将显示设备的内容绘制到这里，并将他写入显示设备。
     *
     * 2. 双缓冲区:
     *      LVGL 会将显示设备的内容绘制到其中一个缓冲区，并将他写入显示设备。
     *      需要使用 DMA 将要显示在显示设备的内容写入缓冲区。
     *      当数据从第一个缓冲区发送时，它将使 LVGL 能够将屏幕的下一部分绘制到另一个缓冲区。
     *      这样使得渲染和刷新可以并行执行。
     *
     * 3. 全尺寸双缓冲区
     *      设置两个屏幕大小的全尺寸缓冲区，并且设置 disp_drv.full_refresh = 1。
     *      这样，LVGL将始终以 'flush_cb' 的形式提供整个渲染屏幕，您只需更改帧缓冲区的地址。
     */

    /* 单缓冲区示例) */
    static lv_disp_draw_buf_t draw_buf_dsc_1;
    uint8_t use_ltdc_full_refresh = 0U;
#if USE_SRAM
    static lv_color_t buf_1 = mymalloc(SRAMEX, MY_DISP_HOR_RES * MY_DISP_VER_RES);              /* 设置缓冲区的大小为屏幕的全尺寸大小 */
    lv_disp_draw_buf_init(&draw_buf_dsc_1, buf_1, NULL, MY_DISP_HOR_RES * MY_DISP_VER_RES);     /* 初始化显示缓冲区 */
#else
    /*
     * 当前工程使用 10 行绘图缓冲：800 * 10 * 2 字节 ≈ 16KB。
     * 优点：占用 RAM 小，适合直接放在内部 SRAM。
     * 缺点：整屏刷新要分多次 flush，动画多时 CPU 写屏压力较大。
     *
     * 后续优化方向：
     * - 双缓冲：渲染下一块和 DMA 传输上一块并行。
     * - 全屏双缓冲：适合 LTDC framebuffer，但会占用 800*480*2*2 ≈ 1.5MB。
     */
    static lv_color_t buf_1[MY_DISP_HOR_RES * MY_DISP_BUF_LINES];
    static lv_color_t buf_2[MY_DISP_HOR_RES * MY_DISP_BUF_LINES];                  /* 设置缓冲区的大小 */
    lv_disp_draw_buf_init(&draw_buf_dsc_1, buf_1, buf_2, MY_DISP_HOR_RES * MY_DISP_BUF_LINES); /* 初始化显示缓冲区 */
#endif

    /* 双缓冲区示例) */
//    static lv_disp_draw_buf_t draw_buf_dsc_2;
//    static lv_color_t buf_2_1[MY_DISP_HOR_RES * 10];                                            /* 设置缓冲区的大小为 10 行屏幕的大小 */
//    static lv_color_t buf_2_2[MY_DISP_HOR_RES * 10];                                            /* 设置另一个缓冲区的大小为 10 行屏幕的大小 */
//    lv_disp_draw_buf_init(&draw_buf_dsc_2, buf_2_1, buf_2_2, MY_DISP_HOR_RES * 10);             /* 初始化显示缓冲区 */

    /* 全尺寸双缓冲区示例) 并且在下面设置 disp_drv.full_refresh = 1 */
//    static lv_disp_draw_buf_t draw_buf_dsc_3;
//    static lv_color_t buf_3_1[MY_DISP_HOR_RES * MY_DISP_VER_RES];                               /* 设置一个全尺寸的缓冲区 */
//    static lv_color_t buf_3_2[MY_DISP_HOR_RES * MY_DISP_VER_RES];                               /* 设置另一个全尺寸的缓冲区 */
//    lv_disp_draw_buf_init(&draw_buf_dsc_3, buf_3_1, buf_3_2, MY_DISP_HOR_RES * MY_DISP_VER_RES);/* 初始化显示缓冲区 */

    /*-----------------------------------
     * 在 LVGL 中注册显示设备
     *----------------------------------*/

    static lv_disp_drv_t disp_drv;                  /* 显示设备的描述符 */
    lv_disp_drv_init(&disp_drv);                    /* 初始化为默认值 */

    /* 建立访问显示设备的函数  */

    /* 设置显示设备的分辨率
     * 这里为了适配正点原子的多款屏幕，采用了动态获取的方式，
     * 在实际项目中，通常所使用的屏幕大小是固定的，因此可以直接设置为屏幕的大小 */
#if !USE_SRAM
    if ((lcdltdc.pwidth != 0U) &&
        (((uint32_t)lcddev.width * (uint32_t)lcddev.height) <= MY_DISP_MAX_FB_PIXELS))
    {
        uint32_t screen_pixels = (uint32_t)lcddev.width * (uint32_t)lcddev.height;
        uint32_t screen_bytes = screen_pixels * (uint32_t)sizeof(lv_color_t);
        lv_color_t *front_buf = (lv_color_t *)MY_DISP_LVGL_FRONT_FB_ADDR;
        lv_color_t *back_buf = (lv_color_t *)MY_DISP_LVGL_BACK_FB_ADDR;

        memset(front_buf, 0, screen_bytes);
        memset(back_buf, 0, screen_bytes);
        disp_clean_cache(front_buf, screen_bytes);
        disp_clean_cache(back_buf, screen_bytes);

        /*
         * LTDC is already showing front_buf after ltdc_init(). Let LVGL render
         * the first frame into back_buf, then swap during vertical blanking.
         */
        lv_disp_draw_buf_init(&draw_buf_dsc_1, back_buf, front_buf, screen_pixels);
        use_ltdc_full_refresh = 1U;
    }
#endif

    disp_drv.hor_res = lcddev.width;
    disp_drv.ver_res = lcddev.height;

    /* 用来将缓冲区的内容复制到显示设备 */
    disp_drv.flush_cb = disp_flush;

    /* 设置显示缓冲区 */
    disp_drv.draw_buf = &draw_buf_dsc_1;
    if (use_ltdc_full_refresh != 0U)
    {
        disp_drv.full_refresh = 1U;
    }

    /* 全尺寸双缓冲区示例)*/
    //disp_drv.full_refresh = 1

    /* 如果您有GPU，请使用颜色填充内存阵列
     * 注意，你可以在 lv_conf.h 中使能 LVGL 内置支持的 GPUs
     * 但如果你有不同的 GPU，那么可以使用这个回调函数。 */
    //disp_drv.gpu_fill_cb = gpu_fill;

    /* 注册显示设备 */
    lv_disp_drv_register(&disp_drv);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

/**
 * @brief       初始化显示设备和必要的外围设备
 * @param       无
 * @retval      无
 */
static void disp_init(void)
{
    /*You code here*/
    lcd_init();         /* 初始化 LCD 控制器、FMC/LTDC、背光，并识别屏幕 ID */
    lcd_display_dir(1); /* 设置横屏；设置后 lcddev.width/height 会变成横屏分辨率 */

    /*
     * 早期模板会在这里快速刷红/绿/蓝做硬件验证。项目进入 GUI 阶段后，
     * 这段测试会造成上电闪屏，所以只保留一次黑屏清底，等待 LVGL 首帧覆盖。
     */
    lcd_clear(BLACK);

    app_verify_note_lcd_ready(lcddev.id, lcddev.width, lcddev.height);
}

/**
 * @brief       将内部缓冲区的内容刷新到显示屏上的特定区域
 *   @note      可以使用 DMA 或者任何硬件在后台加速执行这个操作
 *              但是，需要在刷新完成后调用函数 'lv_disp_flush_ready()'
 *
 * @param       disp_drv    : 显示设备
 *   @arg       area        : 要刷新的区域，包含了填充矩形的对角坐标
 *   @arg       color_p     : 颜色数组
 *
 * @retval      无
 */
static void disp_flush(lv_disp_drv_t * disp_drv, const lv_area_t * area, lv_color_t * color_p)
{
    /*
     * area 是 LVGL 判断出来的“脏区域”，只刷新变化的矩形，不必每次整屏刷新。
     * color_p 指向这块区域的连续像素数据，排列顺序是从左到右、从上到下。
     *
     * 这里是同步刷新：lcd_color_fill() 返回时认为 LCD 已经写完，所以立刻调用
     * lv_disp_flush_ready()。
     * 如果以后改成 DMA 异步传输，必须等 DMA 完成中断里再调用 lv_disp_flush_ready()，
     * 否则 LVGL 会提前复用 draw_buf，造成花屏。
     */
    /* LVGL 官方给出的一个打点刷新屏幕的例子，但这个效率是最低效的 */

//    int32_t x;
//    int32_t y;
//    for(y = area->y1; y <= area->y2; y++) {
//        for(x = area->x1; x <= area->x2; x++) {
//            /*Put a pixel to the display. For example:*/
//            /*put_px(x, y, *color_p)*/
//            color_p++;
//        }
//    }

//    /* 在指定区域内填充指定颜色块 */
    if (disp_drv->full_refresh != 0U && lcdltdc.pwidth != 0U)
    {
        uint32_t screen_bytes = (uint32_t)lcddev.width * (uint32_t)lcddev.height * (uint32_t)sizeof(lv_color_t);
        (void)area;
        disp_ltdc_present_frame(color_p, screen_bytes);
    }
    else
    {
        lcd_color_fill(area->x1, area->y1, area->x2, area->y2, (uint16_t *)color_p);
    }
//    lcd_draw_fast_rgb_color(area->x1,area->y1,area->x2,area->y2,(uint16_t*)color_p);

    /* 重要!!!
     * 通知图形库，已经刷新完毕了 */
    lv_disp_flush_ready(disp_drv);
}

static void disp_clean_cache(const void *addr, uint32_t bytes)
{
    uint32_t start;
    uint32_t end;

    if ((addr == NULL) || (bytes == 0U))
    {
        return;
    }

    start = ((uint32_t)addr) & ~31U;
    end = (((uint32_t)addr) + bytes + 31U) & ~31U;
    SCB_CleanDCache_by_Addr((uint32_t *)start, (int32_t)(end - start));
    __DSB();
}

static void disp_ltdc_present_frame(lv_color_t *color_p, uint32_t screen_bytes)
{
    uint32_t timeout = MY_DISP_VBLANK_TIMEOUT;

    if (color_p == NULL)
    {
        return;
    }

    disp_clean_cache(color_p, screen_bytes);
    (void)HAL_LTDC_SetAddress_NoReload(&g_ltdc_handle, (uint32_t)color_p, 0U);
    (void)HAL_LTDC_Reload(&g_ltdc_handle, LTDC_RELOAD_VERTICAL_BLANKING);

    while (((g_ltdc_handle.Instance->SRCR & LTDC_SRCR_VBR) != 0U) && (timeout > 0U))
    {
        timeout--;
    }
}

/* 可选: GPU 接口 */

/* 如果你的 MCU 有硬件加速器 (GPU) 那么你可以使用它来为内存填充颜色 */
/**
 * @brief       使用 GPU 进行颜色填充
 *   @note      如有 MCU 有硬件加速器 (GPU),那么可以用它来为内存进行颜色填充
 *
 * @param       disp_drv    : 显示设备
 *   @arg       dest_buf    : 目标缓冲区
 *   @arg       dest_width  : 目标缓冲区的宽度
 *   @arg       fill_area   : 填充的区域
 *   @arg       color       : 颜色数组
 *
 * @retval      无
 */
//static void gpu_fill(lv_disp_drv_t * disp_drv, lv_color_t * dest_buf, lv_coord_t dest_width,
//                    const lv_area_t * fill_area, lv_color_t color)
//{
//    /*It's an example code which should be done by your GPU*/
//    int32_t x, y;
//    dest_buf += dest_width * fill_area->y1; /*Go to the first line*/

//    for(y = fill_area->y1; y <= fill_area->y2; y++) {
//        for(x = fill_area->x1; x <= fill_area->x2; x++) {
//            dest_buf[x] = color;
//        }
//        dest_buf+=dest_width;    /*Go to the next line*/
//    }
//}


#else /*Enable this file at the top*/

/*This dummy typedef exists purely to silence -Wpedantic.*/
typedef int keep_pedantic_happy;
#endif
