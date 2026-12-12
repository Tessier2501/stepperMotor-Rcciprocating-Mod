#include "bsp_st7789.h"
#include "app_platform.h"
#include "main.h"

#include <stddef.h>

#define BSP_LCD_PORT          GPIOA
#define BSP_LCD_BL_PIN        LCD_BLK_Pin
#define BSP_LCD_CS_PIN        LCD_CS_Pin
#define BSP_LCD_DC_PIN        LCD_DC_Pin
#define BSP_LCD_SCK_PIN       LCD_SCK_Pin
#define BSP_LCD_RESET_PIN     LCD_RESET_Pin
#define BSP_LCD_SDA_PIN       LCD_SDA_Pin

#define BSP_LCD_X_OFFSET      0U
#define BSP_LCD_Y_OFFSET      34U
#define BSP_SPI_TXE           (1UL << 1U)
#define BSP_SPI_BSY           (1UL << 7U)

static uint8_t s_pixel_buffer[128];

static void BspDisplay_Transmit(const uint8_t *data, uint16_t length)
{
    for (uint16_t i = 0U; i < length; i++)
    {
        while ((SPI1->SR & BSP_SPI_TXE) == 0U)
        {
        }
        SPI1->DR = data[i];
    }
}

static void BspDisplay_Sync(void)
{
    while ((SPI1->SR & BSP_SPI_TXE) == 0U)
    {
    }
    while ((SPI1->SR & BSP_SPI_BSY) != 0U)
    {
    }
}

__attribute__((noinline, noclone))
static void BspDisplay_CommandData(uint8_t command, const uint8_t *data,
                                   uint16_t length)
{
    BspDisplay_Sync();
    HAL_GPIO_WritePin(BSP_LCD_PORT, BSP_LCD_CS_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(BSP_LCD_PORT, BSP_LCD_DC_PIN, GPIO_PIN_RESET);
    BspDisplay_Transmit(&command, 1U);

    if (length > 0U)
    {
        BspDisplay_Sync();
        HAL_GPIO_WritePin(BSP_LCD_PORT, BSP_LCD_DC_PIN, GPIO_PIN_SET);
        BspDisplay_Transmit(data, length);
    }

    BspDisplay_Sync();
    HAL_GPIO_WritePin(BSP_LCD_PORT, BSP_LCD_CS_PIN, GPIO_PIN_SET);
}

__attribute__((noinline, noclone))
static void BspDisplay_SetWindow(uint16_t x, uint16_t y, uint16_t width,
                                 uint16_t height)
{
    uint16_t x0 = (uint16_t)(x + BSP_LCD_X_OFFSET);
    uint16_t y0 = (uint16_t)(y + BSP_LCD_Y_OFFSET);
    uint16_t x1 = (uint16_t)(x0 + width - 1U);
    uint16_t y1 = (uint16_t)(y0 + height - 1U);
    uint8_t column[] = {
        (uint8_t)(x0 >> 8U), (uint8_t)x0,
        (uint8_t)(x1 >> 8U), (uint8_t)x1
    };
    uint8_t row[] = {
        (uint8_t)(y0 >> 8U), (uint8_t)y0,
        (uint8_t)(y1 >> 8U), (uint8_t)y1
    };

    BspDisplay_CommandData(0x2AU, column, sizeof(column));
    BspDisplay_CommandData(0x2BU, row, sizeof(row));
    BspDisplay_CommandData(0x2CU, NULL, 0U);
}

static void BspDisplay_BeginPixels(void)
{
    BspDisplay_Sync();
    HAL_GPIO_WritePin(BSP_LCD_PORT, BSP_LCD_DC_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(BSP_LCD_PORT, BSP_LCD_CS_PIN, GPIO_PIN_RESET);
}

static void BspDisplay_EndPixels(void)
{
    BspDisplay_Sync();
    HAL_GPIO_WritePin(BSP_LCD_PORT, BSP_LCD_CS_PIN, GPIO_PIN_SET);
}

static void BspDisplay_FlushPixels(uint16_t count)
{
    if (count > 0U)
    {
        BspDisplay_Transmit(s_pixel_buffer, (uint16_t)(count * 2U));
    }
}

static void BspDisplay_Reset(void)
{
    HAL_GPIO_WritePin(BSP_LCD_PORT, BSP_LCD_RESET_PIN, GPIO_PIN_SET);
    HAL_Delay(5U);
    HAL_GPIO_WritePin(BSP_LCD_PORT, BSP_LCD_RESET_PIN, GPIO_PIN_RESET);
    HAL_Delay(20U);
    HAL_GPIO_WritePin(BSP_LCD_PORT, BSP_LCD_RESET_PIN, GPIO_PIN_SET);
    HAL_Delay(120U);
}

static void BspDisplay_SpiInit(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_SPI1_CLK_ENABLE();

    SPI1->CR1 = 0U;
    SPI1->CR1 = 0xC34CUL;
    SPI1->CR2 = 0U;
    (void)SPI1->DR;
    (void)SPI1->SR;
}

static void BspDisplay_InitSequence(void)
{
    static const uint8_t porch[] = {0x0C, 0x0C, 0x00, 0x33, 0x33};
    static const uint8_t power[] = {0xA4, 0xA1};
    static const uint8_t gamma_positive[] = {
        0x00, 0x19, 0x1A, 0x0A, 0x0F, 0x11, 0x3A,
        0x52, 0x45, 0x06, 0x10, 0x14, 0x13, 0x15
    };
    static const uint8_t gamma_negative[] = {
        0x00, 0x18, 0x1B, 0x09, 0x0D, 0x0F, 0x35,
        0x45, 0x3F, 0x05, 0x0E, 0x12, 0x12, 0x16
    };

    BspDisplay_CommandData(0x01U, NULL, 0U);
    HAL_Delay(120U);
    BspDisplay_CommandData(0x11U, NULL, 0U);
    HAL_Delay(120U);

    BspDisplay_CommandData(0x36U, (const uint8_t[]){0x60U}, 1U);
    BspDisplay_CommandData(0x3AU, (const uint8_t[]){0x55U}, 1U);
    BspDisplay_CommandData(0xB2U, porch, sizeof(porch));
    BspDisplay_CommandData(0xB7U, (const uint8_t[]){0x35U}, 1U);
    BspDisplay_CommandData(0xBBU, (const uint8_t[]){0x19U}, 1U);
    BspDisplay_CommandData(0xC0U, (const uint8_t[]){0x2CU}, 1U);
    BspDisplay_CommandData(0xC2U, (const uint8_t[]){0x01U}, 1U);
    BspDisplay_CommandData(0xC3U, (const uint8_t[]){0x12U}, 1U);
    BspDisplay_CommandData(0xC4U, (const uint8_t[]){0x20U}, 1U);
    BspDisplay_CommandData(0xC6U, (const uint8_t[]){0x0FU}, 1U);
    BspDisplay_CommandData(0xD0U, power, sizeof(power));
    BspDisplay_CommandData(0xE0U, gamma_positive, sizeof(gamma_positive));
    BspDisplay_CommandData(0xE1U, gamma_negative, sizeof(gamma_negative));
    BspDisplay_CommandData(0x21U, NULL, 0U);
    BspDisplay_CommandData(0x13U, NULL, 0U);
    BspDisplay_CommandData(0x29U, NULL, 0U);
    HAL_Delay(20U);
}

void PlatformDisplay_FillRect(int16_t x, int16_t y, uint16_t width,
                              uint16_t height, app_color_t color)
{
    uint16_t pixel = (uint16_t)color;
    int32_t x0 = x;
    int32_t y0 = y;
    int32_t x1 = x0 + (int32_t)width;
    int32_t y1 = y0 + (int32_t)height;
    uint16_t clipped_width;
    uint16_t clipped_height;
    uint16_t fill_count;
    uint32_t remaining;

    if (width == 0U || height == 0U)
    {
        return;
    }
    if (x0 < 0)
    {
        x0 = 0;
    }
    if (y0 < 0)
    {
        y0 = 0;
    }
    if (x1 > (int32_t)APP_DISPLAY_WIDTH)
    {
        x1 = (int32_t)APP_DISPLAY_WIDTH;
    }
    if (y1 > (int32_t)APP_DISPLAY_HEIGHT)
    {
        y1 = (int32_t)APP_DISPLAY_HEIGHT;
    }
    if (x1 <= x0 || y1 <= y0)
    {
        return;
    }

    clipped_width = (uint16_t)(x1 - x0);
    clipped_height = (uint16_t)(y1 - y0);
    BspDisplay_SetWindow((uint16_t)x0, (uint16_t)y0, clipped_width, clipped_height);

    remaining = (uint32_t)clipped_width * clipped_height;
    fill_count = (remaining > 64U) ? 64U : (uint16_t)remaining;
    for (uint16_t i = 0U; i < fill_count; i++)
    {
        s_pixel_buffer[i * 2U] = (uint8_t)(pixel >> 8U);
        s_pixel_buffer[i * 2U + 1U] = (uint8_t)pixel;
    }
    BspDisplay_BeginPixels();
    while (remaining > 0U)
    {
        uint16_t count = (remaining > 64U) ? 64U : (uint16_t)remaining;
        BspDisplay_FlushPixels(count);
        remaining -= count;
    }
    BspDisplay_EndPixels();
}

void PlatformDisplay_DrawBitmap(int16_t x, int16_t y, uint16_t width,
                                uint16_t height, const uint8_t *bits,
                                app_color_t foreground, app_color_t background)
{
    uint16_t row_bytes;
    uint16_t foreground_pixel = (uint16_t)foreground;
    uint16_t background_pixel = (uint16_t)background;
    int32_t x0 = x;
    int32_t y0 = y;
    int32_t x1 = x0 + (int32_t)width;
    int32_t y1 = y0 + (int32_t)height;
    uint16_t index = 0U;

    if (bits == NULL || width == 0U || height == 0U)
    {
        return;
    }
    if (x0 < 0)
    {
        x0 = 0;
    }
    if (y0 < 0)
    {
        y0 = 0;
    }
    if (x1 > (int32_t)APP_DISPLAY_WIDTH)
    {
        x1 = (int32_t)APP_DISPLAY_WIDTH;
    }
    if (y1 > (int32_t)APP_DISPLAY_HEIGHT)
    {
        y1 = (int32_t)APP_DISPLAY_HEIGHT;
    }
    if (x1 <= x0 || y1 <= y0)
    {
        return;
    }

    row_bytes = (uint16_t)((width + 7U) / 8U);
    BspDisplay_SetWindow((uint16_t)x0, (uint16_t)y0,
                         (uint16_t)(x1 - x0), (uint16_t)(y1 - y0));
    BspDisplay_BeginPixels();

    for (int32_t row = y0; row < y1; row++)
    {
        uint16_t source_row = (uint16_t)(row - y);
        for (int32_t column = x0; column < x1; column++)
        {
            uint16_t source_column = (uint16_t)(column - x);
            bool set = (bits[(uint32_t)source_row * row_bytes +
                             (source_column >> 3U)] &
                        (uint8_t)(1U << (source_column & 7U))) != 0U;
            uint16_t pixel = set ? foreground_pixel : background_pixel;

            s_pixel_buffer[index * 2U] = (uint8_t)(pixel >> 8U);
            s_pixel_buffer[index * 2U + 1U] = (uint8_t)pixel;
            index++;
            if (index == 64U)
            {
                BspDisplay_FlushPixels(index);
                index = 0U;
            }
        }
    }

    if (index > 0U)
    {
        BspDisplay_FlushPixels(index);
    }
    BspDisplay_EndPixels();
}


static uint16_t BspDisplay_Blend565(uint16_t foreground, uint16_t background,
                                    uint8_t alpha)
{
    uint32_t inverse = 3U - alpha;

    if (alpha == 0U)
    {
        return background;
    }
    if (alpha == 3U)
    {
        return foreground;
    }

    uint32_t red = ((((foreground >> 11U) & 0x1FU) * alpha +
                     ((background >> 11U) & 0x1FU) * inverse + 1U) / 3U);
    uint32_t green = ((((foreground >> 5U) & 0x3FU) * alpha +
                       ((background >> 5U) & 0x3FU) * inverse + 1U) / 3U);
    uint32_t blue = (((foreground & 0x1FU) * alpha +
                      (background & 0x1FU) * inverse + 1U) / 3U);
    return (uint16_t)((red << 11U) | (green << 5U) | blue);
}

void PlatformDisplay_DrawBitmap2(int16_t x, int16_t y, uint16_t width,
                                 uint16_t height, const uint8_t *bits,
                                 app_color_t foreground, app_color_t background)
{
    uint16_t row_bytes;
    uint16_t foreground_pixel = (uint16_t)foreground;
    uint16_t background_pixel = (uint16_t)background;
    int32_t x0 = x;
    int32_t y0 = y;
    int32_t x1 = x0 + (int32_t)width;
    int32_t y1 = y0 + (int32_t)height;
    uint16_t index = 0U;

    if (bits == NULL || width == 0U || height == 0U)
    {
        return;
    }
    if (x0 < 0)
    {
        x0 = 0;
    }
    if (y0 < 0)
    {
        y0 = 0;
    }
    if (x1 > (int32_t)APP_DISPLAY_WIDTH)
    {
        x1 = (int32_t)APP_DISPLAY_WIDTH;
    }
    if (y1 > (int32_t)APP_DISPLAY_HEIGHT)
    {
        y1 = (int32_t)APP_DISPLAY_HEIGHT;
    }
    if (x1 <= x0 || y1 <= y0)
    {
        return;
    }

    row_bytes = (uint16_t)(((uint32_t)width * 2U + 7U) / 8U);
    BspDisplay_SetWindow((uint16_t)x0, (uint16_t)y0,
                         (uint16_t)(x1 - x0), (uint16_t)(y1 - y0));
    BspDisplay_BeginPixels();

    for (int32_t row = y0; row < y1; row++)
    {
        uint16_t source_row = (uint16_t)(row - y);
        for (int32_t column = x0; column < x1; column++)
        {
            uint16_t source_column = (uint16_t)(column - x);
            uint8_t packed = bits[(uint32_t)source_row * row_bytes +
                                  (source_column >> 2U)];
            uint8_t shift = (uint8_t)(6U - ((source_column & 3U) * 2U));
            uint8_t alpha = (uint8_t)((packed >> shift) & 0x03U);
            uint16_t pixel = BspDisplay_Blend565(
                foreground_pixel, background_pixel, alpha);

            s_pixel_buffer[index * 2U] = (uint8_t)(pixel >> 8U);
            s_pixel_buffer[index * 2U + 1U] = (uint8_t)pixel;
            index++;
            if (index == 64U)
            {
                BspDisplay_FlushPixels(index);
                index = 0U;
            }
        }
    }

    if (index > 0U)
    {
        BspDisplay_FlushPixels(index);
    }
    BspDisplay_EndPixels();
}

void PlatformDisplay_Present(void)
{
}

bool BspDisplay_Init(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();
    HAL_GPIO_WritePin(BSP_LCD_PORT, BSP_LCD_BL_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(BSP_LCD_PORT, BSP_LCD_CS_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(BSP_LCD_PORT, BSP_LCD_DC_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(BSP_LCD_PORT, BSP_LCD_RESET_PIN, GPIO_PIN_SET);

    gpio.Pin = BSP_LCD_BL_PIN | BSP_LCD_CS_PIN | BSP_LCD_DC_PIN | BSP_LCD_RESET_PIN;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(BSP_LCD_PORT, &gpio);

    gpio.Pin = BSP_LCD_SCK_PIN | BSP_LCD_SDA_PIN;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(BSP_LCD_PORT, &gpio);

    BspDisplay_SpiInit();
    BspDisplay_Reset();
    BspDisplay_InitSequence();
    PlatformDisplay_FillRect(0, 0, APP_DISPLAY_WIDTH, APP_DISPLAY_HEIGHT,
                             APP_COLOR_BLACK);
    HAL_GPIO_WritePin(BSP_LCD_PORT, BSP_LCD_BL_PIN, GPIO_PIN_RESET);
    return true;
}
