// Program Configuration

// MQTT Configuration
#define MQTT_CLIENTID "garage_freezer_01"
#define MQTT_SERVERIP "192.168.15.92"
#define MQTT_SERVERPORT 1883
#define MQTT_SENSORTOPIC "garage/temp/ext_temp_01"

// Temperature
#define FAHRENHEIT true // Convert Temperatures to Fahrenheit

#define uS_TO_S_FACTOR 1000000ULL // Conversion factor for microseconds to seconds
#define TIME_TO_SLEEP_uS 300       // Time ESP32 will go to sleep (in seconds)

/* 

1 minute - 60 seconds
5 minutes - 300 seconds
10 minutes - 600 seconds
15 minutes - 900 seconds
30 minutes - 1800 seconds
45 minutes - 2700 seconds
60 minutes - 3600 seconds

*/