#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>

const char *WIFI_SSID = "";
const char *WIFI_PASSWORD = "";
const char *PLACE_NAME = "livingroom";

const uint8_t TRIG_PIN = D5; // GPIO14
const uint8_t ECHO_PIN = D6; // GPIO12 (через дільник напруги 5V -> 3.3V!)

// Коефіцієнт згладжування EMA: 0.1..0.3 — плавно, 0.5..0.8 — швидше реагує
const float EMA_ALPHA = 0.25f;

ESP8266WebServer server(80);
unsigned long lastWifiCheck = 0;
bool ipPrinted = false;

float smoothedDistanceCm = -1.0f;
bool hasValidReading = false;

float readDistanceCm()
{
  uint32_t settleStart = millis();
  digitalWrite(TRIG_PIN, LOW);
  while ((millis() - settleStart) < 1)
  {
    yield();
  }

  uint32_t pulseStart = millis();
  digitalWrite(TRIG_PIN, HIGH);
  while ((millis() - pulseStart) < 1)
  {
    yield();
  }
  digitalWrite(TRIG_PIN, LOW);

  unsigned long duration = pulseIn(ECHO_PIN, HIGH, 30000);
  if (duration == 0)
  {
    return -1.0f;
  }

  return (duration * 0.0343f) / 2.0f;
}

float updateSmoothedDistance(float rawDistanceCm)
{
  if (rawDistanceCm < 0.0f)
  {
    return hasValidReading ? smoothedDistanceCm : -1.0f;
  }

  if (!hasValidReading)
  {
    smoothedDistanceCm = rawDistanceCm;
    hasValidReading = true;
  }
  else
  {
    smoothedDistanceCm = (EMA_ALPHA * rawDistanceCm) + ((1.0f - EMA_ALPHA) * smoothedDistanceCm);
  }

  return smoothedDistanceCm;
}

String buildMetrics(float distanceCm)
{
  String out = "";
  out += "# HELP distance_cm Smoothed measured distance in centimeters\n";
  out += "# TYPE distance_cm gauge\n";
  out += "distance_cm{place=\"";
  out += PLACE_NAME;
  out += "\"} ";

  if (distanceCm < 0.0f)
  {
    out += "NaN";
  }
  else
  {
    out += String(distanceCm, 2);
  }
  out += "\n";

  return out;
}

void handleMetrics()
{
  float rawDist = readDistanceCm();
  float filteredDist = updateSmoothedDistance(rawDist);

  Serial.print("GET /metrics -> raw: ");
  Serial.print(rawDist, 2);
  Serial.print(" cm, smoothed: ");
  Serial.print(filteredDist, 2);
  Serial.println(" cm");

  server.send(200, "text/plain; version=0.0.4", buildMetrics(filteredDist));
}

void handleRoot()
{
  server.send(200, "text/plain", "HC-SR04 exporter is running. Open /metrics");
}

void handleNotFound()
{
  server.send(404, "text/plain", "Not found");
}

void connectWiFi()
{
  WiFi.mode(WIFI_STA);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to ");
  Serial.println(WIFI_SSID);
}

void setup()
{
  Serial.begin(115200);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  digitalWrite(TRIG_PIN, LOW);

  connectWiFi();

  server.on("/", handleRoot);
  server.on("/metrics", handleMetrics);
  server.onNotFound(handleNotFound);
  server.begin();

  Serial.println("HTTP server started");
}

void loop()
{
  if (WiFi.status() == WL_CONNECTED)
  {
    if (!ipPrinted)
    {
      ipPrinted = true;
      Serial.print("WiFi connected! IP address: ");
      Serial.println(WiFi.localIP());
    }
  }
  else
  {
    ipPrinted = false;
    unsigned long now = millis();
    if (now - lastWifiCheck >= 5000)
    {
      lastWifiCheck = now;
      Serial.print("Waiting for WiFi, status: ");
      Serial.println(WiFi.status());
    }
  }

  server.handleClient();
  yield();
}
