/*
 * iface_kl_tty.cpp
 *
 * (C) Copyright 2014 Ulrich Hecht
 *
 * This file is part of CASCADE.  CASCADE is almost free software; you can
 * redistribute it and/or modify it under the terms of the Cascade Public
 * License 1.0.  Read the file "LICENSE" for details.
 */

#include "iface_kl_tty.h"
#include "os.h"
#include "debug.h"
#include <stdlib.h>
#include "serial.h"
#include "cpu.h"
#include "autotty.h"
#include <chrono>

/* KWP2000 fast init: TiniL = 25 ms low, then the rest of TWuP = 50 ms high
   before the first byte. The emulated scanner drives these edges, but the
   emulator only syncs to host time loosely, so on the wire they can come
   out several ms short (seen: 22 ms low, 18 ms high), which ECUs reject.
   We stretch pulses that look like a fast init to the spec minimum. */
#define FAST_INIT_LOW_US      25000
#define FAST_INIT_HIGH_US     25000
/* low pulses in this window are treated as a fast init wake-up; 5-baud
   init bits are 200 ms and are left alone */
#define FAST_INIT_DETECT_MIN_US 10000
#define FAST_INIT_DETECT_MAX_US 40000

static int64_t now_us()
{
  return std::chrono::duration_cast<std::chrono::microseconds>(
    std::chrono::steady_clock::now().time_since_epoch()).count();
}

static void wait_until_us(int64_t deadline)
{
  /* busy-wait: sleeping has too coarse a granularity for this */
  while (now_us() < deadline)
    ;
}

IfaceKLTTY::IfaceKLTTY(Cpu *cpu, UI *ui, const char *driver) : IfaceKL(ui)
{
  DEBUG(IFACE, "initializing KL interface\n");
  if (!driver) {
    ERROR("KL interface requires a driver\n");
    exit(1);
  }
  destroy_atty_in_dtor = true;
  atty = new AutoTTY(ui, driver);

  /* disable CAN mode if we have a K+CAN */
  atty->clearDTR();
  atty->clearRTS();

  this->cpu = cpu;
  init();
}

IfaceKLTTY::IfaceKLTTY(Cpu *cpu, UI *ui, AutoTTY* atty) : IfaceKL(ui)
{
  this->atty = atty;
  destroy_atty_in_dtor = false;
  this->cpu = cpu;
  init();
}

void IfaceKLTTY::init()
{
  baudrate = 10400;
  atty->setBaudrate(10400);
  ignore_breaks = false;
  break_start_us = break_end_us = 0;
  fast_init_pending = false;
  last_check_input = 0;
  
  enable_read_thread = true;
  read_thread_quit = false;
  read_thread = os_create_thread(readThreadRunner, this);
  if (!read_thread) {
    ERROR("failed to create TTY read thread\n");
    exit(1);
  }
}

IfaceKLTTY::~IfaceKLTTY()
{
  DEBUG(OS, "tty dtor telling thread to quit\n");
  read_thread_quit = true;
  DEBUG(OS, "tty waiting for thread\n");
  /* have to give it the rough treatment because it is likely to block on wait */
  os_kill_thread(read_thread, NULL);
  DEBUG(OS, "tty thread stopped\n");
  if (destroy_atty_in_dtor)
    delete atty;
}

void IfaceKLTTY::setBaudDivisor(int divisor)
{
  int target_baud = cpu->serDivToBaud(divisor);
  int old_baudrate = baudrate;
  if (divisor == 0x77 || divisor == 0x76)
    baudrate = 10400;
  else {
    baudrate = target_baud;
    DEBUG(WARN, "unknown baud divisor 0x%x, setting to %d baud\n", divisor, baudrate);
  }
  if (old_baudrate != baudrate) {
    DEBUG(IFACE, "KL setting baudrate to %d\n", baudrate);
    atty->setBaudrate(baudrate);
    /* lots of flushing... */
    atty->flush();
    serial->flushRxBuf();	/* serial input buffer */
    echo_buf->flush();	/* interface echo buffer */
    /* the echo buffer must be flushed because we may have flushed an
       echo that was still in the serial queues, which wreaks havoc
       on our echo cancellation method */
    DEBUG(IFACE, "KL setting baudrate done\n");
  }
  ui->setBaudrate(baudrate, target_baud);
}

int IfaceKLTTY::readThreadRunner(void *data)
{
  IfaceKLTTY *iface = (IfaceKLTTY *)data;
  int count;
  uint8_t byte;
  for (;;) {
    if (iface->read_thread_quit)
      break;
    if (!iface->enable_read_thread) {
      os_msleep(1);
      continue;
    }
    count = iface->atty->readToBuffer(&byte, 1);
    if (count == 1) {
      DEBUG(IFACE, "runner found a byte: %02X\n", byte);
      if (!iface->echo_buf->empty() && iface->echo_buf->snoop() == byte) {
        /* remove this byte from the echo buffer and ignore it */
        iface->echo_buf->consume();
        DEBUG(IFACE, "ignoring echo %02X\n", byte);
      }
      else if (!iface->ignore_breaks || byte != 0) {
        iface->serial->addRxData(byte);
        DEBUG(IFACE, "byte received: %02X", byte);
        if (!iface->echo_buf->empty()) {
          DEBUG(IFACE, " (echo buf %02X)", iface->echo_buf->snoop());
        }
        DEBUG(IFACE, "\n");
        /* assuming that the hardware echo is reliable, we should not flush
           the echo buffer here, because the echo will eventually arrive,
           and it will mess up the communication if we don't detect it as such */
      }
      else {
        DEBUG(IFACE, "ignoring break received: %02X\n", byte);
      }
    }
  }
  return 0;
}

void IfaceKLTTY::checkInput()
{
}

void IfaceKLTTY::sendByte(uint8_t byte)
{
  ignore_breaks = false;
  if (fast_init_pending) {
    /* first byte after a fast init wake-up: hold the line high long enough */
    fast_init_pending = false;
    int64_t high = now_us() - break_end_us;
    if (high < FAST_INIT_HIGH_US) {
      wait_until_us(break_end_us + FAST_INIT_HIGH_US);
      DEBUG(IFACE, "fast init: high phase stretched from %d to %d us\n",
            (int)high, (int)(now_us() - break_end_us));
    }
  }
  DEBUG(IFACE, "byte sent: %02X\n", byte);
  atty->sendByte(byte);
  /* add this byte to the echo buffer so it can be properly ignored */
  /* XXX: potential race condition: runner may find a reply while we're
     stuck right here and fail to recognize it as an echo; caused actual
     disruption in the FTDI interface, but so far hasn't done any harm
     here... */
  echo_buf->add(byte);
}

void IfaceKLTTY::slowInitImminent()
{
  ignore_breaks = true;
}

bool IfaceKLTTY::sendSlowInitBitwise(uint8_t bit)
{
  ignore_breaks = true;
  if (bit) {
    int64_t low = now_us() - break_start_us;
    if (break_start_us && low >= FAST_INIT_DETECT_MIN_US && low < FAST_INIT_LOW_US) {
      wait_until_us(break_start_us + FAST_INIT_LOW_US);
      DEBUG(IFACE, "fast init: low phase stretched from %d to %d us\n",
            (int)low, (int)(now_us() - break_start_us));
      low = now_us() - break_start_us;
    }
    atty->clearBreak();
    break_end_us = now_us();
    fast_init_pending = break_start_us &&
                        low >= FAST_INIT_DETECT_MIN_US && low <= FAST_INIT_DETECT_MAX_US;
    break_start_us = 0;
  }
  else {
    atty->setBreak();
    /* measured after the call: the break is on the wire once it returns;
       a repeated "low" must not restart the measurement */
    if (!break_start_us)
      break_start_us = now_us();
    fast_init_pending = false;
  }
  return true;
}

void IfaceKLTTY::setL(uint8_t bit)
{
  if (bit)
    atty->setRTS();
  else
    atty->clearRTS();
}
