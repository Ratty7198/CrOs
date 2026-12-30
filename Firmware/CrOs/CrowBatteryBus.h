#pragma once
#include "CrowBatteryMonitor.h"
// Panel 2.x uses the IDF master bus API. Do not guess the host, initialize a
// bus, or include the legacy driver. Verify the configured CrowPanel pins.
#if defined(ESP_PANEL_VERSION_MAJOR) && ESP_PANEL_VERSION_MAJOR == 2 && \
    defined(ESP_PANEL_BOARD_TOUCH_I2C_HOST_ID) && \
    defined(ESP_PANEL_BOARD_TOUCH_I2C_IO_SDA) && defined(ESP_PANEL_BOARD_TOUCH_I2C_IO_SCL)
#include <driver/i2c_master.h>
#define CROS_BATT_DIAG_MASTER 1
#endif
namespace crowBatteryBus {
using namespace crowBatteryMonitor;
static constexpr uint32_t kClockHz=100000;
static constexpr int kTimeoutMs=25;
enum class ReadResult:uint8_t {Ok,Unsupported,BusUnavailable,AttachFailed,TransactionFailed,InvalidRegister};
static int lastError=0;
#if defined(CROS_BATT_DIAG_MASTER)
static constexpr int kHost=ESP_PANEL_BOARD_TOUCH_I2C_HOST_ID;
static constexpr int kTouchSda=ESP_PANEL_BOARD_TOUCH_I2C_IO_SDA;
static constexpr int kTouchScl=ESP_PANEL_BOARD_TOUCH_I2C_IO_SCL;
static i2c_master_dev_handle_t dev=nullptr;
static constexpr bool configured(){return (kHost==0||kHost==1)&&kTouchSda==45&&kTouchScl==46;}
#else
static constexpr int kHost=-1,kTouchSda=-1,kTouchScl=-1;
static constexpr bool configured(){return false;}
#endif
static const char* describe(ReadResult r){
  switch(r){
    case ReadResult::Ok:return "OK";
    case ReadResult::Unsupported:return "Unverified touch bus configuration";
    case ReadResult::BusUnavailable:return "Touch bus handle unavailable";
    case ReadResult::AttachFailed:return "Battery device attach failed";
    case ReadResult::TransactionFailed:return "Battery register read failed";
    default:return "Battery register outside read-only range";
  }
}
// Called only from the LVGL task under the existing LVGL mutex. Touch's
// readPoints() runs under that same mutex; no independent polling task.
static ReadResult readReg(uint8_t reg,uint8_t &value){
  lastError=0;
  if(reg<4||reg>9)return ReadResult::InvalidRegister;
  if(!configured())return ReadResult::Unsupported;
#if defined(CROS_BATT_DIAG_MASTER)
  if(!dev){
    i2c_master_bus_handle_t bus=nullptr;
    lastError=i2c_master_get_bus_handle(kHost,&bus);
    if(lastError!=ESP_OK||!bus)return ReadResult::BusUnavailable;
    i2c_device_config_t cfg{};
    cfg.dev_addr_length=I2C_ADDR_BIT_LEN_7;
    cfg.device_address=ADDRESS;
    cfg.scl_speed_hz=kClockHz;
    i2c_master_dev_handle_t candidate=nullptr;
    lastError=i2c_master_bus_add_device(bus,&cfg,&candidate);
    if(lastError!=ESP_OK||!candidate)return ReadResult::AttachFailed;
    dev=candidate;
  }
  // A single register pointer followed by one byte of input. Never write
  // payload bytes to the STC8; do not reset, scan or reconfigure the bus.
  uint8_t byte=0;
  lastError=i2c_master_transmit_receive(dev,&reg,1,&byte,1,kTimeoutMs);
  if(lastError!=ESP_OK)return ReadResult::TransactionFailed;
  value=byte;
  return ReadResult::Ok;
#else
  (void)value;
  return ReadResult::Unsupported;
#endif
}
}
