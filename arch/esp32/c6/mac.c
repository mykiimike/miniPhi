/*
 * miniPhi - RTOS
 * Copyright (C) 2026  Michael VERGOZ
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software Foundation,
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

/**
 * @file mp_c6_mac.c
 * @brief Direct driver of the ESP32-C6 Wi-Fi MAC for miniPhi.
 * @defgroup mpArchESP32C6Mac MAC Wi-Fi ESP32-C6
 * @ingroup mpArchESP32
 * @{
 *
 * MMIO accesses are deliberately kept in source order. Registers,
 * delays, ROM calls and descriptors are specific to the C6.
 *
 * Hardware assumptions to confirm in mp.h and the linker script:
 * - RV32 ABI: 32-bit pointer and unsigned long;
 * - DMA SRAM in the 0x40800000 - 0x4086E000 range;
 * - ROM calls by address and the g_phyFuns table valid for this firmware;
 * - cache/memory coherence handled by the platform.
 *
 * This file is not a proof of correct silicon behaviour.
 */

#include <mp.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#if defined(SUPPORT_ESP32_RF) && defined(SUPPORT_COMMON_PHY)

#define MAC_POLL_LIMIT          100000UL
#define MAC_TX_REARM_DELAY_US   20000U
#define MAC_TX_PREFIX_BYTES    8UL
/* fill_tx_frame keeps the MPDU length in 12 bits. */
#define MAC_TX_MPDU_MAX     0xfffUL

/* 2.4 GHz band covered and the only channel width supported (20 MHz). */
#define MAC_WIFI_FREQ_MIN_HZ  2412000000UL
#define MAC_WIFI_FREQ_MAX_HZ  2484000000UL
#define MAC_WIFI_CHANNEL_WIDTH_HZ   20000000UL

/* hal_init: set bit 1, then bit 0 reads back while the block is in use. */
#define MAC_REG_BASE    0x600A4000UL
#define MAC_REG_CONTROL     (MAC_REG_BASE + 0xDDCUL)
#define MAC_CONTROL_ENABLE  (1UL << 1)
#define MAC_CONTROL_READY  (1UL << 0)

/* hal_mac_set_addr slot 0. Bit 16 is what that function sets in the high half. */
#define MAC_REG_ADDR_LOW   (MAC_REG_BASE + 0x5CUL)
#define MAC_REG_ADDR_HIGH   (MAC_REG_BASE + 0x60UL)
#define MAC_ADDR_VALID (1UL << 16)

/* hal_mac_rx_enable is bit 31. mac_rxbuf_init clears the low eight bits
 * of the word before the base, then hal_mac_rx_set_base stores the descriptor. */
#define MAC_REG_RX_CONTROL      (MAC_REG_BASE + 0x80UL)
#define MAC_RX_ENABLE   (1UL << 31)
#define MAC_REG_RX_GATE (MAC_REG_BASE + 0x7CUL)
#define MAC_REG_RX_DESCRIPTOR (MAC_REG_BASE + 0x84UL)

/* wDev_Rxbuf_Init programs 0x8a4 when its menu flag is set, allocates
 * four bytes past that, then subtracts four so the DMA size is 0x8a4.
 * The length is written twice, in bits 13:0 and in bits 27:14. Bit 31
 * is set. Bits 30 and 29 are cleared. deadbeef is stored at the start
 * of the buffer and at buffer+size. */
#define MAC_RX_ALLOC_BYTES   0x8a8UL
#define MAC_RX_BUFFER_BYTES  0x8a4UL
#define MAC_RX_POISON        0xdeadbeefUL
#define MAC_DESC_DMA_OWNER   (1UL << 31)
#define MAC_DESC_HAS_DATA    (1UL << 30)

/* --------------------- MAC state --------------------- */
static struct {
    mp_phy_t *phy;
    unsigned char addr[6];
    mp_bool_t bound;
    mp_bool_t up;
    mp_bool_t modem;
    mp_bool_t rx;
    mp_bool_t tx;
} s_mac;

/* Word 1 is the buffer. Word 2 is the next descriptor. rx_buffer_init
 * links the last back to the first: a terminated list is never filled. */
/* Two circular DMA descriptors: three 32-bit words each. */
static volatile unsigned long s_rx_descriptors[6];
/* JTAG can leave 0x600A4088 four bytes into a slot. Keep s_mac off
 * that tail so a repair store cannot land on the PHY pointer. */
static unsigned long s_rx_guard[4];
static unsigned long s_rx_buffers[2][MAC_RX_ALLOC_BYTES / 4UL];
/* 0x600A4088 is read-only. A JTAG CPU reset leaves it on a stale
 * SRAM address, and DMA will not leave that word until it is a
 * descriptor. */
static volatile unsigned long *s_rx_live;
static volatile unsigned long s_tx_descriptor[3];
static unsigned long s_tx_frame[(MAC_TX_PREFIX_BYTES + MAC_TX_MPDU_MAX + 3UL) / 4UL];

/* A radio that only overlaps the band is refused. tune, hold and a 20 MHz width have to be published. */
static int mac_phy_supported(mp_phy_t *phy) {
    if (phy == NULL || phy->kind != MP_PHY_RADIO)
        return 0;
    if (!phy->hold || !phy->tune)
        return 0;
    if (phy->hz_min > MAC_WIFI_FREQ_MIN_HZ || phy->hz_max < MAC_WIFI_FREQ_MAX_HZ)
        return 0;
    if (phy->width_min > MAC_WIFI_CHANNEL_WIDTH_HZ || phy->width_max < MAC_WIFI_CHANNEL_WIDTH_HZ)
        return 0;
    return 1;
}

/* phy_get_mac_addr byte order. mp_machine_serial prints these words the other way. */
static void mac_read_efuse_address(void) {
    unsigned long lo = c6_read(C6_EFUSE + 0x44UL);
    unsigned long hi = c6_read(C6_EFUSE + 0x48UL);

    s_mac.addr[0] = (unsigned char)((hi >> 8) & 0xffUL);
    s_mac.addr[1] = (unsigned char)(hi & 0xffUL);
    s_mac.addr[2] = (unsigned char)((lo >> 24) & 0xffUL);
    s_mac.addr[3] = (unsigned char)((lo >> 16) & 0xffUL);
    s_mac.addr[4] = (unsigned char)((lo >> 8) & 0xffUL);
    s_mac.addr[5] = (unsigned char)(lo & 0xffUL);
}

static void mac_program_station_address(void) {
    unsigned long lo;
    unsigned long hi;

    lo = (unsigned long)s_mac.addr[0]
        | ((unsigned long)s_mac.addr[1] << 8)
        | ((unsigned long)s_mac.addr[2] << 16)
        | ((unsigned long)s_mac.addr[3] << 24);
    hi = (unsigned long)s_mac.addr[4] | ((unsigned long)s_mac.addr[5] << 8);
    c6_write(MAC_REG_ADDR_LOW, lo);
    c6_write(MAC_REG_ADDR_HIGH, hi);
    c6_write(MAC_REG_ADDR_HIGH, hi | MAC_ADDR_VALID);
}

/* MODEM_SYSCON_MODEM_RST_CONF at 0x600A9810, RST_WIFIMAC bit 10.
 * A JTAG CPU reset leaves the Wi-Fi MAC running on the previous ring. */
static void mac_reset_block(void) {
    unsigned long word;

    word = c6_read(0x600A9810UL);
    c6_write(0x600A9810UL, word | (1UL << 10));
    c6_write(0x600A9810UL, word & ~(1UL << 10));
}

static mp_ret_t mac_enable_block(void) {
    unsigned long left = MAC_POLL_LIMIT;
    unsigned long word;

    mac_reset_block();
    word = c6_read(MAC_REG_CONTROL);
    c6_write(MAC_REG_CONTROL, word | MAC_CONTROL_ENABLE);
    while (left--) {
        if (c6_read(MAC_REG_CONTROL) & MAC_CONTROL_READY)
            return TRUE;
    }
    return FALSE;
}

/* mac_txrx_init. The hung-time store is overwritten by the 0xF0 write
 * below, so that call is not repeated. hal_init writes 0x600A4C4C first. */
static void mac_configure_txrx(void) {
    unsigned long word;

    c6_write(0x600A4C4CUL, 0xffffffffUL);
    c6_set(0x600A4C8CUL, 0x8080a000UL);
    c6_set(0x600A4C8CUL, 0x1000UL);
    c6_set(0x600A4C8CUL, 0x10000000UL);
    c6_clr(0x600A4C98UL, 8UL);
    c6_write(0x600A40F8UL, c6_read(0x600A40F8UL) & 0xffffUL);
    c6_write(0x600A40FCUL, c6_read(0x600A40FCUL) & 0xffffUL);
    c6_write(0x600A4100UL, c6_read(0x600A4100UL) & 0xffffUL);
    c6_write(0x600A4104UL, c6_read(0x600A4104UL) & 0xffffUL);
    c6_set(0x600A40F8UL, 0x01000000UL);
    c6_set(0x600A40FCUL, 0x01000000UL);
    c6_set(0x600A40F8UL, 0x04000000UL);
    c6_set(0x600A40FCUL, 0x04000000UL);
    c6_set(0x600A4C8CUL, 0x200UL);
    c6_set(0x600A4110UL, 1UL);
    c6_set(0x600A4110UL, 0x10UL);
    c6_set(0x600A4114UL, 0x80000000UL);
    c6_write(0x600A4114UL, (c6_read(0x600A4114UL) & 0xf00fffffUL) | 0x01b00000UL);
    c6_set(0x600A4C9CUL, 3UL);
    /* hal_he_set_mac_delay when the clock callback returns 0, then
     * hal_he_set_ack_rate(0). mac_txrx_init calls both before the
     * 0x600A4C14 stores. */
    word = c6_read(0x600A4C58UL);
    word = (word & 0xffe003ffUL) | 0x119c00UL;
    word = (word & ~0x3ffUL) | 327UL;
    word = (word & 0x801fffffUL) | 0x0bc00000UL;
    c6_write(0x600A4C58UL, word);
    word = c6_read(0x600A4C54UL);
    word = (word & 0x801fffffUL) | 0x29e00000UL;
    word = (word & 0xffe003ffUL) | 0x94000UL;
    c6_write(0x600A4C54UL, word);
    c6_write(0x600A4440UL, 0x90a0bUL);
    c6_write(0x600A444CUL, 0x90a0bUL);
    c6_write(0x600A4444UL, 0x50100UL);
    c6_write(0x600A4450UL, 0x50100UL);
    c6_set(0x600A4C14UL, 0x80000000UL);
    c6_set(0x600A4C14UL, 0x40000000UL);
    c6_write(0x600A4C18UL, (c6_read(0x600A4C18UL) & 0xfffff000UL) | 0xf0UL);
    c6_write(0x600A4C1CUL, (c6_read(0x600A4C1CUL) & 0xfffff000UL) | 0xf0UL);
    c6_write(0x600A4CA4UL, (c6_read(0x600A4CA4UL) & ~0xf0UL) | 0x40UL);
    c6_set(0x600A4C60UL, 0x7fff0000UL);
    c6_set(0x600A4C60UL, 0x80000000UL);
    c6_set(0x600A4308UL, 2UL);
    c6_clr(MAC_REG_RX_CONTROL, MAC_RX_ENABLE);
}

/* hal_init walks four slots at 0x600A40D8, then hal_mac_rx_set_policy(i, 0, 0, 0).
 * (0x18029036 + i) << 2 is that slot. Slot 3 returns at once. */
static void mac_configure_rx_policy(unsigned int i) {
    unsigned long slot = 0x600A40D8UL + (unsigned long)i * 4UL;
    unsigned long link = 0x600A4004UL + ((unsigned long)i << 3);
    unsigned long word;

    c6_set(slot, 0x280UL);
    c6_clr(slot, 0x400UL);
    c6_set(slot, 5UL);
    c6_write(slot, c6_read(slot) & 0xffffdfbfUL);
    if (i > 2)
        return;
    c6_write(slot, c6_read(slot) & ~0x411UL);
    if (i == 1)
        c6_set(0x600A400CUL, 0x40000000UL);
    else
        c6_write(link, c6_read(link) & 0xbfffffffUL);
    c6_write(slot, c6_read(slot) & ~0x40UL);
    word = c6_read(link);
    c6_write(link, (word << 1) >> 1);
    c6_clr(0x600A4060UL + ((unsigned long)i << 3), 0x10000UL);
}

/* hal_sniffer_enable. Bit 17 of the last policy slot, and the frame-type
 * mask below it clear. Without that a data frame from another station
 * never reaches the descriptor. */
static void mac_enable_promiscuous_rx(void) {
    unsigned long word;

    word = c6_read(0x600A40E4UL);
    word |= 1UL << 17;
    word &= ~0x38fUL;
    c6_write(0x600A40E4UL, word);
    /* wdev_set_promis also calls hal_sniffer_set_promis_misc_pkt(1, 0).
     * That path keeps bits 0x7fe00 of 0x600A40F4 and stores 0x58600.
     * The idle value 0x78600 still lets data frames through and drops
     * management frames before the descriptor completes. */
    word = c6_read(0x600A40F4UL);
    word = (word & 0xfff801ffUL) | 0x58600UL;
    c6_write(0x600A40F4UL, word);
}

/* mac_last_rxbuf_init. Fixed table, then two words it updates in place. */
static void mac_configure_last_rx_buffer(void) {
    c6_write(0x600A4120UL, 0x23006UL);
    c6_write(0x600A413CUL, 1544UL);
    c6_write(0x600A4158UL, 0xffffUL);
    c6_write(0x600A4124UL, 0x23006UL);
    c6_write(0x600A4140UL, 0x808UL);
    c6_write(0x600A415CUL, 0xffffUL);
    c6_write(0x600A4128UL, 0x23006UL);
    c6_write(0x600A4144UL, 0x8e88UL);
    c6_write(0x600A4160UL, 0xffffUL);
    c6_write(0x600A412CUL, 0x2301cUL);
    c6_write(0x600A4148UL, 0x44004300UL);
    c6_write(0x600A4164UL, 0xffffffffUL);
    c6_write(0x600A4130UL, 0x2301cUL);
    c6_write(0x600A414CUL, 0x43004400UL);
    c6_write(0x600A4168UL, 0xffffffffUL);
    c6_write(0x600A4134UL, 0x23011UL);
    c6_write(0x600A4150UL, 1UL);
    c6_write(0x600A416CUL, 255UL);
    c6_set(0x600A411CUL, 0x3f00UL);
    c6_set(0x600A411CUL, 0x7eUL);
    c6_set(0x600A4098UL, 0x80000000UL);
}

/* hal_crypto_init. Reset leaves 0x600A4810 at 0x3fffc0, which strips
 * the last four DMA bytes of an otherwise good MPDU. */
static void mac_crypto_init(void) {
    c6_write(0x600A4800UL, 0x30000UL);
    c6_write(0x600A4804UL, 0x30000UL);
    c6_write(0x600A4808UL, 0);
    c6_write(0x600A480CUL, 0);
    c6_write(0x600A4810UL, 0);
}

/* hal_attenna_init. Walks the TX queue control words from 0x600A54BC
 * down to 0x600A511C, then 0x600A42CC. */
static void mac_antenna_init(void) {
    unsigned long addr;
    unsigned long word;

    for (addr = 0x600A54BCUL; addr != 0x600A511CUL; addr -= 116UL) {
        word = c6_read(addr);
        c6_write(addr, word & ~7UL);
    }
    for (addr = 0x600A54BCUL; addr != 0x600A511CUL; addr -= 116UL) {
        word = c6_read(addr);
        c6_write(addr, word & ~8UL);
        word = c6_read(addr);
        c6_write(addr, word | 0x20UL);
        word = c6_read(addr);
        c6_write(addr, word & ~0x10UL);
    }
    word = c6_read(0x600A42CCUL);
    c6_write(0x600A42CCUL, word & ~7UL);
    word = c6_read(0x600A42CCUL);
    c6_write(0x600A42CCUL, word | 0x20UL);
}

/* hal_he_init and the MMIO helpers it calls. The blob runs this after
 * mac_rxbuf_init and before mac_last_rxbuf_init. Offset 84 of a filled
 * buffer is the 14-bit length pp.s subtracts four from; without this
 * init that field stays four short of the on-air MPDU. */
static void mac_he_init(void) {
    unsigned long addr;
    unsigned long word;

    word = c6_read(0x600A4C80UL);
    c6_write(0x600A4C80UL, word & 0x7fffffffUL);
    word = c6_read(0x600A4C80UL);
    c6_write(0x600A4C80UL, word & 0xbfffffffUL);
    /* hal_init_bf, MMIO before the osi callback. */
    word = c6_read(0x600A4C78UL);
    c6_write(0x600A4C78UL, word & 0xffdfffffUL);
    word = c6_read(0x600A4C78UL);
    c6_write(0x600A4C78UL, word & 0xff7fffffUL);
    word = c6_read(0x600A4C78UL);
    c6_write(0x600A4C78UL, word | 0x80000UL);
    word = c6_read(0x600A4C78UL);
    c6_write(0x600A4C78UL, (word & 0xffff00ffUL) | 0x7100UL);
    word = c6_read(0x600A4C78UL);
    c6_write(0x600A4C78UL, (word & ~0xffUL) | 0x20UL);
    word = c6_read(0x600A4C78UL);
    c6_write(0x600A4C78UL, (word & 0xfff8ffffUL) | 0x50000UL);
    c6_set(0x600A4474UL, 0x80000000UL);
    word = c6_read(0x600A4470UL);
    c6_write(0x600A4470UL, (word & 0xff000fffUL) | 0x801000UL);
    word = c6_read(0x600A410CUL);
    c6_write(0x600A410CUL, (word & 0xfff3ffffUL) | 0x80000UL);
    word = c6_read(0x600A4048UL);
    c6_write(0x600A4048UL, (word & ~0xfcUL) | 0xf0UL);
    c6_clr(0x600A4C2CUL, 0x1000UL);
    /* hal_init_tb_tx */
    c6_clr(0x600A4DF8UL, 0x8000UL);
    c6_clr(0x600A4DF8UL, 0x4000UL);
    /* hal_he_set_ersu(0) */
    c6_set(0x600A4C7CUL, 1024UL);
    /* hal_set_tx_min_pwr(-11): bits 9:4 of 0x600A4400. */
    word = c6_read(0x600A4400UL);
    c6_write(0x600A4400UL, (word & ~0x3f0UL) | 0x350UL);
    word = c6_read(0x600A4C80UL);
    c6_write(0x600A4C80UL, (word & 0xfffff007UL) | 0xbe0UL);
    for (addr = 0x600A55F0UL; addr != 0x600A57D0UL; addr += 4UL)
        c6_write(addr, 0);
    c6_clr(0x600A4D60UL, 0x40000000UL);
    c6_clr(0x600A4D50UL, 0x40000000UL);
    c6_clr(0x600A4D40UL, 0x40000000UL);
    c6_clr(0x600A4D30UL, 0x40000000UL);
    c6_set(0x600A4C98UL, 4UL);
    c6_set(0x600A4CBCUL, 0x80000000UL);
    c6_set(0x600A4C88UL, 2UL);
    c6_set(0x600A4C88UL, 1UL);
    word = c6_read(0x600A42D4UL);
    c6_write(0x600A42D4UL, (word & 0x3fffffffUL) | 0x40000000UL);
    /* hal_he_set_bcast_ru: a0 is still 2045, a1 and a2 are 0. */
    c6_set(0x600A4038UL, 0x400000UL);
    word = c6_read(0x600A4038UL);
    c6_write(0x600A4038UL, (word & 0xffc007ffUL) | ((2045UL << 11) & 0x3ff800UL));
    c6_set(0x600A403CUL, 0x800UL);
    word = c6_read(0x600A403CUL);
    c6_write(0x600A403CUL, word & ~0x7ffUL);
    c6_set(0x600A403CUL, 0x800000UL);
    word = c6_read(0x600A403CUL);
    c6_write(0x600A403CUL, word & 0xff800fffUL);
    /* hal_he_set_uora_parameter, first byte 43. */
    word = c6_read(0x600A4C84UL);
    c6_write(0x600A4C84UL, (word & 0x01ffffffUL) | (7UL << 25));
    word = c6_read(0x600A4C84UL);
    c6_write(0x600A4C84UL, (word & 0xfe03ffffUL) | (31UL << 18));
    c6_set(0x600A4400UL, 0x20000UL);
    c6_clr(0x600A4020UL, 0x100UL);
    c6_clr(0x600A4020UL, 0x20000UL);
    /* hal_he_set_co_hosted_bss(0, 0) */
    c6_clr(0x600A4020UL, 0x20000UL);
    c6_set(0x600A4020UL, 0x1fe00UL);
}

/* hal_mac_disable_low_rate stores, after phy_disable_low_rate. The
 * four rate words match mac_txrx_init. Hung time 17 is
 * hal_he_set_bbrxhung_time(0). */
static void mac_disable_low_rate(void) {
    unsigned long word;

    c6_write(0x600A444CUL, 0x90a0bUL);
    c6_write(0x600A4450UL, 0x50100UL);
    c6_write(0x600A4440UL, 0x90a0bUL);
    c6_write(0x600A4444UL, 0x50100UL);
    word = c6_read(0x600A4C1CUL);
    c6_write(0x600A4C1CUL, (word & 0xfffff000UL) | 17UL);
}

/* hal_enable_mac clears bits 7:4 of 0x600A4C00, then stores the same
 * constant hal_init leaves in 0x600A4C40. hal_coex_pti_init sets bit 5
 * of 0x600A4DD8. Neither runs from mac_txrx_init. */
static void mac_enable_core(void) {
    unsigned long word;

    word = c6_read(0x600A4C00UL);
    c6_write(0x600A4C00UL, word & ~0xf0UL);
    /* 0x19a849e0 is the word hal_init stores. Bit 2 is
     * hal_sniffer_rx_set_promis(0, 1): without it the RX-done
     * event never latches and do_rx_poll sees a zero C48. */
    c6_write(0x600A4C40UL, 0x19a849e4UL);
    c6_set(0x600A4DD8UL, 0x20UL);
}

/* Start the TSF the beacon stamp reads. Stores come from
 * hal_enable_tsf_timer(0), hal_mac_tsf_reset(0) and hal_enable_sta_tsf.
 * wDev_reset_bcnSendTick only clears a software tick, so it is omitted. */
static void mac_enable_tsf(void) {
    unsigned long word;

    c6_set(0x600AD0B4UL, 0x80UL);
    c6_set(0x600AD0A8UL, 0x80UL);
    c6_set(0x600AD074UL, 0x80000000UL);
    word = c6_read(0x600AD058UL);
    c6_write(0x600AD058UL, (word << 2) >> 2);
    c6_write(0x600AD018UL, 0);
    c6_write(0x600AD01CUL, 0);
    c6_set(0x600AD014UL, 32UL);
    c6_set(0x600AD058UL, 0xc0000000UL);
    c6_set(0x600AD050UL, 0x88000000UL);
    word = c6_read(0x600AD050UL);
    c6_write(0x600AD050UL, (word & 0xff87ffffUL) | 0x00800000UL);
}

/* hal_get_tsf_time(1): latch bit 1 of 0x600AD014, then 0x600AD020/24. */
static void mac_stamp_tsf(unsigned char *body, unsigned long length) {
    unsigned long latch;
    unsigned long lo;
    unsigned long hi;
    unsigned int i;
    unsigned int type;

    if (length < 32UL)
        return;
    type = body[0] & 0xfcU;
    if (type != 0x80U && type != 0x50U)
        return;
    latch = c6_read(0x600AD014UL);
    c6_write(0x600AD014UL, latch | 2UL);
    lo = c6_read(0x600AD020UL);
    hi = c6_read(0x600AD024UL);
    c6_write(0x600AD014UL, c6_read(0x600AD014UL) & ~2UL);
    for (i = 0; i < 4U; i++) {
        body[24U + i] = (unsigned char)(lo >> (8U * i));
        body[28U + i] = (unsigned char)(hi >> (8U * i));
    }
}

/* set_tx_rate for 1 Mbps, 20 MHz: rate bits of 0x600A5488, bit 7 of
 * 0x600A5494, bits 26:25 and 27 of the PLCP word. WifiTxStart_org
 * leaves the 40 MHz and short-GI arguments at 0. */
static void mac_set_tx_rate_1m(void) {
    unsigned long word;

    word = c6_read(0x600A5488UL);
    word = (word & ~0x1f000UL);
    c6_write(0x600A5488UL, word);
    word = c6_read(0x600A5488UL);
    c6_write(0x600A5488UL, word & 0xf9ffffffUL);
    word = c6_read(0x600A5494UL);
    c6_write(0x600A5494UL, word & ~0x80UL);
    word = c6_read(0x600A5488UL);
    c6_write(0x600A5488UL, word & 0xf7ffffffUL);
}

/* The stores hal_init does after mac_last_rxbuf_init that touch this block.
 * Bit 15 of the RX control is hal_mac_set_rxbuf_reload_use_hw_beacon_enable. */
static void mac_complete_rx_setup(void) {
    unsigned long word;

    c6_set(0x600A4C8CUL, 0x10000000UL);
    word = (c6_read(0x600A4098UL) & ~0xffUL) | 1UL;
    c6_write(0x600A4098UL, word);
    word = (c6_read(0x600A4098UL) & 0xffff00ffUL) | 0x100UL;
    c6_write(0x600A4098UL, word);
    c6_set(MAC_REG_RX_CONTROL, 0x8000UL);
}

/* wDev_Rxbuf_Init / wDev_AppendRxBlocks: owner, buffer size in bits 13:0,
 * and the same size copied into bits 27:14. DMA later overwrites bits
 * 27:14 with the received length. Leaving that field 0 capped the write
 * near 132 bytes, so a 42-byte MPDU completed and a 44-byte one did not. */
static unsigned long mac_rx_descriptor_control(void) {
    unsigned long size = MAC_RX_BUFFER_BYTES & 0x3fffUL;

    return MAC_DESC_DMA_OWNER | size | (size << 14);
}

static void mac_rx_poison(unsigned long *buf) {
    unsigned char *bytes = (unsigned char *)buf;

    *(unsigned long *)bytes = MAC_RX_POISON;
    *(unsigned long *)(bytes + MAC_RX_BUFFER_BYTES) = MAC_RX_POISON;
}

extern void mp_arch_rf_delay_us(unsigned int us);

static unsigned long mac_rx_next_addr(void) {
    unsigned long next;

    next = c6_read(0x600A4088UL) & 0xfffffUL;
    if (next == 0)
        return 0;
    return (c6_read(0x600A4C70UL) & 0xfff00000UL) | next;
}

static int mac_rx_on_ring(unsigned long live) {
    return live == (unsigned long)s_rx_descriptors
        || live == (unsigned long)&s_rx_descriptors[3];
}

static int mac_range_overlaps(unsigned long start, unsigned long bytes,
    unsigned long other, unsigned long other_bytes) {
    unsigned long end = start + bytes;
    unsigned long other_end = other + other_bytes;

    return start < other_end && other < end;
}

/* A repair writes twelve bytes. Refuse that store when those bytes
 * sit on this driver's own ring, TX slot or MAC state. A stale next
 * pointer can land inside an RX buffer; that slot still has to become
 * a descriptor or DMA never reaches the ring. */
static int mac_rx_repair_safe(unsigned long live) {
    if (live & 3UL)
        return 0;
    if (mac_range_overlaps(live, 12UL, (unsigned long)s_rx_descriptors,
            sizeof(s_rx_descriptors)))
        return 0;
    if (mac_range_overlaps(live, 12UL, (unsigned long)s_tx_descriptor,
            sizeof(s_tx_descriptor)))
        return 0;
    if (mac_range_overlaps(live, 12UL, (unsigned long)s_tx_frame,
            sizeof(s_tx_frame)))
        return 0;
    if (mac_range_overlaps(live, 12UL, (unsigned long)&s_mac, sizeof(s_mac)))
        return 0;
    if (mac_range_overlaps(live, 12UL, (unsigned long)s_rx_guard,
            sizeof(s_rx_guard)))
        return 0;
    return 1;
}

/* Meet the live next pointer. Reconstruct the SRAM address the same
 * way hal_mac_rx_get_last_dscr does: high bits from 0x600A4C70, low
 * 20 from 0x600A4088. */
static void mac_repair_active_rx_descriptor(void) {
    unsigned long live;

    live = mac_rx_next_addr();
    if (live == 0) {
        s_rx_live = NULL;
        return;
    }
    /* Presumed SRAM range; still lacks validation against the official
     * memory map before allowing DMA on this pointer. */
    if (live < 0x40800000UL || live > (0x4086E000UL - 12UL)) {
        s_rx_live = NULL;
        return;
    }
    /* A JTAG CPU reset leaves 0x600A4088 on the ring this driver already
     * programmed. Rewriting that descriptor's next pointer would close
     * the slot on itself and drop the second buffer. */
    if (mac_rx_on_ring(live)) {
        s_rx_live = (volatile unsigned long *)(uintptr_t)live;
        return;
    }
    if (!mac_rx_repair_safe(live)) {
        s_rx_live = s_rx_descriptors;
        return;
    }
    /* Hardware is still walking the previous run's slot. Point that
     * slot at this ring so the next frame can complete there. */
    s_rx_live = (volatile unsigned long *)(uintptr_t)live;
    s_rx_live[0] = mac_rx_descriptor_control();
    s_rx_live[1] = (unsigned long)s_rx_buffers[0];
    s_rx_live[2] = (unsigned long)s_rx_descriptors;
}

/* 0x600A4088 is read-only. Drop RX, rewrite the base, then reload so
 * the next pointer leaves a stale or mid-slot SRAM address. A JTAG
 * reset can leave 4088 off the ring even after one reload. */
static void mac_rx_attach_ring(void) {
    unsigned long word;
    unsigned long left;
    unsigned int attempt;

    for (attempt = 0; attempt < 8U; attempt++) {
        c6_write(MAC_REG_RX_CONTROL, 0);
        word = c6_read(MAC_REG_RX_GATE);
        c6_write(MAC_REG_RX_GATE, word & ~0xffUL);
        c6_write(MAC_REG_RX_DESCRIPTOR, (unsigned long)s_rx_descriptors);
        c6_set(MAC_REG_RX_CONTROL, 1UL);
        left = MAC_POLL_LIMIT;
        while (left--) {
            if ((c6_read(MAC_REG_RX_CONTROL) & 1UL) == 0)
                break;
        }
        if (mac_rx_on_ring(mac_rx_next_addr())) {
            s_rx_live = (volatile unsigned long *)(uintptr_t)mac_rx_next_addr();
            return;
        }
        mp_arch_rf_delay_us(50U);
    }
}

/* Queue 0, rate byte 0. hal_mac_txq_enable ORs bits 31 and 30 of the
 * same word mac_tx_set_plcp0 stored. hal_mac_txq_disable shifts them off. */
#define MAC_REG_TX_PLCP0  0x600A4D6CUL
#define MAC_REG_TX_PLCP1  0x600A5488UL
#define MAC_REG_TX_LENGTH    0x600A54BCUL
#define MAC_REG_TX_POWER    0x600A54ACUL
#define MAC_REG_TX_GATE   0x600A4D64UL
#define MAC_REG_TX_EDCA   0x600A4D68UL
#define MAC_REG_TX_PROTECTION   0x600A4D60UL
#define MAC_TX_START_BITS   0xC0000000UL
/* RF/ROM dependencies provided by the miniPhi platform. */
extern unsigned long phy_get_max_pwr(unsigned long rate, signed char *out);
extern void phy_enable_cca_new(void);
extern int phy_get_pwr_index(unsigned int rate);
extern void wifi_set_tx_gain(unsigned int channel, unsigned int log);
extern unsigned char *g_phyFuns;
extern void mp_arch_rf_delay_us(unsigned int us);

/* phy_force_pwr_index, the ROM entry set_rate_power_index tails into. */
static void mac_force_power_index(int on, unsigned int index) {
    void (*fn)(int, unsigned int);

    fn = (void (*)(int, unsigned int))0x400013E0UL;
    fn(on, index);
}

/* pa_reg_opt(rate, 1, 40): two writes through g_phyFuns+96. */
static void mac_optimize_power_amplifier(void) {
    unsigned long (*fn)(unsigned long, unsigned long, unsigned long,
        unsigned long, unsigned long, unsigned long);

    if (!g_phyFuns)
        return;
    fn = *(unsigned long (**)(unsigned long, unsigned long, unsigned long,
        unsigned long, unsigned long, unsigned long))(g_phyFuns + 96);
    if (!fn)
        return;
    (void)fn(97UL, 0UL, 7UL, 5UL, 5UL, 0xfeUL);
    (void)fn(97UL, 0UL, 10UL, 5UL, 0UL, 40UL);
}

/* One TX DMA descriptor; memory retained between calls. */
static unsigned long s_tx_power;
static unsigned long s_tx_hz;
static mp_bool_t s_tx_ready;

/* The filled descriptor is the first whose control word left the fill
 * value. Live is checked first: a JTAG reset can leave the hardware on
 * a stale SRAM descriptor that repair pointed at our buffer. */
static void mac_rx_sync_live(void) {
    unsigned long live = mac_rx_next_addr();

    if (mac_rx_on_ring(live))
        s_rx_live = (volatile unsigned long *)(uintptr_t)live;
}

static volatile unsigned long *mac_rx_filled(void) {
    mac_rx_sync_live();
    if (s_rx_live && (s_rx_live[0] & MAC_DESC_HAS_DATA) && s_rx_live[1])
        return s_rx_live;
    if (s_rx_descriptors[0] & MAC_DESC_HAS_DATA)
        return s_rx_descriptors;
    if (s_rx_descriptors[3] & MAC_DESC_HAS_DATA)
        return &s_rx_descriptors[3];
    return NULL;
}

/* wDev_AppendRxBlocks, when the next pointer is zero: reload, then
 * hal_mac_rx_set_base of the last descriptor's next if that next is
 * still linked. The circular ring stays linked, so a stopped DMA is
 * pointed back at the ring. */
static void mac_rx_reload_if_stopped(void) {
    unsigned long next;
    unsigned long last;
    unsigned long word;
    unsigned long left;
    volatile unsigned long *tail;

    next = c6_read(0x600A4088UL);
    if (next != 0)
        return;
    word = c6_read(MAC_REG_RX_CONTROL);
    c6_write(MAC_REG_RX_CONTROL, word | 1UL);
    left = MAC_POLL_LIMIT;
    while (left--) {
        if ((c6_read(MAC_REG_RX_CONTROL) & 1UL) == 0)
            break;
    }
    if (c6_read(0x600A4088UL) != 0)
        return;
    last = c6_read(0x600A408CUL);
    last = (c6_read(0x600A4C70UL) & 0xfff00000UL) | ((last << 12) >> 12);
    if (last >= 0x40800000UL && last <= (0x4086E000UL - 12UL)) {
        tail = (volatile unsigned long *)(uintptr_t)last;
        if (tail[2] != 0) {
            c6_write(MAC_REG_RX_DESCRIPTOR, tail[2]);
            return;
        }
    }
    c6_write(MAC_REG_RX_DESCRIPTOR, (unsigned long)s_rx_descriptors);
}

/* fill_tx_frame first fragment: owner+valid, bit 12, DMA length = MPDU+8
 * in bits 27:14. The extra 8 bytes are the prefix that function writes
 * at the start of the buffer. */
static unsigned long mac_tx_descriptor_control(unsigned long mpdu_length) {
    return (1UL << 31) | (1UL << 30) | (1UL << 12) | ((mpdu_length + MAC_TX_PREFIX_BYTES) << 14);
}

static void mac_disable_tx(void) {
    unsigned long word;

    if (s_mac.tx != YES)
        return;
    word = c6_read(MAC_REG_TX_PLCP0);
    c6_write(MAC_REG_TX_PLCP0, (word << 2) >> 2);
    s_mac.tx = NO;
}

static void mac_disable_rx(void) {
    unsigned long word;

    if (s_mac.rx != YES)
        return;
    word = c6_read(MAC_REG_RX_CONTROL);
    c6_write(MAC_REG_RX_CONTROL, (word << 1) >> 1);
    s_mac.rx = NO;
}

static void mac_release_resources(void) {
    if (s_mac.modem == YES)
        mp_arch_modem_put(MP_ARCH_MODEM_WIFI);
    s_mac.modem = NO;
}

/* 2412 MHz is channel 1, then 5 MHz steps; 2484 MHz is channel 14. */
static unsigned int mac_wifi_channel(unsigned long hz) {
    if (hz == 2484000000UL)
        return 14;
    if (hz < 2412000000UL || hz > 2472000000UL || (hz - 2412000000UL) % 5000000UL)
        return 0;
    return (unsigned int)((hz - 2407000000UL) / 5000000UL);
}

/* ----------------------- Public API ------------------------ */
#ifdef SUPPORT_COMMON_FRAME
static mp_ret_t mac_frame_up(mp_net_frame_t *frame, const void *owner);
static void mac_frame_down(mp_net_frame_t *frame);
static mp_ret_t mac_frame_rx(mp_net_frame_t *frame);
static const unsigned char *mac_frame_addr(mp_net_frame_t *frame);
static mp_ret_t mac_frame_tx(mp_net_frame_t *frame, const unsigned char *mpdu, unsigned long length);
static mp_ret_t mac_frame_recv(mp_net_frame_t *frame, const unsigned char **mpdu, unsigned long *length);
static mp_ret_t mac_frame_recycle(mp_net_frame_t *frame);

static mp_net_frame_t s_frame = {
    .up = mac_frame_up,
    .down = mac_frame_down,
    .rx = mac_frame_rx,
    .addr = mac_frame_addr,
    .tx = mac_frame_tx,
    .recv = mac_frame_recv,
    .recycle = mac_frame_recycle
};

mp_net_frame_t *mp_c6_mac_frame(void) {
    return s_mac.bound == YES ? &s_frame : NULL;
}
#endif

/* Bind a compatible PHY face; no automatic bring-up. */
void mp_c6_mac(mp_kernel_t *kernel, mp_phy_t *phy) {
    (void)kernel;
    memset(&s_mac, 0, sizeof(s_mac));
    if (!mac_phy_supported(phy))
        return;
    s_mac.phy = phy;
    s_mac.bound = YES;
#ifdef SUPPORT_COMMON_FRAME
    s_frame.phy = phy;
#endif
}

/* The caller owns the PHY until after MAC shutdown, including on the raw bench. */
mp_ret_t mp_c6_mac_up(const void *owner) {
    if (s_mac.bound != YES || mp_phy_owned(s_mac.phy, owner) != YES)
        return FALSE;
    if (!mac_wifi_channel(mp_phy_hz(s_mac.phy)) || mp_phy_width(s_mac.phy) != MAC_WIFI_CHANNEL_WIDTH_HZ)
        return FALSE;
    if (s_mac.up == YES)
        return TRUE;
    if (mp_arch_modem_get(MP_ARCH_MODEM_WIFI) != TRUE)
        return FALSE;
    s_mac.modem = YES;
    if (mac_enable_block() != TRUE) {
        mac_release_resources();
        return FALSE;
    }
    /* A JTAG or USB reset can leave the MAC receiving into the previous
     * run's descriptors. Drop RX as soon as the block is clocked. */
    c6_write(MAC_REG_RX_CONTROL, c6_read(MAC_REG_RX_CONTROL) & ~MAC_RX_ENABLE);
    mac_read_efuse_address();
    mac_program_station_address();
    s_mac.up = YES;
    return TRUE;
}

void mp_c6_mac_down(void) {
    if (s_mac.up != YES)
        return;
    mac_disable_tx();
    mac_disable_rx();
    mac_release_resources();
    s_tx_ready = NO;
    s_tx_hz = 0;
    s_mac.up = NO;
}

/* Program two ring RX descriptors and enable reception. */
mp_ret_t mp_c6_mac_rx(void) {
    unsigned long word;
    unsigned int i;

    if (s_mac.up != YES)
        return FALSE;
    if (s_mac.rx == YES)
        return TRUE;
    mac_configure_txrx();
    for (i = 0; i < 4; i++)
        mac_configure_rx_policy(i);
    mac_enable_promiscuous_rx();
    mac_program_station_address();
    mac_he_init();
    mac_configure_last_rx_buffer();
    mac_disable_low_rate();
    mac_crypto_init();
    mac_antenna_init();
    mac_complete_rx_setup();
    c6_write(MAC_REG_RX_CONTROL, c6_read(MAC_REG_RX_CONTROL) & ~MAC_RX_ENABLE);
    for (i = 0; i < (sizeof(s_rx_buffers[0]) / sizeof(s_rx_buffers[0][0])); i++) {
        s_rx_buffers[0][i] = 0;
        s_rx_buffers[1][i] = 0;
    }
    mac_rx_poison(s_rx_buffers[0]);
    mac_rx_poison(s_rx_buffers[1]);
    s_rx_descriptors[0] = mac_rx_descriptor_control();
    s_rx_descriptors[1] = (unsigned long)s_rx_buffers[0];
    s_rx_descriptors[2] = (unsigned long)&s_rx_descriptors[3];
    s_rx_descriptors[3] = mac_rx_descriptor_control();
    s_rx_descriptors[4] = (unsigned long)s_rx_buffers[1];
    s_rx_descriptors[5] = (unsigned long)&s_rx_descriptors[0];
    {
        mp_phy_t *phy = s_mac.phy;
        unsigned char addr[6];
        mp_bool_t bound = s_mac.bound;
        mp_bool_t up = s_mac.up;
        mp_bool_t modem = s_mac.modem;

        memcpy(addr, s_mac.addr, sizeof(addr));
        mac_repair_active_rx_descriptor();
        /* Repair of a stale slot must not be able to keep a smashed
         * PHY pointer: TX gain and channel come from that face. */
        s_mac.phy = phy;
        memcpy(s_mac.addr, addr, sizeof(addr));
        s_mac.bound = bound;
        s_mac.up = up;
        s_mac.modem = modem;
        /* A JTAG reset can leave 0x600A4088 on a previous image's slot.
         * Repair makes that slot safe, then reception starts on this ring. */
        if (!s_rx_live)
            s_rx_live = s_rx_descriptors;
        mac_rx_attach_ring();
        mac_enable_core();
        mac_enable_tsf();
        c6_set(0x600A4C40UL, 4UL);
        if (!mac_rx_on_ring(mac_rx_next_addr()))
            mac_rx_attach_ring();
        c6_write(MAC_REG_RX_CONTROL, 0);
        c6_set(MAC_REG_RX_CONTROL, 0x8000UL);
        c6_set(MAC_REG_RX_CONTROL, MAC_RX_ENABLE);
        c6_set(MAC_REG_RX_CONTROL, 1UL);
        word = MAC_POLL_LIMIT;
        while (word--) {
            if ((c6_read(MAC_REG_RX_CONTROL) & 1UL) == 0)
                break;
        }
        if (mac_rx_on_ring(mac_rx_next_addr()))
            s_rx_live = (volatile unsigned long *)(uintptr_t)mac_rx_next_addr();
        else if (mac_rx_next_addr())
            mac_repair_active_rx_descriptor();
        s_mac.phy = phy;
        memcpy(s_mac.addr, addr, sizeof(addr));
        s_mac.bound = bound;
        s_mac.up = up;
        s_mac.modem = modem;
    }
    c6_set(MAC_REG_RX_CONTROL, 0x8000UL);
    c6_set(MAC_REG_RX_CONTROL, MAC_RX_ENABLE);
    /* The START-bit timeout is not currently propagated to the caller.
     * This historical semantics is kept on purpose. */
    s_mac.rx = YES;
    return TRUE;
}

unsigned long mp_c6_mac_rx_word(void) {
    volatile unsigned long *desc = mac_rx_filled();

    if (desc)
        return desc[0];
    return s_rx_live ? s_rx_live[0] : s_rx_descriptors[0];
}

unsigned long mp_c6_mac_rx_len(void) {
    volatile unsigned long *desc = mac_rx_filled();

    if (!desc)
        return 0;
    return (desc[0] >> 14) & 0x3fffUL;
}

/* Give the filled descriptor back to DMA. wDev_AppendRxBlocks sets the
 * owner bit, clears bits 30 and 29, and copies the buffer size into
 * bits 27:14. The empty word restored here is that same fill value. */
mp_ret_t mp_c6_mac_rx_recycle(void) {
    volatile unsigned long *desc;

    if (s_mac.rx != YES)
        return FALSE;
    desc = mac_rx_filled();
    if (!desc)
        return FALSE;
    desc[0] = mac_rx_descriptor_control();
    if (desc[1]) {
        unsigned long *buf = (unsigned long *)(uintptr_t)desc[1];
        unsigned int i;

        for (i = 0; i < (MAC_RX_ALLOC_BYTES / 4UL); i++)
            buf[i] = 0;
        mac_rx_poison(buf);
    }
    mac_rx_reload_if_stopped();
    return TRUE;
}

/* Kick TX queue 0 with a caller MPDU. The DMA prefix is the one
 * fill_tx_frame writes: length in the low 14 bits, MPDU at offset 8. */
mp_ret_t mp_c6_mac_tx(const unsigned char *mpdu, unsigned long length) {
    unsigned char *frame;
    unsigned long ptr;
    unsigned long word;
    signed char sample[2];
    signed long b0;
    signed long b1;
    unsigned i;

    if (s_mac.up != YES)
        return FALSE;
    /* The caller MPDU includes the FCS. DMA and PLCP carry the body
     * without those four bytes; the MAC appends the FCS on air. */
    if (mpdu == NULL || length < 4UL || length > MAC_TX_MPDU_MAX)
        return FALSE;
    length -= 4UL;
    if (s_tx_ready != YES) {
        mac_configure_txrx();
        mac_he_init();
        mac_disable_low_rate();
        phy_get_max_pwr(0, sample);
        b0 = (signed long)sample[0];
        b1 = (signed long)sample[1];
        /* Signed values are converted the same way as the original. If
         * b0/b1 are negative this can propagate set bits: check the
         * TX_POWER register format. */
        s_tx_power = (unsigned long)b0
            | ((unsigned long)b0 << 16)
            | ((unsigned long)b1 << 24);
        mac_enable_core();
        mac_enable_tsf();
        phy_enable_cca_new();
        /* set_rate_power_index for 1 Mbps. Gain follows the carrier
         * already stored by PHY tune. */
        {
            unsigned int channel = mac_wifi_channel(mp_phy_hz(s_mac.phy));

            if (!channel)
                return FALSE;
            wifi_set_tx_gain(channel, 0);
            s_tx_hz = mp_phy_hz(s_mac.phy);
        }
        mac_force_power_index(1, (unsigned int)phy_get_pwr_index(0));
        mac_optimize_power_amplifier();
        s_tx_ready = YES;
    } else if (s_tx_hz != mp_phy_hz(s_mac.phy)) {
        unsigned int channel = mac_wifi_channel(mp_phy_hz(s_mac.phy));

        if (!channel)
            return FALSE;
        wifi_set_tx_gain(channel, 0);
        s_tx_hz = mp_phy_hz(s_mac.phy);
    }
    frame = (unsigned char *)s_tx_frame;
    for (i = 0; i < sizeof(s_tx_frame); i++)
        frame[i] = 0;
    frame[0] = (unsigned char)(length & 0xffUL);
    frame[1] = (unsigned char)((length >> 8) & 0x3fUL);
    for (i = 0; i < length; i++)
        frame[MAC_TX_PREFIX_BYTES + i] = mpdu[i];
    s_tx_descriptor[0] = mac_tx_descriptor_control(length);
    s_tx_descriptor[1] = (unsigned long)s_tx_frame;
    s_tx_descriptor[2] = 0;
    ptr = (unsigned long)s_tx_descriptor;
    /* WifiTxStart clears this before it programs the slot. Bit 16 comes
     * up set, and a later clear, once the address is already installed,
     * leaves the valid bits set with no fetch. */
    c6_write(0x600A4CB0UL, 0);
    c6_write(MAC_REG_TX_PLCP0, (ptr & 0xfffffUL) | 0x01600000UL);
    word = c6_read(MAC_REG_TX_PROTECTION);
    c6_write(MAC_REG_TX_PROTECTION, (word << 1) >> 1);
    /* fill_tx_frame for a rate <= 15 stores (rate<<12)|length at
     * 0x600A5488 and (length<<8)|rate at 0x600A5494. Rate 0 is 1 Mbps.
     * The on-air PSDU includes the FCS the MAC appends, so the PLCP
     * length is the body plus those four bytes. A body-only PLCP made
     * the receiver report sig_len four short and DMA drop the tail. */
    c6_write(MAC_REG_TX_PLCP1, length + 4UL);
    c6_write(0x600A5494UL, (length + 4UL) << 8);
    mac_set_tx_rate_1m();
    /* fill_tx_frame stores (length+4)<<11 at 0x600A54A4. length here
     * is the body without FCS, so length+4 is the on-air MPDU. */
    word = c6_read(0x600A54A4UL);
    word = (word & 0xf00007ffUL) | (((length + 4UL) << 11) & 0x0ffff800UL);
    c6_write(0x600A54A4UL, word);
    c6_clr(MAC_REG_TX_GATE, 8UL);
    c6_write(MAC_REG_TX_LENGTH, 0x00400004UL);
    c6_write(0x600A54B8UL, 0);
    word = c6_read(MAC_REG_TX_PROTECTION);
    c6_write(MAC_REG_TX_PROTECTION, (word << 1) >> 1);
    c6_clr(MAC_REG_TX_PLCP0, 1UL << 22);
    c6_write(MAC_REG_TX_POWER, s_tx_power);
    word = c6_read(MAC_REG_TX_EDCA);
    word = (word & 0xf0ffffffUL) | (2UL << 24);
    /* tx_a_frame forces the backoff field to 1 and a saturated
     * lifetime. A zero lifetime ends the slot with the done bit and
     * never raises the transmit bit. */
    word = (word & 0xffc00fffUL) | (1UL << 12);
    word &= 0xff3fffffUL;
    word |= 0xfffUL;
    c6_write(MAC_REG_TX_EDCA, word);
    /* phy_enable_cca_new clears bits 31:28 of 0x600A4C5C. The shift form
     * of hal_mac_tx_set_cca(0) only clears bits 31:30. */
    phy_enable_cca_new();
    /* seed_vs_rate for rate 0 sets bit 7 of 0x600A7400, then writes
     * 107 into the low 7 bits. WifiTxStart then clears bit 21 of that
     * word and bit 20 of 0x600A7418. */
    c6_set(0x600A7400UL, 0x80UL);
    word = c6_read(0x600A7400UL);
    word = (word & ~0x7fUL) | 107UL;
    c6_write(0x600A7400UL, word);
    c6_clr(0x600A7400UL, 1UL << 21);
    c6_clr(0x600A7418UL, 1UL << 20);
    mac_optimize_power_amplifier();
    /* tx_a_frame arms bit 1 of the control word and clears the two
     * pending bits before it kicks. tx_data_frame clears the done bit
     * the same way. */
    c6_set(0x600A4C40UL, 2UL);
    c6_set(0x600A4C4CUL, 0x83UL);
    if (s_mac.rx == YES) {
        word = c6_read(MAC_REG_RX_CONTROL);
        c6_write(MAC_REG_RX_CONTROL, word | MAC_RX_ENABLE);
    }
    /* A full store of the valid bits, then the same word with them
     * clear, then them set again. The clear has to stay visible: two
     * stores with only a read between them leave the slot idle. The
     * gap that finishes it is the one between an OpenOCD clear and the
     * following set. */
    word = (ptr & 0xfffffUL) | 0x01200000UL;
    c6_write(MAC_REG_TX_PLCP0, word | MAC_TX_START_BITS);
    (void)c6_read(MAC_REG_TX_PLCP0);
    c6_write(MAC_REG_TX_PLCP0, word);
    (void)c6_read(MAC_REG_TX_PLCP0);
    mp_arch_rf_delay_us(MAC_TX_REARM_DELAY_US);
    /* Beacon and probe response carry a TSF at bytes 24-31. Hardware
     * inserts that field on transmit; the FCS is taken from the DMA
     * body, so the stamp has to land after the rearm delay. */
    mac_stamp_tsf(frame + MAC_TX_PREFIX_BYTES, length);
    c6_write(MAC_REG_TX_PLCP0, word | MAC_TX_START_BITS);
    (void)c6_read(MAC_REG_TX_PLCP0);
    /* tx_a_frame waits until bit 1 of 0x600A4C48 latches. */
    {
        unsigned long left = MAC_POLL_LIMIT;

        while (left--) {
            if (c6_read(0x600A4C48UL) & 2UL)
                break;
        }
    }
    s_mac.tx = YES;
    return TRUE;
}

unsigned long mp_c6_mac_tx_ctrl(void) {
    return c6_read(0x600A4C00UL);
}

unsigned long mp_c6_mac_tx_state(void) {
    return c6_read(0x600A4CB0UL);
}

unsigned long mp_c6_mac_tx_word(void) {
    return c6_read(MAC_REG_TX_PLCP0);
}

unsigned long mp_c6_mac_tx_pwr(void) {
    return s_tx_power;
}

const unsigned char *mp_c6_mac_rx_buf(void) {
    volatile unsigned long *desc = mac_rx_filled();

    if (desc && desc[1])
        return (const unsigned char *)desc[1];
    return (const unsigned char *)s_rx_buffers[0];
}

const unsigned char *mp_c6_mac_addr(void) {
    if (s_mac.up != YES)
        return NULL;
    return s_mac.addr;
}

/* RX DMA buffer: 92-byte control header, then the MPDU.
 * Hardware checks the FCS. The last eight header bytes hold the two
 * lengths and rx_state: sig_len includes the FCS, dump_len is that
 * length plus four, rx_state 0 is success. */
#define MAC_RX_HEADER_BYTES 92UL
#define MAC_RX_SIG_LEN_OFF  84UL
#define MAC_RX_DUMP_LEN_OFF 86UL
#define MAC_RX_STATE_OFF    88UL

const unsigned char *mp_c6_mac_rx_mpdu(void) {
    const unsigned char *buf;
    volatile unsigned long *desc = mac_rx_filled();

    if (!desc || !desc[1])
        return NULL;
    buf = (const unsigned char *)desc[1];
    return buf + MAC_RX_HEADER_BYTES;
}

static unsigned long mac_rx_header_len(const unsigned char *buf, unsigned long offset) {
    return (unsigned long)buf[offset] | (((unsigned long)buf[offset + 1UL] & 0x3fUL) << 8);
}

static unsigned long mac_crc32(const unsigned char *data, unsigned long length) {
    unsigned long crc = 0xffffffffUL;
    unsigned long i;
    unsigned b;

    for (i = 0; i < length; i++) {
        crc ^= data[i];
        for (b = 0; b < 8; b++) {
            if (crc & 1UL)
                crc = (crc >> 1) ^ 0xedb88320UL;
            else
                crc >>= 1;
        }
    }
    return (~crc) & 0xffffffffUL;
}

unsigned long mp_c6_mac_rx_mpdu_len(void) {
    const unsigned char *buf;
    unsigned char *body;
    volatile unsigned long *desc = mac_rx_filled();
    unsigned long sig_len;
    unsigned long dump_len;
    unsigned long payload;
    unsigned long crc;

    if (!desc || !desc[1])
        return 0;
    buf = (const unsigned char *)desc[1];
    sig_len = mac_rx_header_len(buf, MAC_RX_SIG_LEN_OFF);
    dump_len = mac_rx_header_len(buf, MAC_RX_DUMP_LEN_OFF);
    /* sig_len is the on-air MPDU, FCS included. The body is four bytes
     * shorter. dump_len is only a fallback when sig_len is missing. */
    if (sig_len >= 4UL)
        payload = sig_len - 4UL;
    else if (dump_len >= 8UL)
        payload = dump_len - 8UL;
    else
        payload = buf[2];
    if (!payload || MAC_RX_HEADER_BYTES + payload + 4UL > MAC_RX_BUFFER_BYTES)
        return 0;
    /* Hardware FCS is not the IEEE CRC-32 the stack checks. After a
     * successful check, rx_state 0, restore that CRC so the frame face
     * returns a complete MPDU. */
    if (buf[MAC_RX_STATE_OFF] == 0) {
        body = (unsigned char *)(uintptr_t)(buf + MAC_RX_HEADER_BYTES);
        crc = mac_crc32(body, payload);
        body[payload] = (unsigned char)crc;
        body[payload + 1UL] = (unsigned char)(crc >> 8);
        body[payload + 2UL] = (unsigned char)(crc >> 16);
        body[payload + 3UL] = (unsigned char)(crc >> 24);
        return payload + 4UL;
    }
    return payload;
}

#ifdef SUPPORT_COMMON_FRAME
static mp_ret_t mac_frame_up(mp_net_frame_t *frame, const void *owner) {
    if (frame != &s_frame || frame->phy != s_mac.phy)
        return FALSE;
    return mp_c6_mac_up(owner);
}

static void mac_frame_down(mp_net_frame_t *frame) {
    (void)frame;
    mp_c6_mac_down();
}

static mp_ret_t mac_frame_rx(mp_net_frame_t *frame) {
    (void)frame;
    return mp_c6_mac_rx();
}

static const unsigned char *mac_frame_addr(mp_net_frame_t *frame) {
    (void)frame;
    return mp_c6_mac_addr();
}

static mp_ret_t mac_frame_tx(mp_net_frame_t *frame, const unsigned char *mpdu, unsigned long length) {
    (void)frame;
    return mp_c6_mac_tx(mpdu, length);
}

static mp_ret_t mac_frame_recv(mp_net_frame_t *frame, const unsigned char **mpdu, unsigned long *length) {
    const unsigned char *body;
    unsigned long n;

    (void)frame;
    body = mp_c6_mac_rx_mpdu();
    n = mp_c6_mac_rx_mpdu_len();
    if (!body)
        return FALSE;
    if (mpdu)
        *mpdu = body;
    if (length)
        *length = n;
    return TRUE;
}

static mp_ret_t mac_frame_recycle(mp_net_frame_t *frame) {
    (void)frame;
    return mp_c6_mac_rx_recycle();
}
#endif

void mp_c6_mac_fini(mp_kernel_t *kernel) {
    (void)kernel;
    mp_c6_mac_down();
#ifdef SUPPORT_COMMON_FRAME
    s_frame.phy = NULL;
#endif
    memset(&s_mac, 0, sizeof(s_mac));
}

#else

void mp_c6_mac(mp_kernel_t *kernel, void *phy) {
    (void)kernel;
    (void)phy;
}

mp_ret_t mp_c6_mac_up(const void *owner) {
    (void)owner;
    return FALSE;
}

void mp_c6_mac_down(void) {
}

mp_ret_t mp_c6_mac_rx(void) {
    return FALSE;
}

unsigned long mp_c6_mac_rx_word(void) {
    return 0;
}

unsigned long mp_c6_mac_rx_len(void) {
    return 0;
}

mp_ret_t mp_c6_mac_rx_recycle(void) {
    return FALSE;
}

const unsigned char *mp_c6_mac_rx_buf(void) {
    return NULL;
}

const unsigned char *mp_c6_mac_addr(void) {
    return NULL;
}

/* Same interface when RF or PHY support is disabled. */
mp_ret_t mp_c6_mac_tx(const unsigned char *mpdu, unsigned long length) {
    (void)mpdu;
    (void)length;
    return FALSE;
}

unsigned long mp_c6_mac_tx_ctrl(void) {
    return 0UL;
}

unsigned long mp_c6_mac_tx_state(void) {
    return 0UL;
}

unsigned long mp_c6_mac_tx_word(void) {
    return 0UL;
}

unsigned long mp_c6_mac_tx_pwr(void) {
    return 0UL;
}

void mp_c6_mac_fini(mp_kernel_t *kernel) {
    (void)kernel;
}

#endif

/**@}*/
