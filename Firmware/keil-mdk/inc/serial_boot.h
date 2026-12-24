#ifndef SERIAL_BOOT_H
#define SERIAL_BOOT_H

#include <stdint.h>
#include <stdbool.h>

#define SBOOT_SPI_STAGE_ADDR   0x3E0000UL   /* 64 KB staging slot (below 0x3FF000 SET1) */
#define SBOOT_MIN_BIN_SIZE     15360UL      /* 15 KB guard against wrong/empty binaries */
#define SBOOT_MAX_BIN_SIZE     65536UL      /* N32G031K8 64 KB internal Flash           */
#define SBOOT_MIN_BATT_MV      3400U        /* Refuse update below 3.40 V if unplugged  */
#define SBOOT_TIMEOUT_MS       60000UL      /* 60 s inactivity auto-reset               */
#define SBOOT_DEFAULT_BAUD     57600UL      /* High noise margin; change to 115200UL ok */

/* Enters blocking serial update mode; always exits via SYSRESETREQ or early battery abort */
void SerialBoot_Run(uint32_t baud);

#endif
