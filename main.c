/* 
 * The MIT License (MIT)
 *
 * Copyright (c) 2019 Ha Thach (tinyusb.org)
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "bsp/board_api.h"
#include "tusb.h"

#include "DAP_config.h" /* ARM code *assumes* this is included prior to DAP.h */
#include "DAP.h"

void cdc_uart_init(void);
void cdc_task(void);

//--------------------------------------------------------------------+
// DAP request queue
//
// Requests arrive either on the CMSIS-DAP v1 HID interface or on the
// CMSIS-DAP v2 bulk interface. Up to DAP_PACKET_COUNT requests are buffered
// so the host can pipeline them; they are executed in order from the main
// loop and each response is sent back on the transport the request came in on.
//--------------------------------------------------------------------+

enum {
  DAP_TRANSPORT_HID,
  DAP_TRANSPORT_BULK,
};

static uint8_t  dap_request[DAP_PACKET_COUNT][DAP_PACKET_SIZE];
static uint8_t  dap_request_transport[DAP_PACKET_COUNT];
static uint8_t  dap_request_head;   // oldest request (next to execute)
static uint8_t  dap_request_count;  // number of buffered requests

static uint8_t  dap_response[DAP_PACKET_SIZE];
static uint16_t dap_response_len;
static uint8_t  dap_response_transport;
static bool     dap_response_pending;

// CMSIS-DAP v2: requests larger than the 64 byte bulk endpoint arrive as several USB packets
// and are assembled here before they are queued
#define BULK_EP_SIZE  CFG_TUD_VENDOR_EPSIZE
TU_VERIFY_STATIC(CFG_TUD_VENDOR_TX_EPSIZE >= DAP_PACKET_SIZE, "vendor TX buffer must hold a whole DAP response");
TU_VERIFY_STATIC(CFG_TUD_VENDOR_RX_EPSIZE == BULK_EP_SIZE, "vendor RX must deliver one USB packet at a time");

static uint8_t  dap_bulk_rx[DAP_PACKET_SIZE];
static uint32_t dap_bulk_rx_len;      // bytes of the request being assembled
static uint32_t dap_bulk_rx_padding;  // bytes of possible host padding still to discard
static bool     dap_bulk_rx_armed;

static void dap_request_reset(void)
{
  dap_request_head = 0;
  dap_request_count = 0;
  dap_response_pending = false;
  dap_bulk_rx_len = 0;
  dap_bulk_rx_padding = 0;
}

static void dap_request_put(uint8_t transport, uint8_t const* data, uint32_t len)
{
  if (len == 0) return;

  // Transfer Abort is acted on immediately and is not queued (no response)
  if (data[0] == ID_DAP_TransferAbort)
  {
    DAP_TransferAbort = 1U;
    return;
  }

  // drop the request if the host sends more than DAP_PACKET_COUNT outstanding requests
  if (dap_request_count >= DAP_PACKET_COUNT) return;

  uint8_t idx = (uint8_t) ((dap_request_head + dap_request_count) % DAP_PACKET_COUNT);
  len = TU_MIN(len, DAP_PACKET_SIZE);
  memcpy(dap_request[idx], data, len);
  memset(dap_request[idx] + len, 0, DAP_PACKET_SIZE - len);
  dap_request_transport[idx] = transport;
  dap_request_count++;
}

// Queued commands: the host marks all but the last packet of a batch with
// ID_DAP_QueueCommands. Wait for the whole batch before executing it.
static bool dap_request_ready(void)
{
  if (dap_request_count == 0) return false;

  for (uint8_t i = 0; i < dap_request_count; i++)
  {
    uint8_t idx = (uint8_t) ((dap_request_head + i) % DAP_PACKET_COUNT);
    if (dap_request[idx][0] != ID_DAP_QueueCommands) return true;
  }

  // batch is incomplete; execute anyway if the queue is full to avoid a dead lock
  return dap_request_count == DAP_PACKET_COUNT;
}

//--------------------------------------------------------------------+
// DAP request length
//
// On a full-speed bulk endpoint a request whose length is an exact multiple
// of 64 bytes ends with a full USB packet and no zero length packet (hosts
// such as OpenOCD send exactly the command length). To know when such a
// request is complete, the length is computed from the command itself.
// Only commands with a variable length can reach 64 bytes.
//--------------------------------------------------------------------+

#define DAP_LEN_MORE    0xFFFFFFFEU // more bytes are needed to determine the length
#define DAP_LEN_UNKNOWN 0xFFFFFFFFU // command whose length is not known (e.g. vendor commands)

// returns the length of the command at p (avail bytes available, the result may be larger than
// avail), DAP_LEN_MORE or DAP_LEN_UNKNOWN
static uint32_t dap_command_length(uint8_t const* p, uint32_t avail)
{
  if (avail < 1) return DAP_LEN_MORE;

  switch (p[0])
  {
    case ID_DAP_Disconnect:
    case ID_DAP_TransferAbort:
    case ID_DAP_ResetTarget:
    case ID_DAP_SWO_Status:
    case ID_DAP_UART_Status:          return 1;
    case ID_DAP_Info:
    case ID_DAP_Connect:
    case ID_DAP_SWD_Configure:
    case ID_DAP_JTAG_IDCODE:
    case ID_DAP_SWO_Transport:
    case ID_DAP_SWO_Mode:
    case ID_DAP_SWO_Control:
    case ID_DAP_SWO_ExtendedStatus:
    case ID_DAP_UART_Transport:
    case ID_DAP_UART_Control:         return 2;
    case ID_DAP_HostStatus:
    case ID_DAP_Delay:
    case ID_DAP_SWO_Data:             return 3;
    case ID_DAP_SWJ_Clock:
    case ID_DAP_SWO_Baudrate:         return 5;
    case ID_DAP_TransferConfigure:
    case ID_DAP_WriteABORT:
    case ID_DAP_UART_Configure:       return 6;
    case ID_DAP_SWJ_Pins:             return 7;

    case ID_DAP_SWJ_Sequence:
    {
      if (avail < 2) return DAP_LEN_MORE;
      uint32_t bits = p[1] ? p[1] : 256U;
      return 2 + (bits + 7) / 8;
    }

    case ID_DAP_JTAG_Configure:
      if (avail < 2) return DAP_LEN_MORE;
      return 2U + p[1];

    case ID_DAP_JTAG_Sequence:
    case ID_DAP_SWD_Sequence:
    {
      if (avail < 2) return DAP_LEN_MORE;
      uint32_t count = p[1];
      uint32_t pos = 2;
      while (count--)
      {
        if (pos >= avail) return DAP_LEN_MORE;
        uint8_t info = p[pos++];
        uint32_t bits = (info & 0x3FU) ? (info & 0x3FU) : 64U;
        // JTAG always sends TDI data; SWD only for output sequences
        if ((p[0] == ID_DAP_JTAG_Sequence) || !(info & SWD_SEQUENCE_DIN)) pos += (bits + 7) / 8;
      }
      return pos;
    }

    case ID_DAP_Transfer:
    {
      if (avail < 3) return DAP_LEN_MORE;
      uint32_t count = p[2];
      uint32_t pos = 3;
      while (count--)
      {
        if (pos >= avail) return DAP_LEN_MORE;
        uint8_t req = p[pos++];
        // write data, or match value for a read
        if (!(req & DAP_TRANSFER_RnW) || (req & DAP_TRANSFER_MATCH_VALUE)) pos += 4;
      }
      return pos;
    }

    case ID_DAP_TransferBlock:
    {
      if (avail < 5) return DAP_LEN_MORE;
      uint32_t count = (uint32_t) p[2] | ((uint32_t) p[3] << 8);
      return (p[4] & DAP_TRANSFER_RnW) ? 5U : 5U + count * 4U;
    }

    case ID_DAP_ExecuteCommands:
    case ID_DAP_QueueCommands:
    {
      if (avail < 2) return DAP_LEN_MORE;
      uint32_t count = p[1];
      uint32_t pos = 2;
      while (count--)
      {
        if (pos >= avail) return DAP_LEN_MORE;
        uint32_t len = dap_command_length(p + pos, avail - pos);
        if (len >= DAP_LEN_MORE) return len;
        pos += len;
      }
      return pos;
    }

    default: return DAP_LEN_UNKNOWN; // vendor commands etc.
  }
}

// A request that ended with a full USB packet: is it complete?
static bool dap_request_complete(uint8_t const* p, uint32_t len)
{
  uint32_t need = dap_command_length(p, len);
  if (need == DAP_LEN_MORE) return false;
  // a command of unknown length is treated as complete so the device never waits for data forever
  if (need == DAP_LEN_UNKNOWN) return true;
  return need <= len;
}

static void dap_bulk_rx_packet(uint8_t const* buf, uint32_t n)
{
  // a host that pads requests to the full packet size sends zero filled USB packets after a
  // request that ended on a packet boundary; a real request never starts with a full zero packet
  if (dap_bulk_rx_padding && (dap_bulk_rx_len == 0) && (n == BULK_EP_SIZE))
  {
    bool zero = true;
    for (uint32_t i = 0; i < n; i++) if (buf[i]) { zero = false; break; }
    if (zero)
    {
      dap_bulk_rx_padding = (dap_bulk_rx_padding > n) ? (dap_bulk_rx_padding - n) : 0;
      return;
    }
  }
  dap_bulk_rx_padding = 0;

  uint32_t copy = TU_MIN(n, DAP_PACKET_SIZE - dap_bulk_rx_len);
  memcpy(dap_bulk_rx + dap_bulk_rx_len, buf, copy);
  dap_bulk_rx_len += copy;

  bool done;
  if (n < BULK_EP_SIZE || dap_bulk_rx_len >= DAP_PACKET_SIZE)
  {
    done = true; // short packet or full buffer ends the transfer
  } else
  {
    done = dap_request_complete(dap_bulk_rx, dap_bulk_rx_len);
    if (done) dap_bulk_rx_padding = DAP_PACKET_SIZE - dap_bulk_rx_len;
  }

  if (done)
  {
    dap_request_put(DAP_TRANSPORT_BULK, dap_bulk_rx, dap_bulk_rx_len);
    dap_bulk_rx_len = 0;
  }
}

static void dap_task(void)
{
  // execute the next request
  if (!dap_response_pending && dap_request_ready())
  {
    uint8_t* req = dap_request[dap_request_head];
    if (req[0] == ID_DAP_QueueCommands) req[0] = ID_DAP_ExecuteCommands;

    uint32_t n = DAP_ExecuteCommand(req, dap_response);
    dap_response_len       = (uint16_t) (n & 0xFFFFU);
    dap_response_transport = dap_request_transport[dap_request_head];
    dap_response_pending   = true;

    // the HID interface uses 64 byte reports: report that as packet size
    if ((dap_response_transport == DAP_TRANSPORT_HID) && (req[0] == ID_DAP_Info) && (req[1] == DAP_ID_PACKET_SIZE))
    {
      dap_response[2] = (uint8_t) (CFG_TUD_HID_EP_BUFSIZE & 0xFF);
      dap_response[3] = (uint8_t) (CFG_TUD_HID_EP_BUFSIZE >> 8);
    }
  }

  // send the response, then free the request slot
  if (dap_response_pending)
  {
    bool sent = false;

    if (dap_response_transport == DAP_TRANSPORT_HID)
    {
      // HID reports are always full size
      if (tud_hid_ready()) sent = tud_hid_report(0, dap_response, CFG_TUD_HID_EP_BUFSIZE);
    } else
    {
      if (tud_vendor_write_available()) sent = (tud_vendor_write(dap_response, dap_response_len) > 0);
    }

    if (sent)
    {
      dap_response_pending = false;
      dap_request_head = (uint8_t) ((dap_request_head + 1) % DAP_PACKET_COUNT);
      dap_request_count--;
    }
  }

  // receive the next bulk request only when there is room for it
  if (tud_vendor_mounted() && !dap_bulk_rx_armed && ((dap_bulk_rx_len > 0) || (dap_request_count < DAP_PACKET_COUNT)))
  {
    dap_bulk_rx_armed = tud_vendor_read_xfer();
  }
}

int main(void)
{
  board_init();
  cdc_uart_init();
  DAP_Setup();

  tusb_rhport_init_t dev_init = {
    .role = TUSB_ROLE_DEVICE,
    .speed = TUSB_SPEED_AUTO
  };
  tusb_init(BOARD_TUD_RHPORT, &dev_init);

  board_init_after_tusb();

  while (1)
  {
    tud_task(); // tinyusb device task
    dap_task();
    cdc_task();
  }

  return 0;
}

//--------------------------------------------------------------------+
// Device callbacks
//--------------------------------------------------------------------+

void tud_mount_cb(void)
{
  dap_request_reset();
  dap_bulk_rx_armed = false;
}

void tud_umount_cb(void)
{
  dap_request_reset();
  dap_bulk_rx_armed = false;
}

//--------------------------------------------------------------------+
// CMSIS-DAP v2 (vendor class, bulk endpoints)
//--------------------------------------------------------------------+

void tud_vendor_rx_cb(uint8_t idx, const uint8_t *buffer, uint32_t bufsize)
{
  (void) idx;
  dap_bulk_rx_armed = false;
  dap_bulk_rx_packet(buffer, bufsize);
}

void tud_vendor_tx_cb(uint8_t idx, uint32_t sent_bytes)
{
  (void) idx;
  // the host reads up to DAP_PACKET_SIZE bytes: end a response that is a multiple of the
  // endpoint size (but shorter than DAP_PACKET_SIZE) with a zero length packet
  if ((sent_bytes > 0) && ((sent_bytes % BULK_EP_SIZE) == 0) && (sent_bytes < DAP_PACKET_SIZE))
  {
    tud_vendor_write(dap_response, 0);
  }
}

//--------------------------------------------------------------------+
// CMSIS-DAP v1 (HID)
//--------------------------------------------------------------------+

// Invoked when received GET_REPORT control request
// Application must fill buffer report's content and return its length.
// Return zero will cause the stack to STALL request
uint16_t tud_hid_get_report_cb(uint8_t itf, uint8_t report_id, hid_report_type_t report_type, uint8_t* buffer, uint16_t reqlen)
{
  // TODO not Implemented
  (void) itf;
  (void) report_id;
  (void) report_type;
  (void) buffer;
  (void) reqlen;

  return 0;
}

void tud_hid_set_report_cb(uint8_t itf, uint8_t report_id, hid_report_type_t report_type, uint8_t const* RxDataBuffer, uint16_t bufsize)
{
  // This doesn't use multiple report and report ID
  (void) itf;
  (void) report_id;
  (void) report_type;

  dap_request_put(DAP_TRANSPORT_HID, RxDataBuffer, bufsize);
}
