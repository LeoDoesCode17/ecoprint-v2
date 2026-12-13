#include <Arduino.h>
#include <ArduinoJson.h>
#include <TFT_eSPI.h>
#include "managers/sensor_manager.h"
#include "managers/actuator_manager.h"
#include "managers/network_manager.h"
#include "managers/page_manager.h"
#include "managers/state_manager.h"
#include "managers/queue_manager.h"
#include "managers/file_system_manager.h"
#include "managers/ota_manager.h"
#include "config/constants.h"
#include "config/type.h"

namespace
{
  unsigned long last_main_loop = 0;
  unsigned long last_publish_device_status = 0;

  static TFT_eSPI tft = TFT_eSPI();
  ecoprint_device_t global_device_status = {.state_machine = state_manager::get_state_machine(), .is_active = true};

} // namespace

void networkManagementTask(void *pvParameters)
{
  Serial.printf("[RTOS] Core %d - Network Management Task Started.\n", xPortGetCoreID());
  outbound_msg_t msg;
  file_system_manager::initalize();
  network_manager::initialize(); // Handles WiFi + MQTT connection + Subscriptions
  for (;;)
  {
    network_manager::conect_or_reconnect();
    network_manager::mqtt_loop();
    if (network_manager::is_connected())
    {
      if (queue_manager::dequeque_outbound(msg, pdMS_TO_TICKS(20)))
      {
        // publish outbound message
        network_manager::publish(msg);
      }
    }
  }
}

void publishDeviceStatusTask(void *pv)
{
  TickType_t xLastWakeTime = xTaskGetTickCount();
  const TickType_t xPeriod = pdMS_TO_TICKS(5000);
  device_status_t device_status{};
  Serial.printf("[RTOS] Core %d - publish device status task started.\n", xPortGetCoreID());
  for (;;)
  {
    device_status = {.state_machine = state_manager::get_state_machine()};
    queue_manager::enqueue_device_status_data(device_status);
    vTaskDelayUntil(&xLastWakeTime, xPeriod);
  }
}

void mainManagementTask(void *pvParameters)
{
  TickType_t xLastWakeTime = xTaskGetTickCount();
  const TickType_t xPeriod = pdMS_TO_TICKS(10);

  Serial.printf("[RTOS] Core %d - Main Management Task Started.\n", xPortGetCoreID());
  for (;;)
  {
    page_manager::update();
    vTaskDelayUntil(&xLastWakeTime, xPeriod);
  }
}

void commandReactTask(void *pv)
{
  command_t command_data;
  for (;;)
  {
    if (queue_manager::dequeue_command_data(command_data, portMAX_DELAY))
    {
      Serial.printf("[CORE-%d] (command, temp_c, timer_min, source) = (%d, %d, %d, %s)\n",
                    xPortGetCoreID(), command_data.command,
                    command_data.setpoint, command_data.timer_minutes,
                    command_data.source == command_source_t::LOCAL ? "LOCAL" : "REMOTE");
      state_manager::handle_command(command_data);
    }
  }
}

void otaHandlerTask(void *pv)
{
  Serial.printf("[RTOS] Core-%d - ota handler task started\n", xPortGetCoreID());
  TickType_t xLastWakeTime = xTaskGetTickCount();
  const TickType_t xPeriod = pdMS_TO_TICKS(20);
  bool is_wifi_connected = false;
  if (network_manager::is_wifi_connected())
  {
    ota_manager::initialize();
    is_wifi_connected = true;
  }

  for (;;)
  {
    const bool connected = network_manager::is_wifi_connected();
    if (connected && !is_wifi_connected)
    {
      ota_manager::initialize(); // Wi-Fi just came (back) up
    }
    is_wifi_connected = connected;

    if (connected)
    {
      ota_manager::handle();
    }
    vTaskDelayUntil(&xLastWakeTime, xPeriod);
  }
}

void setup()
{
  Serial.begin(115200);
  tft.init();
  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);

  actuator_manager::initialize();
  sensor_manager::initialize();
  page_manager::initialize(tft);
  queue_manager::initialize();

  xTaskCreatePinnedToCore(networkManagementTask, "NetworkTask", 4096, NULL, 1, NULL, 0);
  xTaskCreatePinnedToCore(mainManagementTask, "MainTask", 4096, NULL, 1, NULL, 1);
  xTaskCreatePinnedToCore(publishDeviceStatusTask, "PublishDeviceStatusTask", 4096, NULL, 1, NULL, 1);
  xTaskCreatePinnedToCore(commandReactTask, "CommandReactTask", 4096, NULL, 1, NULL, 1);
  xTaskCreatePinnedToCore(otaHandlerTask, "OtaHandlerTask", 8192, NULL, 1, NULL, 1);
}

void loop()
{
  vTaskDelete(NULL);
}