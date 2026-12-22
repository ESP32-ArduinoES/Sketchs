#include "sd_card.h"
#include "SD_MMC.h"

static bool mounted = false;

bool sd_card_init(uint8_t clk_pin, uint8_t cmd_pin, uint8_t d0_pin,
                  uint8_t d1_pin, uint8_t d2_pin, uint8_t d3_pin)
{
    if (!SD_MMC.setPins(clk_pin, cmd_pin, d0_pin, d1_pin, d2_pin, d3_pin)) {
        Serial.println("SD_MMC pin change failed");
        return false;
    }

    mounted = SD_MMC.begin();

    if (!mounted) {
        Serial.println("Card Mount Failed");
        return false;
    }

    if (SD_MMC.cardType() == CARD_NONE) {
        mounted = false;
        Serial.println("No SD_MMC card attached");
        return false;
    }

    Serial.printf("SD card: %llu MB\n", sd_card_size_mb());
    return true;
}

bool sd_card_is_mounted()
{
    return mounted;
}

uint64_t sd_card_size_mb()
{
    return mounted ? SD_MMC.cardSize() / (1024ULL * 1024ULL) : 0;
}
