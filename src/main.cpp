/*
# ################################################################################################ #
# File: main.cpp                                                                                   #
# Project: XIAO ESP32C6 Dual External Temp DS18B20 Battery                                         #
# Created Date: Tuesday, November 25th 2025, 2:53 pm                                               #
# Author: Jeffery Seiffert                                                                         #
# -----                                                                                            #
# Last Modified: Sat Nov 29 2025                                                                   #
# Modified By: Jeffery Seiffert                                                                    #
# -----                                                                                            #
# Copyright (c) 2025 Jeffery A. Seiffert                                                           #
#                                                                                                  #
# GNU General Public License v3.0                                                                  #
# -----                                                                                            #
# HISTORY:                                                                                         #
# Date      	By	Comments                                                                       #
# ----------	---	----------------------------------------------------------                     #
#                                                                                                  #
# ################################################################################################ #
*/

#include <Arduino.h>
#include <Wire.h>
#include <Esp.h>
#include <esp_sleep.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <soc/gpio_struct.h>

#include <PubSubClient.h>
#include <OneWire.h>
#include <DallasTemperature.h>

#include "configuration.h"
#include "secrets.h"

#define PRINT_DEBUG 1

#if PRINT_DEBUG == 1
#define debugp(x) Serial.print(x)
#define debugpln(x, ...) Serial.println(x)
#define debugpf(x, ...) Serial.printf(x)
#else
#define debugp(x)
#define debugpln(x, ...)
#define debugpf(x, ...)
#endif

#define FIVE_V_PIN D1
#define MQTT_BATT_VOLTAGE 0
#define BUTTON_PIN D2

// Data wire is plugged into port 2 on the Arduino
#define ONE_WIRE_BUS D3

#define mS_TO_S_FACTOR 1000ULL // Conversion factor for milliseconds to seconds
#define TIME_TO_SLEEP_mS 20    // Time ESP32 will go to sleep (in seconds)

#define mS_TO_M_FACTOR 60000ULL // Conversion factor for milliseconds to minute
#define SLEEP_DELAY_M 1         // Time ESP32 will go to sleep (in Minutes)

// MQTT: ID, server IP, port, username and password
const PROGMEM char *MQTT_CLIENT_ID = MQTT_CLIENTID;
const PROGMEM char *MQTT_SERVER_IP = MQTT_SERVERIP;
const PROGMEM uint16_t MQTT_SERVER_PORT = MQTT_SERVERPORT;
const PROGMEM char *MQTT_USER = MQTTUSER;
const PROGMEM char *MQTT_PASSWORD = MQTTPWD;

// MQTT: topic
const PROGMEM char *MQTT_SENSOR_TOPIC = MQTT_SENSORTOPIC;

WiFiClient wifiClient;
PubSubClient mqttClient(wifiClient);

// Setup a oneWire instance to communicate with any OneWire devices (not just Maxim/Dallas temperature ICs)
OneWire oneWire(ONE_WIRE_BUS);

// Pass our oneWire reference to Dallas Temperature.
DallasTemperature sensors(&oneWire);
int count = 0;

void sendMQTT();
void goToSleep();
void callback(char *p_topic, byte *p_payload, unsigned int p_length);
String checkTemperature();
void print_wakeup_reason(esp_sleep_wakeup_cause_t wakeup_reason);
String checkBatteryVoltage();
void setupWiFi();
void WiFiEvent(WiFiEvent_t event);
uint8_t findDevices(int pin);

/* Your WiFi Credentials */
const char *ssid = WIFI_USER;    // SSID
const char *password = WIFI_PWD; // Password

void setup()
{
    Serial.begin(115200);
    delay(1000); // Take some time to open up the Serial Monitor

    // Uncomment next 5 rows to Enable External Antenna on XIAO ESP32C6
    // pinMode(WIFI_ENABLE, OUTPUT);   // pinMode(3, OUTPUT);
    // digitalWrite(WIFI_ENABLE, LOW); // digitalWrite(3, LOW); // Activate RF switch control
    // delay(100);
    // pinMode(WIFI_ANT_CONFIG, OUTPUT);    // pinMode(14, OUTPUT);
    // digitalWrite(WIFI_ANT_CONFIG, HIGH); // digitalWrite(14, HIGH); // Use external antenna

    pinMode(A0, INPUT); // ADC for Battery

    // For detecting if USB is plugged in or not
    pinMode(FIVE_V_PIN, INPUT);

    // LED Onboard the XIAO ESP32C6
    // Uncomment to see led when ESP32C6 wakes up. Good for troubleshooting
    //pinMode(LED_BUILTIN, OUTPUT);
    
    // initialize the pushbutton pin as an input_pullup as alternate wakeup pin when testing.
    pinMode(BUTTON_PIN, INPUT_PULLUP);

    setupWiFi();

    // ESP Deep Sleep Wakeup Reason
    esp_sleep_wakeup_cause_t wakeup_reason;
    wakeup_reason = esp_sleep_get_wakeup_cause();

    // Print the wakeup reason for ESP32
    print_wakeup_reason(wakeup_reason);

    // To test if the GPIO is a valid wakeup pin
    // if (esp_sleep_is_valid_wakeup_gpio(GPIO_NUM_2))
    // {
    //     debugpln("GPIO Number 2 is a valid wakeup pin.");
    // }

    // Timer wakeup code
    if (esp_sleep_enable_timer_wakeup(TIME_TO_SLEEP_uS * uS_TO_S_FACTOR) == ESP_OK) {
        debugpln("Starting Sleep Timer");
    }
    else {
        debugpln("Error Starting Sleep Timer");
    }

    // For Testing - It's hard to catch it at the right moment to upload code with the timer.
    // Jumpering BUTTON_PIN to ground will wake it up, then you can start your upload.
    if (esp_deep_sleep_enable_gpio_wakeup(BIT(BUTTON_PIN), ESP_GPIO_WAKEUP_GPIO_LOW) == ESP_OK) // GPIO2
    {
        debugpln("Starting Sleep Button");
    }
    else {
        debugpln("Error Starting Sleep Button");
    }

    // init the MQTT connection
    mqttClient.setServer(MQTT_SERVER_IP, MQTT_SERVER_PORT);
    mqttClient.setCallback(callback);

    // Start up the library
    sensors.begin();

    //findDevices(ONE_WIRE_BUS);

    if (wakeup_reason != ESP_SLEEP_WAKEUP_GPIO) {
        sendMQTT();
        delay(3000);
        goToSleep();
    }

} // void setup()

void loop()
{
} // void loop()

void goToSleep() {
    WiFi.disconnect(true); // disconnect and turn off wifi
    delay(1000);
    WiFi.mode(WIFI_OFF);
    debugpln("Going to sleep now");
    Serial.flush();
    esp_deep_sleep_start();
    debugpln("This will never be printed");

} // void goToSleep()

// function called when a MQTT message arrived
void callback(char *p_topic, byte *p_payload, unsigned int p_length)
{
}

void sendMQTT()
{

    String mqttData = "{";
    mqttData += checkTemperature();
    mqttData += ",";
    mqttData += checkBatteryVoltage();
    mqttData += ",";
    mqttData += "\"wifisig\":\"" + String(WiFi.RSSI()) + "\"";
    mqttData += "}";

    debugpln("Attempting MQTT connection...");

    if (mqttClient.connect(MQTT_CLIENT_ID, MQTT_USER, MQTT_PASSWORD))
    {
        debugpln("Connected to MQTT Server");
    }
    else
    {
        debugpln("Error Connecting to MQTT Server");
    }
    if (mqttClient.connected())
    {
        debugpln(mqttData);
        if (mqttClient.publish(MQTT_SENSOR_TOPIC, mqttData.c_str(), true))
        {
            debugpln("MQTT Message sent successfully");
        }
        else
        {
            debugpln("Error sending MQTT Message");
        }

        debugpln("INFO: Closing the MQTT connection");
        mqttClient.disconnect();
    } // if (mqttClient.connected())
}

String checkTemperature()
{
    String tempUnit = "";
    float currentTemp[] = {0.00, 0.00};
    int sensorCount = 0;

    sensorCount = sensors.getDS18Count();
    sensors.requestTemperatures();

    if (FAHRENHEIT)
    {
        for (int i = 0; i < sensorCount; i++)
        {
            currentTemp[i] = sensors.getTempFByIndex(i);
        }
        tempUnit = "F";
    }
    else
    {
        for (int i = 0; i < sensorCount; i++)
        {
            currentTemp[i] = sensors.getTempCByIndex(i);
        }
        tempUnit = "C";
    }
    // currentHumidity = humidity.relative_humidity;

    debugp("Temperature: ");
    for (int i = 0; i < sensorCount; i++)
    {
        debugp(currentTemp[i]);
        debugp(", ");
    }
    debugpln(tempUnit);

    String data = "";
    data += "\"temp_01\":\"" + String(currentTemp[0]) + "\",";
    data += "\"temp_02\":\"" + String(currentTemp[1]) + "\"";
    debugp("Data String: ");
    debugpln((data));

    return data;
}

// Method to print the reason by which ESP32 has been awaken from sleep
void print_wakeup_reason(esp_sleep_wakeup_cause_t wakeup_reason) {
    switch (wakeup_reason) {
    case ESP_SLEEP_WAKEUP_EXT0:
        debugpln("Wakeup caused by external signal using RTC_IO");
        break;
    case ESP_SLEEP_WAKEUP_EXT1:
        debugpln("Wakeup caused by external signal using RTC_CNTL");
        break;
    case ESP_SLEEP_WAKEUP_TIMER:
        debugpln("Wakeup caused by timer");
        break;
    case ESP_SLEEP_WAKEUP_TOUCHPAD:
        debugpln("Wakeup caused by touchpad");
        break;
    case ESP_SLEEP_WAKEUP_ULP:
        debugpln("Wakeup caused by ULP program");
        break;
    case ESP_SLEEP_WAKEUP_GPIO:
        debugpln("Wakeup caused by GPIO");
        break;
    default:
        debugpf("Wakeup was not caused by deep sleep: %d\n", wakeup_reason);
        break;
    }
} // void print_wakeup_reason()

// Check Battery Voltage and send to MQTT Client
String checkBatteryVoltage() {
    bool fiveVoltPin = digitalRead(FIVE_V_PIN);
    debugp("USB is Plugged In: ");
    debugpln(fiveVoltPin);
    float Vbattf = 0.0;
    String pwrSource = "";
    // If USB Plugged In, don't measure battery
    if (!fiveVoltPin) {
        // Check battery voltage
        pwrSource = "On Battery";
        uint32_t Vbatt = 0;
        for (int i = 0; i < 16; i++) {
            Vbatt = Vbatt + analogReadMilliVolts(A0); // ADC with correction
        }
        Vbattf = 2 * Vbatt / 16 / 1000.0; // attenuation ratio 1/2, mV --> V
        debugpln(Vbattf, 3);
    }
    else {
        pwrSource = "On USB";
    }
    String data = "";
    data += "\"batt\":\"" + String(Vbattf) + "\",";
    data += "\"pwr\":\"" + pwrSource + "\"";

    debugp("Data String: ");
    debugpln((data));

    return data;
} // void checkBatteryVoltage()

void setupWiFi()
{
    // Connect WiFi
    debugpln("---------- Start WiFi Connect ----------");
    int connectCount = 0;
    // Auto reconnect is set true as default
    // To set auto connect off, use the following function
    WiFi.setAutoReconnect(true);

    WiFi.onEvent(WiFiEvent);

    debugpln(F("Connect to WiFi"));

    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid, password);
    debugpln("Connecting");
    while (WiFi.status() != WL_CONNECTED && connectCount < 101)
    {
        delay(500);
        debugp(".");
        connectCount++;
    }
    debugpln("");
    debugp("Connected to WiFi network with IP Address: ");
    debugpln(WiFi.localIP());
    debugpln("---------- End WiFi Connect ----------");

} // void setupWiFi()

void WiFiEvent(WiFiEvent_t event)
{
    // debugpf("[WiFi-event] event: %d\n", event);

    switch (event)
    {
    case ARDUINO_EVENT_WIFI_READY:
        debugpln("WiFi interface ready");
        break;
    case ARDUINO_EVENT_WIFI_SCAN_DONE:
        debugpln("Completed scan for access points");
        break;
    case ARDUINO_EVENT_WIFI_STA_START:
        debugpln("WiFi client started");
        break;
    case ARDUINO_EVENT_WIFI_STA_STOP:
        debugpln("WiFi clients stopped");
        break;
    case ARDUINO_EVENT_WIFI_STA_CONNECTED:
        debugpln("Connected to access point");
        break;
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
        debugpln("Disconnected from WiFi access point");
        // digitalWrite(LED_BLUE, HIGH);
        break;
    case ARDUINO_EVENT_WIFI_STA_AUTHMODE_CHANGE:
        debugpln("Authentication mode of access point has changed");
        break;
    case ARDUINO_EVENT_WIFI_STA_GOT_IP:
        debugp("Obtained IP address: ");
        debugpln(WiFi.localIP());
        debugp("WiFi Signal Strength: ");
        debugpln(WiFi.RSSI());
        // digitalWrite(LED_BLUE, LOW);
        break;
    case ARDUINO_EVENT_WIFI_STA_LOST_IP:
        debugpln("Lost IP address and IP address is reset to 0");
        break;
    case ARDUINO_EVENT_WPS_ER_SUCCESS:
        debugpln("WiFi Protected Setup (WPS): succeeded in enrollee mode");
        break;
    case ARDUINO_EVENT_WPS_ER_FAILED:
        debugpln("WiFi Protected Setup (WPS): failed in enrollee mode");
        break;
    case ARDUINO_EVENT_WPS_ER_TIMEOUT:
        debugpln("WiFi Protected Setup (WPS): timeout in enrollee mode");
        break;
    case ARDUINO_EVENT_WPS_ER_PIN:
        debugpln("WiFi Protected Setup (WPS): pin code in enrollee mode");
        break;
    case ARDUINO_EVENT_WIFI_AP_START:
        debugpln("WiFi access point started");
        break;
    case ARDUINO_EVENT_WIFI_AP_STOP:
        debugpln("WiFi access point  stopped");
        break;
    case ARDUINO_EVENT_WIFI_AP_STACONNECTED:
        debugpln("Client connected");
        break;
    case ARDUINO_EVENT_WIFI_AP_STADISCONNECTED:
        debugpln("Client disconnected");
        break;
    case ARDUINO_EVENT_WIFI_AP_STAIPASSIGNED:
        debugpln("Assigned IP address to client");
        break;
    case ARDUINO_EVENT_WIFI_AP_PROBEREQRECVED:
        debugpln("Received probe request");
        break;
    case ARDUINO_EVENT_WIFI_AP_GOT_IP6:
        debugpln("AP IPv6 is preferred");
        break;
    case ARDUINO_EVENT_WIFI_STA_GOT_IP6:
        debugpln("STA IPv6 is preferred");
        break;
    case ARDUINO_EVENT_ETH_GOT_IP6:
        debugpln("Ethernet IPv6 is preferred");
        break;
    case ARDUINO_EVENT_ETH_START:
        debugpln("Ethernet started");
        break;
    case ARDUINO_EVENT_ETH_STOP:
        debugpln("Ethernet stopped");
        break;
    case ARDUINO_EVENT_ETH_CONNECTED:
        debugpln("Ethernet connected");
        break;
    case ARDUINO_EVENT_ETH_DISCONNECTED:
        debugpln("Ethernet disconnected");
        break;
    case ARDUINO_EVENT_ETH_GOT_IP:
        debugpln("Obtained IP address");
        break;
    default:
        break;
    }
} // void WiFiEvent(WiFiEvent_t event)

uint8_t findDevices(int pin)
{
    OneWire ow(pin);

    uint8_t address[8];
    uint8_t count = 0;

    if (ow.search(address))
    {
        Serial.print("\nuint8_t pin");
        Serial.print(pin, DEC);
        Serial.println("[][8] = {");
        do
        {
            count++;
            Serial.println("  {");
            for (uint8_t i = 0; i < 8; i++)
            {
                Serial.print("0x");
                if (address[i] < 0x10)
                    Serial.print("0");
                Serial.print(address[i], HEX);
                if (i < 7)
                    Serial.print(", ");
            }
            Serial.println("  },");
        } while (ow.search(address));

        Serial.println("};");
        Serial.print("// nr devices found: ");
        Serial.println(count);
    }

    return count;
} // uint8_t findDevices(int pin)

