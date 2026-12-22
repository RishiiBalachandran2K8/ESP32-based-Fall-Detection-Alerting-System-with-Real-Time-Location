#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <Wire.h>

#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>

#include <TinyGPSPlus.h>
#include <UniversalTelegramBot.h>

// =====================================
// WIFI SETTINGS
// =====================================

const char* ssid = "YOUR_WIFI_NAME";
const char* password = "YOUR_WIFI_PASSWORD";

// =====================================
// TELEGRAM SETTINGS
// =====================================

#define BOT_TOKEN "YOUR_TELEGRAM_BOT_TOKEN"
#define CHAT_ID "YOUR_TELEGRAM_CHAT_ID"

WiFiClientSecure client;
UniversalTelegramBot bot(BOT_TOKEN, client);

// =====================================
// SENSOR OBJECTS
// =====================================

Adafruit_MPU6050 mpu;
TinyGPSPlus gps;

// GPS UART2
HardwareSerial gpsSerial(2);

// =====================================
// DETECTION SETTINGS
// =====================================

const float TILT_LIMIT = 60.0;

const float UPRIGHT_LIMIT = 20.0;

const unsigned long TILT_TIME = 10000;
const unsigned long UPRIGHT_TIME = 3000;

const unsigned long GPS_WAIT_TIME = 15000;

// =====================================
// VARIABLES
// =====================================

unsigned long tiltStart = 0;
unsigned long uprightStart = 0;

bool alertSent = false;

float rollAngle = 0;

// =====================================
// WIFI CONNECTION
// =====================================

void connectWiFi() {

  Serial.println("Connecting to WiFi...");

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);

  WiFi.begin(ssid, password);

  unsigned long start = millis();

  while (WiFi.status() != WL_CONNECTED &&
         millis() - start < 20000) {

    delay(500);
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {

    Serial.println("\nWiFi Connected!");

    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());

  } else {

    Serial.println("\nWiFi connection failed!");
  }
}

// =====================================
// GPS DATA PROCESSING
// =====================================

void readGPS() {

  while (gpsSerial.available()) {

    gps.encode(gpsSerial.read());

  }
}

// =====================================
// MPU6050 ROLL CALCULATION
// =====================================

float calculateRoll() {

  sensors_event_t acceleration;
  sensors_event_t gyro;
  sensors_event_t temperature;

  mpu.getEvent(
    &acceleration,
    &gyro,
    &temperature
  );

  float ay = acceleration.acceleration.y;
  float az = acceleration.acceleration.z;

  float roll = atan2(ay, az) * 180.0 / PI;

  return roll;
}

// =====================================
// GET GPS LOCATION
// =====================================

String getGPSLocation() {

  Serial.println("Waiting for GPS location...");

  unsigned long start = millis();

  while (millis() - start < GPS_WAIT_TIME) {

    readGPS();

    if (gps.location.isValid() &&
        gps.location.age() < 30000) {

      break;
    }

    delay(10);
  }

  if (gps.location.isValid() &&
      gps.location.age() < 30000) {

    double latitude = gps.location.lat();
    double longitude = gps.location.lng();

    Serial.print("Latitude: ");
    Serial.println(latitude, 6);

    Serial.print("Longitude: ");
    Serial.println(longitude, 6);

    String mapLink =
      "https://www.google.com/maps?q=" +
      String(latitude, 6) + "," +
      String(longitude, 6);

    return mapLink;

  }

  return "GPS location unavailable";
}

// =====================================
// SEND TELEGRAM ALERT
// =====================================

void sendAccidentAlert() {

  Serial.println("POSSIBLE FALL DETECTED!");

  String location = getGPSLocation();

  String message =
    "WARNING: Possible vehicle fall detected!\n\n";

  message += "Roll Angle: ";
  message += String(rollAngle, 2);
  message += " degrees\n\n";

  message += "Tilt condition persisted for 10 seconds.\n\n";

  message += "Location:\n";
  message += location;

  if (WiFi.status() == WL_CONNECTED) {

    bool sent = bot.sendMessage(
      CHAT_ID,
      message,
      ""
    );

    if (sent) {

      Serial.println("Telegram alert sent!");

    } else {

      Serial.println("Telegram message failed!");

    }

  } else {

    Serial.println("No WiFi! Alert not transmitted.");

  }
}

// =====================================
// SETUP
// =====================================

void setup() {

  Serial.begin(115200);

  // MPU6050 I2C
  Wire.begin(21, 22);

  // GPS UART2
  gpsSerial.begin(
    9600,
    SERIAL_8N1,
    16,
    17
  );

  Serial.println("\nSMART VEHICLE ALERT SYSTEM");

  // Initialize MPU6050
  if (!mpu.begin()) {

    Serial.println("MPU6050 not detected!");

    while (1) {
      delay(1000);
    }
  }

  Serial.println("MPU6050 initialized!");

  // Sensor configuration
  mpu.setAccelerometerRange(
    MPU6050_RANGE_8_G
  );

  mpu.setGyroRange(
    MPU6050_RANGE_500_DEG
  );

  mpu.setFilterBandwidth(
    MPU6050_BAND_21_HZ
  );

  // Connect WiFi
  connectWiFi();

  // Telegram TLS connection
  client.setInsecure();

  Serial.println("System Ready!");

  Serial.println("Monitoring vehicle orientation...");
}

// =====================================
// MAIN LOOP
// =====================================

void loop() {

  readGPS();

  rollAngle = calculateRoll();

  unsigned long currentTime = millis();

  Serial.print("Roll Angle: ");
  Serial.print(rollAngle);
  Serial.println(" degrees");

  // =================================
  // NORMAL MONITORING MODE
  // =================================

  if (!alertSent) {

    if (rollAngle > TILT_LIMIT ||
        rollAngle < -TILT_LIMIT) {

      if (tiltStart == 0) {

        tiltStart = currentTime;

        Serial.println("Abnormal tilt detected!");

      }

      // Check whether tilt lasted 10 seconds
      if (currentTime - tiltStart >= TILT_TIME) {

        sendAccidentAlert();

        alertSent = true;

        tiltStart = 0;
        uprightStart = 0;

      }

    } else {

      // Reset timer if device returns within threshold
      tiltStart = 0;

    }

  }

  // =================================
  // RE-ARMING MODE
  // =================================

  else {

    if (abs(rollAngle) <= UPRIGHT_LIMIT) {

      if (uprightStart == 0) {

        uprightStart = currentTime;

        Serial.println("Upright position detected.");

      }

      if (currentTime - uprightStart >= UPRIGHT_TIME) {

        alertSent = false;

        uprightStart = 0;
        tiltStart = 0;

        Serial.println("System re-armed!");
      }

    } else {

      uprightStart = 0;

    }

  }

  // Reconnect WiFi if disconnected
  if (WiFi.status() != WL_CONNECTED) {

    connectWiFi();

  }

  delay(100);
}