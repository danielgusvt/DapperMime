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

static bool     dap_bulk_rx_armed;

static void dap_request_reset(void)
{
  dap_request_head = 0;
  dap_request_count = 0;
  dap_response_pending = false;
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
  }

  // send the response, then free the request slot
  if (dap_response_pending)
  {
    bool sent = false;

    if (dap_response_transport == DAP_TRANSPORT_HID)
    {
      // HID reports are always full size
      if (tud_hid_ready()) sent = tud_hid_report(0, dap_response, DAP_PACKET_SIZE);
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
  if (tud_vendor_mounted() && !dap_bulk_rx_armed && (dap_request_count < DAP_PACKET_COUNT))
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
  dap_request_put(DAP_TRANSPORT_BULK, buffer, bufsize);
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
